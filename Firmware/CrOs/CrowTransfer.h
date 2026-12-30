#pragma once
// CrowPanel SD Transfer -- single-client, bounded HTTP streaming on the station IP.
// The LVGL task owns widgets and the SD lease. Only the worker touches sockets/files.
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <lwip/sockets.h>
#include <lwip/inet.h>
#include <atomic>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <strings.h>
#include <time.h>
#include <Preferences.h>
#include "CrowTransferPage.h"

namespace crowTransfer {
static constexpr unsigned PORT=8080, CHUNK=2048, HEADER=8192, TASK_STACK=10240;
static constexpr uint32_t MAX_FILE=128U*1024U*1024U, IDLE_MS=600000, IO_MS=8000;
static constexpr unsigned DMA_CAP=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA|MALLOC_CAP_8BIT;
enum class Phase:uint8_t {Idle,Starting,Ready,Done};
enum class Status:uint8_t {Waiting,Receiving,Saved,Rejected,FileError,Cancelled,Timeout,NoMemory,NoNetwork,CardBusy,ListenError,Stopped};
static std::atomic<Phase> phase{Phase::Idle};
static std::atomic<Status> state{Status::Stopped};
static std::atomic<bool> stopRequested{false};
static std::atomic<uint32_t> received{0},expected{0},saved{0};
static char address[64]={}; // written before Ready; immutable until worker exits
static lv_obj_t *window=nullptr,*urlLabel=nullptr,*statusLabel=nullptr,*startButton=nullptr,*stopButton=nullptr;
static Preferences drivePrefs;
static bool prefsOK=false,autoStart=false,manualWanted=false; // GUI only
static std::atomic<bool> persistent{false}; // worker timeout policy
static uint32_t retryAt=0;
static lv_obj_t *driveToggle=nullptr,*driveInfo=nullptr,*browserLabel=nullptr;
static bool filesRefreshPending=false; static uint32_t lastChangeAt=0; // GUI lock
static char davAddress[64]={}; // written before Ready
static std::atomic<bool> requestActive{false};
struct Session {
  char header[HEADER+1];
  char folder[storage::PATH], name[storage::NAME+1];
  char finalPath[storage::PATH+32],tempPath[storage::PATH+32];
  uint8_t *stage;
  unsigned bodyOffset, buffered;
  uint32_t lastActivity;
  int file;
  bool ownsTemp,changed;
};
static bool elapsed(uint32_t since,uint32_t interval){return uint32_t(millis()-since)>=interval;}
static int hexDigit(unsigned char c){if(c>='0'&&c<='9')return c-'0';if(c>='A'&&c<='F')return c-'A'+10;if(c>='a'&&c<='f')return c-'a'+10;return -1;}
static bool decode(const char *src,char *dst,size_t cap) {
  if(!src||!cap)return false;
  size_t n=0;while(*src) {
    unsigned char c=*src++;
    if(c=='%'){if(!src[0]||!src[1])return false;int a=hexDigit(src[0]),b=hexDigit(src[1]);if(a<0||b<0)return false;c=(a<<4)|b;src+=2;}
    if(c<32||c==127||n+1>=cap)return false;dst[n++]=c;
  }dst[n]=0;return true;
}
static bool makeDirectories(char *folder,bool create) {
  if(!storage::safeRelative(folder))return false;
  if(!strcmp(folder,"/"))return true;
  // Validate every component before changing the filesystem.
  char *part=folder+1;
  for(char *p=part;;++p){
    if(*p!='/'&&*p)continue;
    char end=*p;*p=0;bool valid=storage::validName(part);*p=end;
    if(!valid)return false;if(!end)break;part=p+1;
  }
  char full[storage::PATH+32];part=folder+1;
  for(char *p=part;;++p) {
    if(*p!='/'&&*p)continue;
    char end=*p;*p=0;
    bool valid=storage::validName(part)&&storage::fullPath(full,sizeof(full),folder);
    struct stat st{};
    if(valid&&stat(full,&st)!=0){
      valid=errno==ENOENT&&create&&mkdir(full,0775)==0;
      if(valid)valid=stat(full,&st)==0;
    }
    valid=valid&&S_ISDIR(st.st_mode);*p=end;
    if(!valid)return false;
    if(!end)return true;part=p+1;
  }
}
static void cleanup(Session &s) {
  if(s.file>=0){close(s.file);s.file=-1;}
  if(s.ownsTemp){unlink(s.tempPath);s.ownsTemp=false;}
}
// FAT may expose alternate short names. For web writes, use the real ASCII
// top-level directory name; ordinary Unicode names below it remain supported.
static bool networkPath(const char*path){
  if(!storage::safeRelative(path)||!strcmp(path,"/"))return false;
  bool root=true;
  for(const char*p=path+1;*p;){
    const char*e=strchr(p,'/');size_t n=e?(size_t)(e-p):strlen(p);
    if(n>storage::NAME)return false;
    char name[storage::NAME+1];memcpy(name,p,n);name[n]=0;
    if(!storage::validName(name)||!strncasecmp(name,".crow-",6))return false;
    if(root)for(size_t i=0;i<n;++i)if((unsigned char)name[i]>=128||name[i]=='~')return false;
    root=false;if(!e)break;p=e+1;
  }
  return true;
}
static bool appDataRoot(const char*p){return !strcasecmp(p,"/CroS/AppData");}
static bool appDataFile(const char*p){return !strncasecmp(p,"/CroS/AppData/",14)&&p[14];}
static bool networkWritable(const char*p,bool mkdirRoot=false){
  if(!networkPath(p))return false;
  const bool system=!strncasecmp(p,"/CroS",5)&&(p[5]==0||p[5]=='/');
  return !system||appDataFile(p)||(mkdirRoot&&appDataRoot(p));
}
// Replace only a regular file. A completely staged, synced upload (or an
// existing MOVE source) is available before the original is touched.
// FAT rename cannot overwrite atomically; keep the original as a backup and
// restore it if the second rename fails. Report a retained backup on failure.
static bool replaceRegular(const char*from,const char*to){
  if(stopRequested.load()||!strcasecmp(from,to))return false;
  struct stat src{},dst{};
  if(stat(from,&src)||stat(to,&dst)||!S_ISREG(src.st_mode)||!S_ISREG(dst.st_mode))return false;
  const char*slash=strrchr(to,'/');if(!slash)return false;
  char backup[storage::PATH+32];bool found=false;
  for(unsigned i=0;i<8;++i){
    int n=snprintf(backup,sizeof(backup),"%.*s/.crow-%08lX.bak",(int)(slash-to),to,(unsigned long)esp_random());
    if(n<0||(size_t)n>=sizeof(backup))return false;
    if(storage::unusedPath(backup)){found=true;break;}
  }
  if(!found||rename(to,backup))return false;
  if(!storage::unusedPath(to)||rename(from,to)){
    if(!storage::unusedPath(to)||rename(backup,to))
      Serial.printf("[Network Drive] Replacement failed; original retained at %s\n",backup);
    return false;
  }
  if(unlink(backup))Serial.printf("[Network Drive] Replacement saved; backup retained at %s\n",backup);
  return true;
}
static bool prepare(Session &s,bool create,bool replace=false) {
  char relative[storage::PATH];if(!storage::validName(s.name)||!storage::safeRelative(s.folder)||
    !storage::childPath(relative,sizeof(relative),s.folder,s.name)||!networkWritable(relative)||
    !storage::fullPath(s.finalPath,sizeof(s.finalPath),relative)||!makeDirectories(s.folder,create))return false;
  if(replace){struct stat st{};if(!appDataFile(relative)||stat(s.finalPath,&st)||!S_ISREG(st.st_mode))return false;}
  else if(!storage::unusedPath(s.finalPath))return false;
  for(unsigned i=0;i<8;++i){
    char name[32];snprintf(name,sizeof(name),".crow-%08lX.part",(unsigned long)esp_random());
    if(!storage::childPath(relative,sizeof(relative),s.folder,name)||!storage::fullPath(s.tempPath,sizeof(s.tempPath),relative))return false;
    // Never use the requested filename as a temporary name.
    if(!strcasecmp(s.tempPath,s.finalPath))continue;
    s.file=open(s.tempPath,O_CREAT|O_EXCL|O_WRONLY,0664);
    if(s.file>=0){s.ownsTemp=true;return true;}
    if(errno!=EEXIST)return false;
  }return false;
}
static bool writeChunk(Session &s,const uint8_t *p,size_t n) {
  if(n>CHUNK)return false;
  if(p!=s.stage)memcpy(s.stage,p,n);
  size_t done=0;while(done<n){
    if(stopRequested.load())return false;
    ssize_t w=write(s.file,s.stage+done,n-done);
    if(w<=0)return false;done+=w;
  }return true;
}
static bool commit(Session &s,bool replace=false) {
  if(s.file<0||!s.ownsTemp||stopRequested.load())return false;
  int synced=fsync(s.file);int closed=close(s.file);s.file=-1;
  if(synced||closed||stopRequested.load())return false;
  if(replace){if(!replaceRegular(s.tempPath,s.finalPath))return false;}
  else if(!storage::unusedPath(s.finalPath)||rename(s.tempPath,s.finalPath)!=0)return false;
  s.ownsTemp=false;return true;
}
static bool nonblock(int fd){int flags=fcntl(fd,F_GETFL,0);return flags>=0&&fcntl(fd,F_SETFL,flags|O_NONBLOCK)==0;}
static int recvSome(int fd,void *out,size_t n,uint32_t &activity) {
  while(!stopRequested.load()&&!elapsed(activity,IO_MS)){
    int r=recv(fd,out,n,0);if(r>0){activity=millis();return r;}
    if(r==0)return 0;if(errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)return -1;
    delay(2);
  }return -1;
}
static bool replyBytes(int fd,const char *p,size_t n) {
  uint32_t at=millis();
  while(n&&!elapsed(at,IO_MS)&&!stopRequested.load()){
    int w=send(fd,p,n,0);if(w>0){p+=w;n-=w;at=millis();}
    else if(w==0||(errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR))return false;
    else delay(2);
  }return n==0;
}
static void reply(int fd,int status,const char *reason,const char *body,bool html=false) {
  char h[220];size_t n=strlen(body);
  int len=snprintf(h,sizeof(h),"HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n\r\n",status,reason,html?"text/html; charset=utf-8":"text/plain; charset=utf-8",(unsigned long)n);
  if(len>0&&(size_t)len<sizeof(h)&&replyBytes(fd,h,len))replyBytes(fd,body,n);
}
static bool readHeader(int fd,Session &s,uint32_t &at) {
  s.buffered=s.bodyOffset=0;uint32_t began=millis();
  while(s.buffered<HEADER&&!elapsed(began,15000)){
    int n=recvSome(fd,s.header+s.buffered,HEADER-s.buffered,at);if(n<=0)return false;
    unsigned start=s.buffered>3?s.buffered-3:0;s.buffered+=n;
    for(unsigned i=start;i+3<s.buffered;++i)if(!memcmp(s.header+i,"\r\n\r\n",4)){
      s.bodyOffset=i+4;s.header[i+2]=0;return true;
    }
  }return false;
}
struct Request {char *method,*path,*uploadMarker,*folder,*name,*mkdirFlag,*type,*length;
  char *depth,*destination,*host,*expect,*origin,*encoding,*ifMatch,*ifNoneMatch,*overwrite;bool transferEncoding;};
static bool parse(Session &s,Request &r) {
  // Explicitly reject embedded NUL/control bytes and duplicate significant headers.
  for(unsigned i=0;i<s.bodyOffset-2;++i){unsigned char c=s.header[i];if(c<32&&c!='\r'&&c!='\n'&&c!='\t')return false;}
  char *save=nullptr;char *line=strtok_r(s.header,"\r\n",&save);if(!line)return false;
  r.method=line;char *space=strchr(line,' ');if(!space)return false;*space++=0;r.path=space;
  space=strchr(space,' ');if(!space)return false;*space++=0;if(strcmp(space,"HTTP/1.1")&&strcmp(space,"HTTP/1.0"))return false;
  while((line=strtok_r(nullptr,"\r\n",&save))){
    char *colon=strchr(line,':');if(!colon)return false;*colon++=0;
    while(*colon==' '||*colon=='\t')++colon;
    char *end=colon+strlen(colon);while(end>colon&&(end[-1]==' '||end[-1]=='\t'))*--end=0;
    char **dest=nullptr;
    if(!strcasecmp(line,"X-Crow-Upload"))dest=&r.uploadMarker;
    else if(!strcasecmp(line,"X-Crow-Folder"))dest=&r.folder;
    else if(!strcasecmp(line,"X-Crow-Name"))dest=&r.name;
    else if(!strcasecmp(line,"X-Crow-Mkdir"))dest=&r.mkdirFlag;
    else if(!strcasecmp(line,"Content-Type"))dest=&r.type;
    else if(!strcasecmp(line,"Content-Length"))dest=&r.length;
    else if(!strcasecmp(line,"Transfer-Encoding")){r.transferEncoding=true;dest=&r.encoding;}
    else if(!strcasecmp(line,"Depth"))dest=&r.depth;
    else if(!strcasecmp(line,"Destination"))dest=&r.destination;
    else if(!strcasecmp(line,"Host"))dest=&r.host;
    else if(!strcasecmp(line,"Expect"))dest=&r.expect;
    else if(!strcasecmp(line,"Origin"))dest=&r.origin;
    else if(!strcasecmp(line,"If-Match"))dest=&r.ifMatch;
    else if(!strcasecmp(line,"If-None-Match"))dest=&r.ifNoneMatch;
    else if(!strcasecmp(line,"Overwrite"))dest=&r.overwrite;
    if(dest){if(*dest)return false;*dest=colon;}
  }return true;
}
static bool fileLength(const char *p,uint32_t &n) {
  n=0;if(!p||!*p)return false;for(;*p;++p){if(*p<'0'||*p>'9'||n>(MAX_FILE-(*p-'0'))/10)return false;n=n*10+(*p-'0');}return n>0;
}
#include "CrowWebDav.h"
static void handle(int fd,Session &s) {
  uint32_t at=millis();Request r{};
  if(!readHeader(fd,s,at)||!parse(s,r)){reply(fd,400,"Bad Request","Invalid HTTP request.");return;}
  if(!strcmp(r.method,"GET")&&!strcmp(r.path,"/")){reply(fd,200,"OK",CROW_TRANSFER_PAGE,true);return;}
  if(davRoute(r.path)){handleDav(fd,s,r);return;}
  if(strcmp(r.method,"POST")||strcmp(r.path,"/upload")){reply(fd,404,"Not Found","Open / in your browser.");return;}
  // Not authentication: an explicit custom header prevents ordinary cross-origin
  // HTML forms from uploading. All local devices may use this server while enabled.
  // No CORS/preflight permission is granted.
  if(!r.uploadMarker||strcmp(r.uploadMarker,"1")){state=Status::Rejected;reply(fd,403,"Forbidden","Open the File Transfer page in your browser.");return;}
  s.lastActivity=millis();
  uint32_t size=0;
  if(r.transferEncoding||!r.type||strcasecmp(r.type,"application/octet-stream")||!fileLength(r.length,size)||
    !decode(r.folder,s.folder,sizeof(s.folder))||!decode(r.name,s.name,sizeof(s.name))){
    state=Status::Rejected;reply(fd,400,"Bad Request","Invalid file name, folder or size (1 byte to 128 MiB).");return;
  }
  // Browser upload shares the same protected-directory policy; unlike DAV,
  // its original create-only behavior remains unchanged.
  char relative[storage::PATH];
  if(storage::validName(s.name)&&storage::childPath(relative,sizeof(relative),s.folder,s.name)&&!networkWritable(relative)){
    state=Status::Rejected;reply(fd,403,"Forbidden","Use AppData for application data; system files are protected.");return;
  }
  uint64_t total=0,freeBytes=0;
  if(esp_vfs_fat_info(storage::MOUNT,&total,&freeBytes)==ESP_OK&&freeBytes<size){state=Status::FileError;reply(fd,507,"Insufficient Storage","Not enough free space.");return;}
  // The original browser upload remains compatible. Creating folders can change the listing.
  if(r.mkdirFlag&&!strcmp(r.mkdirFlag,"1"))s.changed=true;
  if(!prepare(s,r.mkdirFlag&&!strcmp(r.mkdirFlag,"1"))){cleanup(s);state=Status::FileError;reply(fd,409,"Conflict","File already exists or destination folder is unavailable.");return;}
  at=millis();received=0;expected=size;state=Status::Receiving;
  uint32_t done=0;unsigned buffered=s.buffered-s.bodyOffset;
  bool ok=buffered<=size;
  while(ok&&buffered){
    unsigned n=buffered>CHUNK?CHUNK:buffered;
    ok=writeChunk(s,(const uint8_t*)s.header+s.bodyOffset,n);
    if(ok){s.bodyOffset+=n;buffered-=n;done+=n;received=done;}
  }
  while(ok&&done<size&&!stopRequested.load()){
    unsigned n=size-done>CHUNK?CHUNK:size-done;
    int got=recvSome(fd,s.stage,n,at);if(got<=0){ok=false;break;}
    ok=writeChunk(s,s.stage,got);if(ok){done+=got;received=done;}
    delay(1); // yield to LVGL, hosted Wi-Fi and LoRa tasks
  }
  if(ok&&done==size&&commit(s)){++saved;s.changed=true;state=Status::Saved;reply(fd,201,"Created","File saved.");}
  else{state=stopRequested.load()?Status::Cancelled:Status::FileError;reply(fd,500,"Upload Failed","Upload incomplete or SD write failed. File not saved.");}
  cleanup(s);s.lastActivity=millis();
}
// Only the accepted client's request holds the shared SD lease. No idle SD lock.
static bool claimRequest(){
  if(!lvgl_port_lock(-1))return false;
  bool ok=storage::ui.mounted&&!storage::ui.lockedOut&&!storage::blocked()&&!stopRequested.load();
  if(ok){storage::appLease.store(true);requestActive=true;}
  lvgl_port_unlock();return ok;
}
static void releaseRequest(bool changed){
  // An active request owns the lease until all file descriptors are closed.
  if(!requestActive.load())return;
  if(lvgl_port_lock(-1)){
    storage::appLease.store(false);requestActive=false;
    if(changed){++storage::musicRevision;storage::dirty=true;filesRefreshPending=true;lastChangeAt=millis();}
    lvgl_port_unlock();
  }
}
static void handleClient(int fd,Session&s){
  if(!claimRequest()){state=Status::CardBusy;reply(fd,503,"Service Unavailable","Ext Disk busy or not mounted. Try again.");return;}
  s.changed=false;s.file=-1;s.ownsTemp=false;
  uint8_t *allocation=(uint8_t*)heap_caps_malloc(CHUNK+63,DMA_CAP);
  if(allocation){s.stage=(uint8_t*)(((uintptr_t)allocation+63)&~uintptr_t(63));handle(fd,s);cleanup(s);heap_caps_free(allocation);s.stage=nullptr;}
  else{state=Status::NoMemory;reply(fd,503,"Service Unavailable","Not enough internal DMA memory. Try again.");}
  // With a blocking LVGL lock release always follows cleanup; never release another app's lease.
  releaseRequest(s.changed);
}
static void workerTask(void*) {
  Session *s=(Session*)heap_caps_calloc(1,sizeof(Session),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  int listener=-1;
  do {
    if(!s){state=Status::NoMemory;break;}
    s->file=-1;
    if(WiFi.status()!=WL_CONNECTED){state=Status::NoNetwork;break;}
    IPAddress ip=WiFi.localIP(), mask=WiFi.subnetMask();
    uint32_t host=0,netmask=0;for(unsigned i=0;i<4;++i){host=(host<<8)|ip[i];netmask=(netmask<<8)|mask[i];}
    if(!host||!netmask){state=Status::NoNetwork;break;}
    sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(PORT);addr.sin_addr.s_addr=htonl(host);
    listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if(listener<0){state=Status::ListenError;break;}
    int yes=1;setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof(yes));
    if(bind(listener,(sockaddr*)&addr,sizeof(addr))!=0||listen(listener,2)!=0||!nonblock(listener)){state=Status::ListenError;break;}
    snprintf(address,sizeof(address),"http://%u.%u.%u.%u:%u",ip[0],ip[1],ip[2],ip[3],PORT);
    snprintf(davAddress,sizeof(davAddress),"dav://%u.%u.%u.%u:%u/dav/",ip[0],ip[1],ip[2],ip[3],PORT);
    s->lastActivity=millis();state=Status::Waiting;phase=Phase::Ready;
    Serial.printf("[Network Drive] Listening: %s (local Wi-Fi only)\n",davAddress);
    while(!stopRequested.load()&&(persistent.load()||!elapsed(s->lastActivity,IDLE_MS))){
      sockaddr_in peer{};socklen_t len=sizeof(peer);
      int client=accept(listener,(sockaddr*)&peer,&len);
      if(client>=0){
        if(peer.sin_family==AF_INET&&(ntohl(peer.sin_addr.s_addr)&netmask)==(host&netmask)&&nonblock(client)){
          handleClient(client,*s);s->lastActivity=millis();
        }
        cleanup(*s);shutdown(client,SHUT_RDWR);close(client);
      }else{if(errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR){state=Status::ListenError;break;}delay(20);}
    }
    if(stopRequested.load())state=Status::Stopped;
    else if(elapsed(s->lastActivity,IDLE_MS))state=Status::Timeout;
  }while(false);
  if(listener>=0)close(listener);
  if(s)heap_caps_free(s);
  Serial.println("[SD Transfer] Server stopped; SD released.");
  phase=Phase::Done;vTaskDelete(nullptr);
}
static void refresh();
static bool setStartup(bool enabled){
  if(!prefsOK||drivePrefs.putUChar("startup",enabled?1:0)!=1)return false;
  autoStart=enabled;persistent=enabled;retryAt=0;
  if(!enabled){manualWanted=false;stopRequested=true;}
  return true;
}
static void initPrefs(){prefsOK=drivePrefs.begin("cros-share",false);autoStart=prefsOK&&drivePrefs.getUChar("startup",0)==1;persistent=autoStart;}
static void toggleStartup(lv_event_t*){
  if(!setStartup(!autoStart)){networkLabel(driveInfo,"Cannot save sharing preference.");return;}refresh();
}
static void addSettings(lv_obj_t*parent){
  driveToggle=netButton(parent,"",14,278,510,42,toggleStartup);
  driveInfo=make_label(parent,"",14,330,&lv_font_montserrat_14,C_DARK);
  lv_obj_set_width(driveInfo,510);lv_label_set_long_mode(driveInfo,LV_LABEL_LONG_WRAP);refresh();
}
static void settingsClosed(){driveToggle=driveInfo=nullptr;}
static bool launchServer(){
  if(storage::restartPending||phase.load()!=Phase::Idle||!uiConnected||!storage::ui.mounted||storage::ui.lockedOut)return false;
  if(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<TASK_STACK+4096||
     heap_caps_get_largest_free_block(DMA_CAP)<CHUNK+63||heap_caps_get_free_size(DMA_CAP)<16384){state=Status::NoMemory;return false;}
  stopRequested=false;saved=0;received=0;expected=0;
  phase=Phase::Starting;state=Status::Waiting;
  if(xTaskCreate(workerTask,"sd_transfer",TASK_STACK,nullptr,1,nullptr)!=pdPASS){state=Status::NoMemory;phase=Phase::Done;return false;}
  return true;
}
static void refresh(){
  Phase p=phase.load();
  if(p==Phase::Done){
    // Defensive fallback if shutdown occurred before release; all worker IO has ended.
    if(requestActive.exchange(false))storage::appLease.store(false);
    phase=Phase::Idle;p=Phase::Idle;retryAt=millis()+15000;
    if(!autoStart)manualWanted=false;
  }
  bool active=p==Phase::Ready||p==Phase::Starting;
  if(active&&(!uiConnected||!storage::ui.mounted||storage::ui.lockedOut||(!autoStart&&!manualWanted)))stopRequested=true;
  if(!active&&(autoStart||manualWanted)&&uiConnected&&storage::ui.mounted&&!storage::ui.lockedOut&&!storage::blocked()&&(!retryAt||int32_t(millis()-retryAt)>=0)){
    retryAt=millis()+15000;launchServer();p=phase.load();active=p==Phase::Ready||p==Phase::Starting;
  }
  if(filesRefreshPending&&!requestActive.load()&&elapsed(lastChangeAt,1500)){
    if(!storage::browser||!storage::ui.mounted)filesRefreshPending=false;
    else if(g_active_window==storage::browser&&!storage::blocked()&&storage::enqueue(storage::Action::List,storage::ui.directory,storage::ui.offset))filesRefreshPending=false;
  }
  if(driveToggle){networkLabel(lv_obj_get_child(driveToggle,0),autoStart?"Network Drive at startup: ON":"Network Drive at startup: OFF");netDisable(driveToggle,!prefsOK);}
  if(driveInfo){const char*m=!prefsOK?"Settings unavailable.":p==Phase::Ready?davAddress:!autoStart?"Off by default. Trusted LAN only; no login.":!uiConnected?"Waiting for Wi-Fi...":!storage::ui.mounted?"Waiting for Ext Disk...":p==Phase::Starting?"Starting...":state.load()==Status::NoMemory?"Low RAM; retrying when idle.":"Enabled; waiting to start.";networkLabel(driveInfo,m);}
  if(!window)return;
  netDisable(startButton,active);netDisable(stopButton,!active||stopRequested.load());
  networkLabel(urlLabel,p==Phase::Ready?davAddress:"Start sharing to show the network drive address.");
  char browserAddr[100];snprintf(browserAddr,sizeof(browserAddr),"Browser uploads: %s",p==Phase::Ready?address:"Start sharing first");networkLabel(browserLabel,browserAddr);
  char info[160];const char *msg="";
  switch(state.load()){
    case Status::Waiting:msg="Waiting for connections. Open the address in your file manager.";break;
    case Status::Receiving:if(expected.load())snprintf(info,sizeof(info),"Receiving: %lu / %lu KB",(unsigned long)(received.load()/1024),(unsigned long)((expected.load()+1023)/1024));else snprintf(info,sizeof(info),"Receiving: %lu KB",(unsigned long)(received.load()/1024));msg=info;break;
    case Status::Saved:snprintf(info,sizeof(info),"%lu file(s) saved. Ready for more.",(unsigned long)saved.load());msg=info;break;
    case Status::Rejected:msg="Request rejected. Check the filename and size.";break;
    case Status::FileError:msg="File not saved. Check free space, folder and filename.";break;
    case Status::Cancelled:msg="Transfer cancelled.";break;
    case Status::Timeout:msg="Manual server stopped after 10 minutes idle.";break;
    case Status::NoMemory:msg="Not enough free memory. Close other apps and retry.";break;
    case Status::NoNetwork:msg="Connect to Wi-Fi first.";break;
    case Status::CardBusy:msg="Ext Disk unavailable or busy. Retry when idle.";break;
    case Status::ListenError:msg="Could not open port 8080. Try restarting.";break;
    case Status::Stopped:msg="Server off. Your SD card is available.";break;
  }
  networkLabel(statusLabel,active&&stopRequested.load()?"Stopping; please wait...":p==Phase::Starting?"Starting server...":msg);
}
static void start(lv_event_t*){
  if(phase.load()!=Phase::Idle)return;
  if(!uiConnected){state=Status::NoNetwork;refresh();return;}
  if(!storage::ui.mounted||storage::blocked()){state=Status::CardBusy;refresh();return;}
  manualWanted=true;retryAt=0;refresh();
}
static void stop(lv_event_t*){
  manualWanted=false;if(autoStart&&!setStartup(false)){networkLabel(statusLabel,"Cannot save startup setting. Turn off sharing in Disk Settings.");return;}
  stopRequested=true;refresh();
}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==window){manualWanted=false;if(!autoStart)stopRequested=true;window=urlLabel=statusLabel=startButton=stopButton=browserLabel=nullptr;}}
static void tick(lv_timer_t*){refresh();}
static void startUi(){initPrefs();lv_timer_create(tick,500,nullptr);}
static void open(){
  if(window){set_active(window);return;}
  window=make_window("File Transfer",160,90,704,380);lv_obj_add_event_cb(window,deleted,LV_EVENT_DELETE,nullptr);
  make_label(window,"Ext Disk network drive",24,45,&lv_font_montserrat_24,C_BLACK);
  make_label(window,"Linux file manager: Ctrl+L, paste this address",24,89,&lv_font_montserrat_14,C_DARK);
  urlLabel=make_label(window,"",24,115,&lv_font_montserrat_16,C_BLACK);lv_obj_set_width(urlLabel,652);lv_label_set_long_mode(urlLabel,LV_LABEL_LONG_WRAP);
  browserLabel=make_label(window,"",24,154,&lv_font_montserrat_14,C_DARK);
  make_label(window,"Trusted Wi-Fi only. Anyone on your LAN can read, add or rename files.",24,185,&lv_font_montserrat_14,C_DARK);
  startButton=netButton(window,"Start sharing",24,226,180,43,start);
  stopButton=netButton(window,"Turn sharing off",214,226,200,43,stop);
  statusLabel=make_label(window,"",24,281,&lv_font_montserrat_14,C_BLACK);lv_obj_set_width(statusLabel,652);lv_label_set_long_mode(statusLabel,LV_LABEL_LONG_WRAP);
  make_label(window,"Startup: System > Disk Settings. Replace files in AppData only; no remote delete.",24,348,&lv_font_montserrat_12,C_DARK);
  refresh();
}
} // namespace crowTransfer
