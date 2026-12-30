#pragma once
// One transient worker shared by INT Disk, Network Utility and FTP.
// LVGL never performs filesystem or network IO. No new permanent task/queue.
#include <LittleFS.h>
#include <esp_partition.h>
#include <lwip/sockets.h>
#include <lwip/netdb.h>
#include <lwip/inet.h>
#include <esp_heap_caps.h>
#include <atomic>
#include <new>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#if __has_include("ping/ping_sock.h")
#include "ping/ping_sock.h"
#define CROW_UTIL_PING 1
#else
#define CROW_UTIL_PING 0
#endif
namespace crowUtility {
enum class Job:uint8_t{Mount,Format,List,Read,Write,Mkdir,Rename,Remove,Info,DNS,TCP,Ping,FtpList,FtpGet,FtpPut};
enum class Phase:uint8_t{Idle,Working,Done};
static constexpr unsigned CAP=4096, PAGE=8, P=storage::PATH, BLOCK=4096;
static constexpr size_t STACK=10240;
static constexpr uint64_t TRANSFER_LIMIT=128ULL*1024*1024;
#ifndef CROW_INT_MOUNT_POINT
#define CROW_INT_MOUNT_POINT "/intdisk"
#endif
static constexpr const char* INT_MOUNT=CROW_INT_MOUNT_POINT;
struct Request {
  Job job; char path[P],other[P],text[CAP+1],host[96],user[96],password[96];unsigned port,offset;bool create;
};
struct Result {
  bool ok,mounted,partition,more,changed; unsigned count,offset; uint64_t total,freeBytes,bytes;
  char path[P],message[200],text[CAP+1];storage::Entry entries[PAGE];
};
struct Workspace {Request request;Result result;char buffer[BLOCK];};
static Workspace *work=nullptr;
static std::atomic<Phase> phase{Phase::Idle};
static std::atomic<bool> cancelled{false};
static std::atomic<uint32_t> progress{0};
static bool lease=false, mounted=false;
static uint8_t *dmaAllocation=nullptr,*dmaBuffer=nullptr;
static const esp_partition_t *partition=nullptr;
static uint32_t started=0;
static bool busy(){return phase.load()!=Phase::Idle;}
static bool stopped(){return cancelled.load()||uint32_t(millis()-started)>180000;}
static void wipe(void*p,size_t n){volatile uint8_t*b=(volatile uint8_t*)p;while(n--)*b++=0;}
static bool finish(bool ok,const char*s){work->result.ok=ok;storage::copy(work->result.message,sizeof(work->result.message),s);return ok;}
static bool intJob(Job j){return j<=Job::Remove;}
static bool sdJob(Job j){return j==Job::FtpGet||j==Job::FtpPut;}
static bool ftpJob(Job j){return j>=Job::FtpList;}
static bool diskPath(char*out,size_t n,const char*path){
  if(!storage::safeRelative(path))return false;
  int len=snprintf(out,n,"%s%s",INT_MOUNT,path);return len>=0&&size_t(len)<n;
}
static bool diskName(const char*path){
  if(!storage::safeRelative(path)||!strcmp(path,"/"))return false;
  const char*p=strrchr(path,'/');
  return p&&storage::validName(p+1)&&strncmp(p+1,".cros-",6);
}
static void diskMeta(){
  auto&r=work->result;r.partition=partition!=nullptr;r.mounted=mounted;
  if(mounted){r.total=LittleFS.totalBytes();uint64_t used=LittleFS.usedBytes();r.freeBytes=used<=r.total?r.total-used:0;}
}
static void mountDisk(bool format){
  // Only the existing, explicitly labelled filesystem data partition is eligible.
  // Do not repartition, erase NVS, or touch application/OTA partitions.
  if(!partition){
    partition=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_SPIFFS,"spiffs");
    if(!partition)partition=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,(esp_partition_subtype_t)0x83,"littlefs");
    if(!partition)partition=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_SPIFFS,"littlefs");
  }
  if(!partition){finish(false,"No INT Disk data partition in this Arduino partition scheme.");return;}
  if(mounted){finish(true,"INT Disk mounted.");return;}
  // formatOnFail is true only after the explicit ERASE INT action.
  mounted=LittleFS.begin(format,INT_MOUNT,4,partition->label);
  finish(mounted,mounted?"INT Disk mounted.":format?"Initialization failed. Check the data partition before retrying.":"Cannot mount INT Disk. Initialize only if you can erase its data.");
}
static bool listDisk(const char*rel,unsigned offset){
  auto&r=work->result;char path[P+128];
  if(!diskPath(path,sizeof(path),rel))return finish(false,"Invalid folder path.");
  DIR*d=opendir(path);if(!d)return finish(false,"Cannot open this folder.");
  unsigned skipped=0,seen=0;bool error=false;dirent*e;
  while((e=readdir(d))!=nullptr){
    if(!strcmp(e->d_name,".")||!strcmp(e->d_name,"..")||!strncmp(e->d_name,".cros-",6)||(!strcmp(rel,"/")&&!strcasecmp(e->d_name,"CROSTRSH")))continue;
    if(++seen>4096){error=true;break;}
    if(skipped++<offset)continue;
    if(r.count==PAGE){r.more=true;break;}
    char relChild[P],full[P+128];struct stat st{};
    if(!storage::childPath(relChild,sizeof(relChild),rel,e->d_name)||!diskPath(full,sizeof(full),relChild)||stat(full,&st))continue;
    auto&entry=r.entries[r.count++];storage::copy(entry.name,sizeof(entry.name),e->d_name);entry.directory=S_ISDIR(st.st_mode);entry.size=st.st_size;
  }
  closedir(d);r.offset=offset;storage::copy(r.path,sizeof(r.path),rel);
  return finish(!error,error?"Directory limit reached.":"INT Disk ready.");
}
static bool readDisk(const char*rel){
  auto&r=work->result;char path[P+128];struct stat st{};
  if(!diskPath(path,sizeof(path),rel)||!storage::isText(rel)||stat(path,&st)||!S_ISREG(st.st_mode)||st.st_size>CAP)return finish(false,"Only text files up to 4 KiB can be edited.");
  FILE*f=fopen(path,"rb");if(!f)return finish(false,"Cannot open text file.");
  size_t n=fread(r.text,1,CAP,f);bool ok=!ferror(f)&&n==(size_t)st.st_size;fclose(f);
  if(!ok||!storage::validText(r.text,n))return finish(false,"Not a valid UTF-8 text file.");
  r.text[n]=0;storage::copy(r.path,sizeof(r.path),rel);return finish(true,"Text loaded.");
}
static bool writeBytes(int fd,const char*p,size_t n){
  while(n){ssize_t got=write(fd,p,n);if(got<0&&errno==EINTR)continue;if(got<=0)return false;p+=got;n-=got;}return true;
}
static bool writeDisk(const Request&q){
  char path[P+128],tmp[P+128],parent[P],name[40],relative[P];
  if(!diskName(q.path)||!storage::isText(q.path)||!diskPath(path,sizeof(path),q.path)||!storage::parentOf(parent,sizeof(parent),q.path))return finish(false,"Invalid text filename.");
  struct stat st{};bool exists=stat(path,&st)==0;
  if((q.create&&exists)||(!q.create&&(!exists||!S_ISREG(st.st_mode))))return finish(false,"File collision or original missing.");
  size_t n=strlen(q.text);if(!storage::validText(q.text,n))return finish(false,"Invalid text.");
  snprintf(name,sizeof(name),".cros-%08lx.part",(unsigned long)esp_random());
  if(!storage::childPath(relative,sizeof(relative),parent,name)||!diskPath(tmp,sizeof(tmp),relative))return finish(false,"Temporary path too long.");
  int fd=open(tmp,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0)return finish(false,"Cannot create temporary file.");
  bool ok=writeBytes(fd,q.text,n)&&fsync(fd)==0;if(close(fd))ok=false;
  // LittleFS rename is atomic; the original stays in place until this succeeds.
  if(ok&&q.create&&!storage::unusedPath(path))ok=false;
  if(ok&&rename(tmp,path)==0){work->result.changed=true;return finish(true,"Text saved to INT Disk.");}
  unlink(tmp);return finish(false,"Save failed. Original file was not removed.");
}
static void diskRun(){
  auto&q=work->request;auto&r=work->result;
  if(q.job==Job::Mount||q.job==Job::Format)mountDisk(q.job==Job::Format&&!strcmp(q.text,"ERASE INT"));
  else if(!mounted)finish(false,"Mount INT Disk first.");
  else if(q.job==Job::List)listDisk(q.path,q.offset);
  else if(q.job==Job::Read)readDisk(q.path);
  else if(q.job==Job::Write)writeDisk(q);
  else {
    char a[P+128],b[P+128];bool ok=false;
    if(diskName(q.path)&&diskPath(a,sizeof(a),q.path)){
      if(q.job==Job::Mkdir)ok=mkdir(a,0775)==0;
      else if(q.job==Job::Rename)ok=diskName(q.other)&&diskPath(b,sizeof(b),q.other)&&storage::unusedPath(b)&&rename(a,b)==0;
      else if(q.job==Job::Remove){struct stat st{};if(stat(a,&st)==0)ok=(S_ISDIR(st.st_mode)?rmdir(a):unlink(a))==0;}
    }
    r.changed=ok;finish(ok,ok?"INT Disk updated.":"Operation failed. Check filename, collision or non-empty folder.");
  }
  diskMeta();
}
static bool cleanArg(const char*s,size_t max,bool empty=false){
  if(!s||(!empty&&!*s)||strlen(s)>=max)return false;
  for(;*s;++s)if((unsigned char)*s<32||(unsigned char)*s==127)return false;
  return true;
}
static bool resolve(const char*host,unsigned port,sockaddr_in&out){
  addrinfo hints{},*result=nullptr;hints.ai_family=AF_INET;hints.ai_socktype=SOCK_STREAM;
  if(!crowSuiteNet::hostOK(host)||getaddrinfo(host,nullptr,&hints,&result)!=0||!result)return false;
  out=*reinterpret_cast<sockaddr_in*>(result->ai_addr);out.sin_port=htons(port);freeaddrinfo(result);return true;
}
static int waitSocket(int fd,bool writing,uint32_t ms=5000){
  uint32_t begin=millis();
  while(!stopped()&&uint32_t(millis()-begin)<ms){
    fd_set set;FD_ZERO(&set);FD_SET(fd,&set);timeval t{0,100000};
    int rc=select(fd+1,writing?nullptr:&set,writing?&set:nullptr,nullptr,&t);
    if(rc>0)return 1;if(rc<0&&errno!=EINTR)return -1;
  }return -1;
}
static int connectTo(sockaddr_in addr){
  int fd=socket(AF_INET,SOCK_STREAM,0);if(fd<0)return -1;
  int fl=fcntl(fd,F_GETFL,0);if(fl<0||fcntl(fd,F_SETFL,fl|O_NONBLOCK)<0){close(fd);return -1;}
  int rc=connect(fd,reinterpret_cast<sockaddr*>(&addr),sizeof(addr));
  if(rc<0){int err=0;socklen_t n=sizeof(err);
    if((errno!=EINPROGRESS&&errno!=EWOULDBLOCK)||waitSocket(fd,true)<0||getsockopt(fd,SOL_SOCKET,SO_ERROR,&err,&n)<0||err){close(fd);return -1;}}
  return fd;
}
static bool sendAll(int fd,const char*p,size_t n){
  while(n&&!stopped()){if(waitSocket(fd,true)<0)return false;ssize_t got=send(fd,p,n,0);if(got<0&&(errno==EAGAIN||errno==EINTR))continue;if(got<=0)return false;p+=got;n-=got;}
  return n==0;
}
// Returns EOF as zero and a socket failure/cancel/timeout as -1.
static int receive(int fd,char*p,size_t n){
  while(!stopped()){if(waitSocket(fd,false)<0)return -1;int got=recv(fd,p,n,0);if(got<0&&(errno==EAGAIN||errno==EINTR))continue;return got;}return -1;
}
#if CROW_UTIL_PING
struct PingStats{std::atomic<bool> done{false};uint32_t sent=0,received=0,totalMs=0,sum=0;};
static PingStats pingStats;
static void pong(esp_ping_handle_t h,void*){
  uint32_t ms=0;esp_ping_get_profile(h,ESP_PING_PROF_TIMEGAP,&ms,sizeof(ms));pingStats.sum+=ms;
}
static void pingEnd(esp_ping_handle_t h,void*){
  esp_ping_get_profile(h,ESP_PING_PROF_REQUEST,&pingStats.sent,sizeof(uint32_t));
  esp_ping_get_profile(h,ESP_PING_PROF_REPLY,&pingStats.received,sizeof(uint32_t));
  esp_ping_get_profile(h,ESP_PING_PROF_DURATION,&pingStats.totalMs,sizeof(uint32_t));pingStats.done.store(true);
}
static bool runPing(const char*ip){
  pingStats.done=false;pingStats.sent=pingStats.received=pingStats.sum=pingStats.totalMs=0;
  esp_ping_config_t cfg=ESP_PING_DEFAULT_CONFIG();
  if(!ipaddr_aton(ip,&cfg.target_addr))return finish(false,"Invalid IPv4 address.");
  cfg.count=3;cfg.interval_ms=1000;cfg.timeout_ms=1000;
  esp_ping_callbacks_t cbs{};cbs.on_ping_success=pong;cbs.on_ping_end=pingEnd;
  esp_ping_handle_t handle=nullptr;
  if(esp_ping_new_session(&cfg,&cbs,&handle)!=ESP_OK)return finish(false,"Could not create ICMP session.");
  if(esp_ping_start(handle)!=ESP_OK){esp_ping_delete_session(handle);return finish(false,"Could not start ICMP session.");}
  uint32_t t=millis();
  while(!pingStats.done.load()&&!stopped()&&millis()-t<12000)delay(25);
  bool done=pingStats.done.load();
  if(!done)esp_ping_stop(handle);
  esp_ping_delete_session(handle);
  if(!done)return finish(false,"Ping cancelled or timed out.");
  snprintf(work->result.text,sizeof(work->result.text),"%s\nSent: %lu | Replies: %lu\nAverage reply: %lu ms\nDuration: %lu ms",ip,(unsigned long)pingStats.sent,(unsigned long)pingStats.received,(unsigned long)(pingStats.received?pingStats.sum/pingStats.received:0),(unsigned long)pingStats.totalMs);
  return finish(true,pingStats.received?"Ping complete.":"No ICMP reply (host may block ping).");
}
#endif
static void networkRun(){
  auto&q=work->request;auto&r=work->result;
  if(WiFi.status()!=WL_CONNECTED){finish(false,"Connect Wi-Fi first.");return;}
  if(q.job==Job::Info){
    snprintf(r.text,sizeof(r.text),"SSID: %s\nIPv4: %s\nGateway: %s\nSubnet mask: %s\nDNS: %s\nSignal: %ld dBm",WiFi.SSID().c_str(),WiFi.localIP().toString().c_str(),WiFi.gatewayIP().toString().c_str(),WiFi.subnetMask().toString().c_str(),WiFi.dnsIP().toString().c_str(),(long)WiFi.RSSI());
    finish(true,"Network information.");return;
  }
  sockaddr_in addr{};if(!resolve(q.host,q.port,addr)){finish(false,"DNS lookup failed.");return;}
  char ip[INET_ADDRSTRLEN];inet_ntop(AF_INET,&addr.sin_addr,ip,sizeof(ip));
  if(q.job==Job::DNS){snprintf(r.text,sizeof(r.text),"%s\nIPv4: %s",q.host,ip);finish(true,"DNS lookup complete.");return;}
  if(q.job==Job::TCP){
    uint32_t begin=millis();int fd=connectTo(addr);bool ok=fd>=0;if(ok)close(fd);
    snprintf(r.text,sizeof(r.text),"%s:%u\nIPv4: %s\nConnection: %s\nElapsed: %lu ms",q.host,q.port,ip,ok?"Open":"Failed / filtered",(unsigned long)(millis()-begin));finish(ok,ok?"TCP port reachable.":"TCP connection failed.");return;
  }
#if CROW_UTIL_PING
  runPing(ip);
#else
  finish(false,"ICMP support unavailable in this Arduino build. DNS and TCP tests still work.");
#endif
}
// Passive FTP: use only the control connection peer's IPv4 address for data.
struct Ftp {
  int control=-1,data=-1; sockaddr_in peer{};char line[1024]{},incoming[512]{};unsigned pos=0,end=0;
  ~Ftp(){if(data>=0)close(data);if(control>=0)close(control);}
  bool getLine(){
    unsigned n=0;
    while(!stopped()){
      if(pos==end){int x=receive(control,incoming,sizeof(incoming));if(x<=0)return false;pos=0;end=x;}
      char c=incoming[pos++];if(c=='\n'){line[n]=0;return true;}if(c!='\r'){if(n+1>=sizeof(line))return false;line[n++]=c;}
    }return false;
  }
  int reply(){
    if(!getLine()||strlen(line)<3||!isdigit((unsigned char)line[0])||!isdigit((unsigned char)line[1])||!isdigit((unsigned char)line[2]))return -1;
    int code=(line[0]-'0')*100+(line[1]-'0')*10+line[2]-'0';
    if(line[3]=='-'){char prefix[5];snprintf(prefix,sizeof(prefix),"%03d ",code);unsigned n=0;do{if(++n>64||!getLine())return -1;}while(strncmp(line,prefix,4));}
    return code;
  }
  int command(const char*verb,const char*arg=nullptr){
    char cmd[P+32];int n=snprintf(cmd,sizeof(cmd),"%s%s%s\r\n",verb,arg?" ":"",arg?arg:"");
    if(n<0||size_t(n)>=sizeof(cmd))return -1;
    bool ok=sendAll(control,cmd,n);wipe(cmd,sizeof(cmd));return ok?reply():-1;
  }
  bool login(const Request&q){
    if(!resolve(q.host,q.port,peer))return finish(false,"FTP host lookup failed.");
    control=connectTo(peer);if(control<0||reply()!=220)return finish(false,"FTP server not responding.");
    int code=command("USER",q.user);
    if(code==331)code=command("PASS",q.password);
    if(code!=230)return finish(false,"FTP login rejected.");
    if(command("TYPE","I")!=200)return finish(false,"FTP server rejected binary mode.");
    return true;
  }
  bool passive(){
    int port=0;
    // PASV is widely supported by IPv4 servers. Ignore the advertised IP.
    if(command("PASV")!=227)return finish(false,"FTP server does not support passive IPv4 mode.");
    const char*p=strchr(line,'(');int x[6];if(!p||sscanf(p+1,"%d,%d,%d,%d,%d,%d",&x[0],&x[1],&x[2],&x[3],&x[4],&x[5])!=6)return finish(false,"Invalid passive FTP response.");
    for(int v:x)if(v<0||v>255)return finish(false,"Invalid passive FTP port.");
    port=x[4]*256+x[5];if(!port)return finish(false,"Invalid passive FTP port.");
    auto addr=peer;addr.sin_port=htons(port);data=connectTo(addr);return data>=0||finish(false,"FTP data port not reachable.");
  }
  bool beginData(const char*verb,const char*path){if(!passive())return false;int c=command(verb,path);return (c==125||c==150)||finish(false,"FTP server rejected file or folder.");}
  bool endData(){if(data>=0){close(data);data=-1;}int c=reply();return c==226||c==250;}
};
static bool ftpList(Ftp&f,const Request&q){
  auto&r=work->result;
  if(!f.beginData("LIST",q.path))return false;
  size_t kept=0,total=0;int n;
  while((n=receive(f.data,work->buffer,BLOCK))>0){
    total+=n;if(total>1024*1024)return finish(false,"FTP directory listing exceeds 1 MiB.");
    for(int i=0;i<n&&kept<CAP;++i){unsigned char c=work->buffer[i];if(c=='\n'||c=='\t'||(c>=32&&c<127))r.text[kept++]=c;}
  }
  r.text[kept]=0;if(n<0||!f.endData())return finish(false,"FTP listing interrupted.");
  return finish(true,total>CAP?"Listing truncated. Type the exact remote path to transfer.":"Directory listing complete.");
}
static bool ftpGet(Ftp&f,const Request&q){
  char dest[P+128],tmp[P+128],parent[P],rel[P],name[48];
  if(!storage::fullPath(dest,sizeof(dest),q.other)||!storage::unusedPath(dest)||!storage::parentOf(parent,sizeof(parent),q.other))return finish(false,"Local file exists or invalid destination. Downloads never overwrite.");
  snprintf(name,sizeof(name),".cros-ftp-%08lx.part",(unsigned long)esp_random());
  if(!storage::childPath(rel,sizeof(rel),parent,name)||!storage::fullPath(tmp,sizeof(tmp),rel))return finish(false,"Invalid destination folder.");
  int fd=open(tmp,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0)return finish(false,"Cannot create local temporary file.");
  bool ok=f.beginData("RETR",q.path);uint64_t total=0;
  while(ok){int n=receive(f.data,(char*)dmaBuffer,BLOCK);if(n==0)break;if(n<0||total+n>TRANSFER_LIMIT||!writeBytes(fd,(char*)dmaBuffer,n)){ok=false;break;}total+=n;progress.store((uint32_t)total);}
  if(ok)ok=f.endData()&&fsync(fd)==0;
  if(close(fd))ok=false;
  if(ok&&!stopped()&&storage::unusedPath(dest)&&rename(tmp,dest)==0){work->result.changed=true;work->result.bytes=total;return finish(true,"Downloaded to Ext Disk.");}
  unlink(tmp);return finish(false,"Download failed or cancelled. No destination file committed.");
}
static bool ftpPut(Ftp&f,const Request&q){
  char file[P+128];struct stat st{};
  if(!storage::fullPath(file,sizeof(file),q.other)||stat(file,&st)||!S_ISREG(st.st_mode)||st.st_size<0||(uint64_t)st.st_size>TRANSFER_LIMIT)return finish(false,"Select an existing Ext Disk file (128 MiB maximum).");
  int fd=open(file,O_RDONLY);if(fd<0)return finish(false,"Cannot open local file.");
  bool ok=f.beginData("STOR",q.path);uint64_t total=0;
  while(ok&&!stopped()){ssize_t n=read(fd,dmaBuffer,BLOCK);if(!n)break;if(n<0||!sendAll(f.data,(char*)dmaBuffer,n)){ok=false;break;}total+=n;progress.store((uint32_t)total);}
  close(fd);if(ok&&!stopped()&&total==(uint64_t)st.st_size&&f.endData()){work->result.bytes=total;return finish(true,"Uploaded to FTP server.");}
  return finish(false,"Upload failed or cancelled. Remote file may be incomplete.");
}
static void ftpRun(){
  auto&q=work->request;
  if(WiFi.status()!=WL_CONNECTED){finish(false,"Connect Wi-Fi first.");return;}
  if(!crowSuiteNet::hostOK(q.host)||q.port<1||q.port>65535||!cleanArg(q.user,sizeof(q.user))||
     !cleanArg(q.password,sizeof(q.password),true)||!cleanArg(q.path,sizeof(q.path))||q.path[0]!='/'||
     (sdJob(q.job)&&(!cleanArg(q.other,sizeof(q.other))||!storage::safeRelative(q.other)||!strcmp(q.other,"/")||!strcmp(q.path,"/")))){
    finish(false,"Invalid FTP server, credentials or path.");return;
  }
  Ftp session;
  if(!session.login(q))return;
  if(q.job==Job::FtpList)ftpList(session,q);
  else if(q.job==Job::FtpGet)ftpGet(session,q);
  else ftpPut(session,q);
}
static void run(){
  started=millis();auto j=work->request.job;
  if(intJob(j))diskRun();else if(ftpJob(j))ftpRun();else networkRun();
  wipe(work->request.password,sizeof(work->request.password));
  phase.store(Phase::Done);
}
static void worker(void*){run();vTaskDelete(nullptr);}
static bool allocate(Job j){
  if(storage::restartPending)return false;
  if(busy()||(j>=Job::Info&&(!uiConnected||uiBusy||crowSuiteNet::busy())))return false;
  if(intJob(j)&&storage::transferActive())return false;
  if(sdJob(j)&&(!storage::ui.mounted||storage::blocked()))return false;
  if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<STACK+22000||
     heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<STACK+2048)return false;
  void*p=heap_caps_malloc(sizeof(Workspace),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!p)return false;
  work=new(p)Workspace{};work->request.job=j;
  if(sdJob(j)){
    dmaAllocation=(uint8_t*)heap_caps_malloc(BLOCK+63,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
    if(!dmaAllocation){heap_caps_free(work);work=nullptr;return false;}
    dmaBuffer=(uint8_t*)(((uintptr_t)dmaAllocation+63)&~uintptr_t(63));
  }
  return true;
}
static void release(){
  if(dmaAllocation){heap_caps_free(dmaAllocation);dmaAllocation=dmaBuffer=nullptr;}
  if(work){wipe(work,sizeof(*work));heap_caps_free(work);work=nullptr;}
  if(lease){storage::appLease.store(false);lease=false;}
  phase.store(Phase::Idle);
}
static bool launch(){
  if(!work||busy())return false;
  lease=sdJob(work->request.job);if(lease)storage::appLease.store(true);
  progress=0;cancelled=false;phase.store(Phase::Working);
  if(xTaskCreate(worker,"cros_util",STACK,nullptr,1,nullptr)!=pdPASS){release();return false;}
  return true;
}
} // namespace crowUtility
