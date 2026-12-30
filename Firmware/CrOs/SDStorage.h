#pragma once
// CrowPanel Classic V5.5: file manager, editable Text Pad and explicit SD format.
// The Arduino loop owns filesystem IO. The LVGL task owns widgets and queues requests.
// All destructive actions are explicit. No automatic formatting or recursive delete.
#include <driver/sdmmc_host.h>
#include <sdmmc_cmd.h>
#include <esp_vfs_fat.h>
#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <dirent.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <strings.h>
#include <atomic>
#include <esp_heap_caps.h>
#include "CrowFileArt.h"
#include "CrowCoreEvents.h"
#include "CrowStartupPrefs.h"

namespace crowTransfer { static void addSettings(lv_obj_t*); static void settingsClosed(); }

namespace storage {
#ifndef CROWPANEL_SD_MOUNT_POINT
#define CROWPANEL_SD_MOUNT_POINT "/sdcard"
#endif
static constexpr const char *MOUNT=CROWPANEL_SD_MOUNT_POINT;
static constexpr unsigned PAGE=8, NAME=255, PATH=384, TEXT=4096, NOTE=4096, MAX_SCAN=4096;
enum class Action:uint8_t {Mount,Eject,List,Read,Save,SaveAs,SaveEdit,Mkdir,Rename,Remove,Format,Probe,Space,Transfer,TrashList,TrashMove,TrashRestore,TrashEmpty,Backup};
struct Entry {
  char name[NAME+1];
  uint64_t size;
  bool directory;
};
struct Command {
  Action action;
  unsigned offset;
  char path[PATH];
  char text[NOTE+1];
  char name[NAME+1];
};
struct Result {
  bool mounted, lockedOut, spaceKnown, more, ok, editable, retryMount;
  unsigned count,offset;
  uint64_t total,freeBytes;
  Action action;
  char directory[PATH],message[180],file[PATH],text[TEXT+1];
  Entry entries[PAGE];
};
// Statically allocated to avoid large copies on the LVGL or Arduino task stack.
static Command outbound{},inbound{};
static Result worker{},ui{};
static QueueHandle_t commands=nullptr;
static sdmmc_card_t *card=nullptr;
static bool busy=false,dirty=false,completed=false,browserRequested=false,noteRequested=false;
static bool restartPending=false; // GUI lock owned; do not admit new disk jobs during confirmed restart.
static bool settingsRequested=false;
// No card-detect GPIO is assumed. Only check while the existing SD lease is free.
// Explicit Eject suppresses remounting until the user taps Mount in Apps > SD Card.
// Set to 0 if the shared SDIO hardware has trouble with periodic checks;
// desktop visibility still follows manual Mount and Eject.
#ifndef CROW_SD_AUTO_DETECT
#define CROW_SD_AUTO_DETECT 1
#endif
static constexpr uint32_t MEDIA_CHECK_MS=10000, MEDIA_RETRY_MS=15000;
static uint32_t lastMediaCheck=0; // protected by LVGL lock; initialized before UI starts
static bool autoMountPaused=false; // GUI-owned
static unsigned mediaFailures=0; // Arduino loop/SD worker only
// UI owns lease acquisition; audio worker releases only after all file handles close.
static std::atomic<bool> musicLease{false},appLease{false};
static uint32_t musicRevision=0; // LVGL task only; invalidate playlists on card/file changes
static bool renderedMusicLease=false,renderedAppLease=false;

static int selected=-1;
static char editFile[PATH]={},editOriginal[NOTE+1]={}; // worker only
static size_t editLength=0;
static char noteFile[PATH]={},noteOriginal[NOTE+1]={}; // UI only
static char noteFolder[PATH]="/";
enum class Prompt:uint8_t {None,Folder,Rename,Remove,SaveAs,Format,DiscardClose,DiscardNew};
static Prompt prompt=Prompt::None;
static bool promptRequested=false;
static char promptPath[PATH]={},promptInitial[NAME+1]={};
static lv_obj_t *dialog=nullptr,*dialogField=nullptr,*dialogKeyboard=nullptr,*dialogStatus=nullptr;
static lv_obj_t *settings=nullptr,*settingsInfo=nullptr,*settingsStatus=nullptr,*formatButton=nullptr;
static lv_obj_t *openButton=nullptr,*renameButton=nullptr,*removeButton=nullptr,*folderButton=nullptr;
static lv_obj_t *noteName=nullptr,*noteSaveAs=nullptr,*noteNew=nullptr;
static lv_obj_t *browser=nullptr,*noteWin=nullptr,*viewer=nullptr;
static lv_obj_t *cardInfo=nullptr,*pathLabel=nullptr,*status=nullptr,*desktopLabel=nullptr;
static lv_obj_t *mountButton=nullptr,*ejectButton=nullptr,*refreshButton=nullptr,
 *upButton=nullptr,*prevButton=nullptr,*nextButton=nullptr,*newButton=nullptr;
static lv_obj_t *rows[PAGE]={};
static bool (*fileAssociation)(const char*)=nullptr;
static void (*fileDetails)(bool)=nullptr;
static void resetFilesPanel();
static lv_obj_t *noteArea=nullptr,*noteStatus=nullptr,*noteSave=nullptr,*keyboard=nullptr;

static void copy(char *out,size_t n,const char *in) {
  if(!n || out==in)return;
  snprintf(out,n,"%s",in?in:"");
}
static bool safeRelative(const char *path) {
  if(!path || path[0]!='/' || strlen(path)>=PATH || strchr(path,'\\')) return false;
  if(!path[1]) return true;
  // Reserved 8.3 Trash root: inaccessible through ordinary file APIs, DAV and FTP.
  const char*rootEnd=strchr(path+1,'/');size_t rootLen=rootEnd?(size_t)(rootEnd-path-1):strlen(path+1);
  while(rootLen&&(path[rootLen]==' '||path[rootLen]=='.'))--rootLen;
  if(rootLen==8&&!strncasecmp(path+1,"CROSTRSH",8))return false;
  // Only accept absolute paths relative to our own card root; no traversal.
  const char *p=path+1;
  while(*p) {
    const char *end=strchr(p,'/');
    size_t n=end?(size_t)(end-p):strlen(p);
    if(!n || (n==1 && p[0]=='.') || (n==2 && p[0]=='.' && p[1]=='.')) return false;
    if(!end)return true;
    p=end+1;
  }
  return false;
}
static bool fullPath(char *out,size_t n,const char *relative) {
  if(!safeRelative(relative))return false;
  int written=snprintf(out,n,"%s%s",MOUNT,relative);
  return written>=0 && (size_t)written<n;
}
static bool childPath(char *out,size_t n,const char *parent,const char *name) {
  if(!safeRelative(parent)||!name||!name[0]||strchr(name,'/')||
     !strcmp(name,".")||!strcmp(name,".."))return false;
  int written=snprintf(out,n,"%s%s%s",parent,strcmp(parent,"/")?"/":"",name);
  return written>=0 && (size_t)written<n && safeRelative(out);
}

static bool validName(const char *name) {
  if(!name||!*name||strlen(name)>NAME||!strcmp(name,".")||!strcmp(name,".."))return false;
  size_t n=strlen(name);
  if(name[0]==' '||name[n-1]==' '||name[n-1]=='.')return false;
  for(const unsigned char *c=(const unsigned char*)name;*c;++c)
    if(*c<32||*c==127||strchr("/\\:*?\"<>|",*c))return false;
  return true;
}
static bool parentOf(char *out,size_t n,const char *path) {
  if(!safeRelative(path)||!strcmp(path,"/")||strlen(path)>=n)return false;
  copy(out,n,path);
  char *slash=strrchr(out,'/');
  if(slash==out)out[1]=0;else *slash=0;
  return true;
}
static bool unusedPath(const char *physical) {
  struct stat st{};
  return stat(physical,&st)!=0 && errno==ENOENT;
}
static void clearEdit() {editFile[0]=0;editLength=0;editOriginal[0]=0;}
static void rememberEdit(const char *path,const char *bytes,size_t len) {
  copy(editFile,sizeof(editFile),path);memcpy(editOriginal,bytes,len);editOriginal[len]=0;editLength=len;
}
static bool validText(const char *bytes,size_t n) {
  for(size_t i=0;i<n;) {
    unsigned char c=bytes[i++];
    if(c<0x80) {
      if((c<32&&c!='\n'&&c!='\r'&&c!='\t')||c==127)return false;
      continue;
    }
    unsigned extra;uint32_t code,min;
    if(c>=0xC2&&c<=0xDF){extra=1;code=c&31;min=0x80;}
    else if(c>=0xE0&&c<=0xEF){extra=2;code=c&15;min=0x800;}
    else if(c>=0xF0&&c<=0xF4){extra=3;code=c&7;min=0x10000;}
    else return false;
    if(i+extra>n)return false;
    while(extra--){unsigned char d=bytes[i++];if((d&0xC0)!=0x80)return false;code=(code<<6)|(d&63);}
    if(code<min||code>0x10FFFF||(code>=0xD800&&code<=0xDFFF))return false;
  }
  return true;
}

static void result(bool ok,const char *message) {
  worker.ok=ok;
  copy(worker.message,sizeof(worker.message),message);
}
static void spaceInfo() {
  worker.total=worker.freeBytes=0;
  worker.spaceKnown=esp_vfs_fat_info(MOUNT,&worker.total,&worker.freeBytes)==ESP_OK;
}
static bool listDirectory(const char *relative,unsigned offset) {
  if(!worker.mounted){result(false,"Mount a FAT32 card first.");return false;}
  char full[PATH+16];
  if(!fullPath(full,sizeof(full),relative)||offset>=MAX_SCAN) {
    result(false,"Directory path or page is too large.");return false;
  }
  DIR *dir=opendir(full);
  if(!dir){result(false,"Cannot open folder. Check the card; eject before removing.");return false;}
  worker.count=0;worker.more=false;worker.offset=offset;
  copy(worker.directory,sizeof(worker.directory),relative);
  unsigned seen=0;
  bool failed=false;
  while(seen<MAX_SCAN) {
    errno=0;
    struct dirent *de=readdir(dir);
    if(!de){failed=errno!=0;break;}
    if(!strcmp(de->d_name,".")||!strcmp(de->d_name,"..")||(!strcmp(relative,"/")&&!strcasecmp(de->d_name,"CROSTRSH")))continue;
    if(seen++<offset)continue;
    if(seen>offset+PAGE){worker.more=true;break;}
    Entry &entry=worker.entries[worker.count];
    if(strlen(de->d_name)>NAME)continue;
    char child[PATH],physical[PATH+16];
    if(!childPath(child,sizeof(child),relative,de->d_name) ||
       !fullPath(physical,sizeof(physical),child))continue;
    struct stat st{};
    if(stat(physical,&st)!=0){failed=true;continue;}
    if(!S_ISDIR(st.st_mode)&&!S_ISREG(st.st_mode))continue;
    copy(entry.name,sizeof(entry.name),de->d_name);
    entry.directory=S_ISDIR(st.st_mode);
    entry.size=entry.directory?0:(uint64_t)st.st_size;
    ++worker.count;
  }
  closedir(dir);
  if(offset+PAGE>=MAX_SCAN)worker.more=false;
  result(!failed,failed?"Some entries could not be read.":"Folder loaded.");
  return !failed;
}
static void mountCard() {
  worker.retryMount=false;
  if(worker.lockedOut){result(false,"Restart CrowPanel before attempting another mount.");return;}
  if(worker.mounted){listDirectory(worker.directory,worker.offset);return;}
  sdmmc_host_t host=SDMMC_HOST_DEFAULT();
  host.slot=SDMMC_HOST_SLOT_0;
  host.max_freq_khz=10000;
  // Deinit only this slot: never forcibly shut down the shared SDMMC host.
  host.flags=SDMMC_HOST_FLAG_1BIT | SDMMC_HOST_FLAG_DEINIT_ARG;
  host.deinit_p=sdmmc_host_deinit_slot;
  sdmmc_slot_config_t slot=SDMMC_SLOT_CONFIG_DEFAULT();
  slot.width=1;
  slot.clk=GPIO_NUM_43;
  slot.cmd=GPIO_NUM_44;
  slot.d0=GPIO_NUM_39;
  slot.flags|=SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
  esp_vfs_fat_mount_config_t cfg{};
  cfg.format_if_mount_failed=false;
  cfg.max_files=4;
  cfg.allocation_unit_size=16*1024;
  card=nullptr;
  Serial.println("[SD] Mounting: slot 0, 1-bit, CLK43 CMD44 D0=39, 10 MHz.");
  esp_err_t err=esp_vfs_fat_sdmmc_mount(MOUNT,&host,&slot,&cfg,&card);
  if(err!=ESP_OK || !card) {
    worker.mounted=false;worker.count=0;worker.more=false;worker.spaceKnown=false;
    card=nullptr;
    snprintf(worker.message,sizeof(worker.message),"No mounted card (%s). Insert FAT32 card and tap Mount.",esp_err_to_name(err));
    worker.ok=false;
    // Only retry media-like errors. Persistent FAT/no-memory/config errors
    // need user attention, rather than repeated host initialization.
    worker.retryMount=(err==ESP_ERR_TIMEOUT||err==ESP_ERR_NOT_FOUND||err==ESP_ERR_INVALID_RESPONSE);
#if CROW_SD_AUTO_DETECT
    if(worker.retryMount)copy(worker.message,sizeof(worker.message),"No card detected. Insert FAT32 card; retrying automatically.");
#endif
    Serial.printf("[SD] Mount failed: %s\n",esp_err_to_name(err));
    return;
  }
  clearEdit();
  mediaFailures=0;
  worker.mounted=true;
  spaceInfo();
  if(listDirectory("/",0))result(true,"Card mounted. Eject before removing it.");
  Serial.printf("[SD] Mounted, filesystem total=%llu free=%llu bytes\n",
     (unsigned long long)worker.total,(unsigned long long)worker.freeBytes);
}
static void ejectCard() {
  worker.retryMount=false;mediaFailures=0;
  if(!worker.mounted || !card){result(false,"No mounted card.");return;}
  esp_err_t err=esp_vfs_fat_sdcard_unmount(MOUNT,card);
  // The driver may have released resources even if unmount returned an error.
  // Do not reuse the old card pointer; require a reboot if the result is unclear.
  card=nullptr;
  clearEdit();
  worker.mounted=false;worker.count=0;worker.more=false;worker.spaceKnown=false;
  copy(worker.directory,sizeof(worker.directory),"/");
  worker.offset=0;
  if(err==ESP_OK) {
    result(true,"Card ejected. You can remove it safely.");
    Serial.println("[SD] Ejected.");
  } else {
    worker.lockedOut=true;
    result(false,"Eject failed. Power off fully before removing the card.");
    Serial.printf("[SD] Eject failed: %s\n",esp_err_to_name(err));
  }
}
// Called only through the existing serialized command queue. CMD13 is
// read-only; never probe while a file app, music player or transfer owns SD.
static void probeMedia() {
  if(!worker.mounted||!card)return;
  esp_err_t err=sdmmc_get_status(card);
  if(err==ESP_OK){mediaFailures=0;return;}
  if(++mediaFailures<2)return; // one transient SDIO error is not a removal
  Serial.printf("[SD] Card status failed twice (%s); releasing unavailable volume.\n",esp_err_to_name(err));
  ejectCard(); // existing slot-only unmount, never formats
  worker.action=Action::Eject; // invalidate old paths, selection and playlist
  worker.retryMount=!worker.lockedOut;
  result(false,worker.lockedOut?"SD card unavailable. Restart before mounting again.":"SD card unavailable. Reinsert a FAT32 card; checking for media.");
}
static bool isText(const char *path) {
  const char *ext=strrchr(path,'.');
  if(!ext)return false;
  static const char *extensions[]={".txt",".log",".csv",".md",".ini",".json"};
  for(const char *x:extensions)if(!strcasecmp(ext,x))return true;
  return false;
}
static void readText(const char *relative) {
  worker.text[0]=0;worker.editable=false;
  if(!worker.mounted){result(false,"Mount a card first.");return;}
  if(!isText(relative)){result(false,"This file type has no viewer yet.");return;}
  char full[PATH+16];
  if(!fullPath(full,sizeof(full),relative)){result(false,"File path too long.");return;}
  struct stat st{};
  if(stat(full,&st)!=0||!S_ISREG(st.st_mode)){result(false,"Not a regular file.");return;}
  FILE *f=fopen(full,"rb");
  if(!f){result(false,"Cannot open text file.");return;}
  size_t n=fread(worker.text,1,TEXT,f);
  bool error=ferror(f);
  bool truncated=n==TEXT && fgetc(f)!=EOF;
  error=error||ferror(f);
  fclose(f);
  if(error){worker.text[0]=0;result(false,"Read failed. Check the card.");return;}
  worker.text[n]=0;
  copy(worker.file,sizeof(worker.file),relative);
  if(!truncated&&validText(worker.text,n)) {
    rememberEdit(relative,worker.text,n);
    worker.editable=true;
    // LVGL uses LF. Preserve the exact original bytes for change checking.
    size_t j=0;
    for(size_t i=0;i<n;++i){
      if(worker.text[i]=='\r'){
        if(i+1<n&&worker.text[i+1]=='\n')continue;
        worker.text[j++]='\n';
      } else worker.text[j++]=worker.text[i];
    }
    worker.text[j]=0;
    result(true,"Editable text. Save writes UTF-8/LF.");
    return;
  }
  // Large or non-text files: safe printable preview only, never editable.
  for(size_t i=0;i<n;++i) {
    unsigned char c=(unsigned char)worker.text[i];
    if(c=='\r')worker.text[i]=' ';
    else if(c!='\n'&&c!='\t'&&(c<32||c>126))worker.text[i]='?';
  }
  result(true,truncated?"Read-only preview: first 4096 bytes.":"Read-only preview: not valid plain UTF-8 text.");
}
static void refreshAfterWrite() {
  spaceInfo();
  char previous[PATH];copy(previous,sizeof(previous),worker.directory);
  unsigned offset=worker.offset;
  if(!listDirectory(previous,offset))listDirectory("/",0);
  else if(worker.count==0&&offset>=PAGE)listDirectory(previous,offset-PAGE);
}
static bool writeAll(int fd,const char *text,size_t len) {
  size_t done=0;
  while(done<len){
    ssize_t n=write(fd,text+done,len-done);
    if(n<=0)break;
    done+=(size_t)n;
  }
  bool ok=done==len;
  if(fsync(fd)!=0)ok=false;
  if(close(fd)!=0)ok=false;
  return ok;
}
static bool noteBytes(const char *text,size_t &len) {
  len=strnlen(text,NOTE+1);
  if(len>NOTE||!validText(text,len)){result(false,"Text must be valid UTF-8, at most 4096 bytes.");return false;}
  return true;
}
static void saved(const char *relative,const char *text,size_t len) {
  rememberEdit(relative,text,len);
  refreshAfterWrite();
  copy(worker.file,sizeof(worker.file),relative);
  worker.ok=true;
  snprintf(worker.message,sizeof(worker.message),"Saved: %.150s",relative);
  Serial.printf("[SD] Saved %s (%u bytes)\n",relative,(unsigned)len);
}
static void saveNew(const char *folder,const char *text) {
  if(!worker.mounted){result(false,"Mount a card before saving.");return;}
  size_t len;if(!noteBytes(text,len))return;
  char physical[PATH+16],relative[PATH],name[20];
  int fd=-1;
  for(unsigned i=1;i<=9999;++i) {
    snprintf(name,sizeof(name),"Note%04u.txt",i);
    if(!childPath(relative,sizeof(relative),folder,name)||!fullPath(physical,sizeof(physical),relative))break;
    fd=open(physical,O_WRONLY|O_CREAT|O_EXCL,0666);
    if(fd>=0)break;
    if(errno!=EEXIST){result(false,"Cannot create note. Check folder, card and free space.");return;}
    if(i%64==0)delay(1);
  }
  if(fd<0){result(false,"No unused note filename available.");return;}
  if(!writeAll(fd,text,len)){
    // This file was exclusively created by us, not an existing file.
    bool removed=unlink(physical)==0;
    refreshAfterWrite();
    result(false,removed?"Write failed. Draft kept.":"Write failed; partial new file remains. Draft kept.");
    return;
  }
  saved(relative,text,len);
}
static void saveAs(const char *relative,const char *text) {
  if(!worker.mounted){result(false,"Mount a card before saving.");return;}
  size_t len;if(!noteBytes(text,len))return;
  char full[PATH+16];
  if(!safeRelative(relative)||!strcmp(relative,"/")||!validName(strrchr(relative,'/')+1)||
     !isText(relative)||!fullPath(full,sizeof(full),relative)) {
    result(false,"Invalid text filename. Use .txt, .md, .csv, .log, .ini or .json.");return;
  }
  int fd=open(full,O_WRONLY|O_CREAT|O_EXCL,0666);
  if(fd<0){result(false,errno==EEXIST?"File already exists. Choose another name.":"Cannot create file. Check card and free space.");return;}
  if(!writeAll(fd,text,len)){
    bool removed=unlink(full)==0;
    refreshAfterWrite();
    result(false,removed?"Write failed. Draft kept.":"Write failed; partial new file remains. Draft kept.");return;
  }
  saved(relative,text,len);
}
static bool originalUnchanged(const char *full) {
  FILE *f=fopen(full,"rb");if(!f)return false;
  bool same=true;
  for(size_t i=0;i<editLength;++i)if(fgetc(f)!=(unsigned char)editOriginal[i]){same=false;break;}
  if(same&&fgetc(f)!=EOF)same=false;
  if(ferror(f))same=false;
  fclose(f);return same;
}
static void saveEdit(const char *relative,const char *text) {
  if(!worker.mounted||!editFile[0]||strcmp(relative,editFile)){
    result(false,"Original no longer available. Use Save As.");return;
  }
  size_t len;if(!noteBytes(text,len))return;
  char full[PATH+16],parent[PATH],tmp[PATH+16],bak[PATH+16],rel[PATH],name[20];
  if(!fullPath(full,sizeof(full),relative)||!parentOf(parent,sizeof(parent),relative)||!originalUnchanged(full)){
    result(false,"Original changed or is missing. Use Save As to keep your draft.");return;
  }
  // Write a complete, synced temporary file before touching the original.
  // FAT rename is not a transactional operation. A power loss may leave
  // CPxxxx.BAK or CPxxxx.TMP files in the document folder for recovery.
  int fd=-1;
  for(unsigned i=1;i<=9999;++i){
    snprintf(name,sizeof(name),"CP%04u.BAK",i);
    if(!childPath(rel,sizeof(rel),parent,name)||!fullPath(bak,sizeof(bak),rel))break;
    if(!unusedPath(bak))continue;
    snprintf(name,sizeof(name),"CP%04u.TMP",i);
    if(!childPath(rel,sizeof(rel),parent,name)||!fullPath(tmp,sizeof(tmp),rel))break;
    fd=open(tmp,O_WRONLY|O_CREAT|O_EXCL,0666);
    if(fd>=0)break;
    if(errno!=EEXIST)break;
    if(i%64==0)delay(1);
  }
  if(fd<0){result(false,"Cannot create temporary file. Draft kept.");return;}
  if(!writeAll(fd,text,len)){
    unlink(tmp);refreshAfterWrite();result(false,"Temporary write failed. Original unchanged; draft kept.");return;
  }
  if(!unusedPath(bak)||rename(full,bak)!=0){
    unlink(tmp);refreshAfterWrite();result(false,"Could not back up original. Draft kept.");return;
  }
  if(!unusedPath(full)||rename(tmp,full)!=0){
    bool restored=unusedPath(full)&&rename(bak,full)==0;
    if(restored)unlink(tmp);
    refreshAfterWrite();
    result(false,restored?"Save failed; original restored. Draft kept.":"Save failed. Keep CPxxxx.BAK/TMP in this folder for recovery; draft kept.");
    return;
  }
  bool removed=unlink(bak)==0;
  saved(relative,text,len);
  if(!removed)result(true,"Saved successfully. CPxxxx.BAK backup remains in the folder.");
}
static void makeFolder(const char *parent,const char *name) {
  if(!worker.mounted){result(false,"Mount a card first.");return;}
  char rel[PATH],full[PATH+16];
  if(!validName(name)||!childPath(rel,sizeof(rel),parent,name)||!fullPath(full,sizeof(full),rel)){
    result(false,"Invalid folder name.");return;
  }
  if(mkdir(full,0777)!=0){result(false,"Cannot create folder. Name may already exist.");return;}
  refreshAfterWrite();result(true,"Folder created.");
}
static void renameEntry(const char *relative,const char *name) {
  if(!worker.mounted){result(false,"Mount a card first.");return;}
  char parent[PATH],dest[PATH],srcFull[PATH+16],destFull[PATH+16];
  if(!validName(name)||!parentOf(parent,sizeof(parent),relative)||
     !childPath(dest,sizeof(dest),parent,name)||!fullPath(srcFull,sizeof(srcFull),relative)||
     !fullPath(destFull,sizeof(destFull),dest)){result(false,"Invalid name or path.");return;}
  if(!strcmp(relative,dest)){result(true,"Name unchanged.");return;}
  if(!unusedPath(destFull)){result(false,"Name already exists (including case-only FAT names).");return;}
  if(rename(srcFull,destFull)!=0){result(false,"Rename failed. Check card and filename.");return;}
  if(editFile[0]&&!strncasecmp(relative,editFile,strlen(relative))&&(editFile[strlen(relative)]==0||editFile[strlen(relative)]=='/'))clearEdit();
  refreshAfterWrite();result(true,"Renamed.");
}
static void removeEntry(const char *relative) {
  if(!worker.mounted){result(false,"Mount a card first.");return;}
  char full[PATH+16];struct stat st{};
  if(!safeRelative(relative)||!strcmp(relative,"/")||!fullPath(full,sizeof(full),relative)||
     stat(full,&st)!=0){result(false,"Cannot delete this entry.");return;}
  // Never recurse. Non-empty folders are refused by rmdir.
  int rc=S_ISDIR(st.st_mode)?rmdir(full):(S_ISREG(st.st_mode)?unlink(full):-1);
  if(rc!=0){result(false,S_ISDIR(st.st_mode)?"Folder must be empty before deleting.":"Delete failed.");return;}
  if(editFile[0]&&!strncasecmp(relative,editFile,strlen(relative))&&(editFile[strlen(relative)]==0||editFile[strlen(relative)]=='/'))clearEdit();
  refreshAfterWrite();result(true,"Deleted.");
}
static void formatCard(const char *confirmation) {
  if(!worker.mounted||!card||strcmp(confirmation,"ERASE")){
    result(false,"Mount a FAT card and confirm ERASE first.");return;
  }
  Serial.println("[SD] User-confirmed format of mounted SD card.");
  clearEdit();
  esp_err_t err=esp_vfs_fat_sdcard_format(MOUNT,card);
  if(err!=ESP_OK) {
    // Format can fail to remount. Do not use an uncertain handle again.
    card=nullptr;worker.mounted=false;worker.lockedOut=true;worker.spaceKnown=false;
    worker.count=0;worker.more=false;worker.offset=0;copy(worker.directory,sizeof(worker.directory),"/");
    result(false,"Format failed or remount failed. Power off; check card on a computer.");
    Serial.printf("[SD] Format failed: %s\n",esp_err_to_name(err));return;
  }
  spaceInfo();
  if(!listDirectory("/",0)){
    worker.mounted=false;worker.lockedOut=true;worker.spaceKnown=false;worker.count=0;worker.more=false;card=nullptr;
    result(false,"Format returned success but card cannot be read. Power off and check card.");return;
  }
  result(true,"SD card formatted. All previous files removed.");
  Serial.println("[SD] Format completed.");
}
#include "CrowFileTransfer.h"
#include "CrowTrashEngine.h"
static bool trashCmdInt=false;
static unsigned trashRevision=0,backupRevision=0;
static bool backupOK=false;
static char backupMessage[180]{},trashMessage[180]{};
static void dispatch(const Command &command) {
  worker.action=command.action;
  switch(command.action) {
    case Action::Mount: mountCard();break;
    case Action::Eject: ejectCard();break;
    case Action::List: if(worker.mounted)spaceInfo();listDirectory(command.path,command.offset);break;
    case Action::Read: readText(command.path);break;
    case Action::Save: saveNew(command.path,command.text);break;
    case Action::SaveAs: saveAs(command.path,command.text);break;
    case Action::SaveEdit: saveEdit(command.path,command.text);break;
    case Action::Mkdir: makeFolder(command.path,command.name);break;
    case Action::Rename: renameEntry(command.path,command.name);break;
    case Action::Remove: removeEntry(command.path);break;
    case Action::Format: formatCard(command.name);break;
    case Action::Probe: probeMedia();break;
    case Action::Space: if(worker.mounted)spaceInfo();break;
    case Action::Transfer: transferFiles(command);break;
    case Action::TrashList:case Action::TrashMove:case Action::TrashRestore:case Action::TrashEmpty:trashDispatch(command);break;
    case Action::Backup:if(backupJob)backupJob(command);else result(false,"Backup unavailable.");break;
  }
}
static void service() {
  if(!commands || xQueueReceive(commands,&inbound,0)!=pdPASS)return;
  dispatch(inbound);
  bool media=inbound.action==Action::Mount||inbound.action==Action::Eject||(inbound.action==Action::Probe&&!worker.mounted)||inbound.action==Action::Format;
  if(media){trashFlags(trashCmdInt);if(!worker.mounted&&!trashWork.internal){trashWork.count=0;trashWork.more=false;}}
  if(inbound.action==Action::Backup){if(worker.mounted)spaceInfo();volatile char*p=inbound.text;for(size_t i=0;i<sizeof(inbound.text);i++)p[i]=0;}
  // Publish only completed IO, under the UI lock. No filesystem access in UI callbacks.
  if(lvgl_port_lock(-1)){
    if(media||trashAction(inbound.action)){trashUi=trashWork;copy(trashMessage,sizeof(trashMessage),worker.message);++trashRevision;}
    if(inbound.action==Action::TrashList){
      busy=false;dirty=true;lvgl_port_unlock();return;
    }
    if(inbound.action==Action::Backup){
      volatile char*p=outbound.text;for(size_t i=0;i<sizeof(outbound.text);i++)p[i]=0;
      backupOK=worker.ok;copy(backupMessage,sizeof(backupMessage),worker.message);++backupRevision;
      busy=false;dirty=true;
      ui.total=worker.total;ui.freeBytes=worker.freeBytes;ui.spaceKnown=worker.spaceKnown;
      lvgl_port_unlock();return;
    }
    // An applet capacity refresh does not postpone the media-detection probe.
    if(inbound.action!=Action::Space)lastMediaCheck=millis();
    if(inbound.action==Action::Space){
      // Publish capacity only. Never reset directory, selection or playlist.
      ui.total=worker.total;ui.freeBytes=worker.freeBytes;
      ui.spaceKnown=worker.mounted&&worker.spaceKnown;
      busy=false;dirty=true;
    } else if(inbound.action==Action::Probe&&worker.mounted) {
      // A quiet status check must not reset selection, paths or playlist revision.
      busy=false;dirty=true;
    } else {ui=worker;completed=true;dirty=true;}
    lvgl_port_unlock();
  }
}
static bool enqueue(Action action,const char *path=nullptr,unsigned offset=0,const char *text=nullptr,const char *name=nullptr) {
  if(restartPending||!commands||busy||musicLease.load()||appLease.load())return false;
  if(path && strlen(path)>=PATH)return false;
  if(text && strlen(text)>NOTE)return false;
  if(name && strlen(name)>NAME)return false;
  memset(&outbound,0,sizeof(outbound));
  outbound.action=action;outbound.offset=offset;
  if(path)copy(outbound.path,sizeof(outbound.path),path);
  if(text)copy(outbound.text,sizeof(outbound.text),text);
  if(name)copy(outbound.name,sizeof(outbound.name),name);
  trashCmdInt=intMounted&&intMounted();
  if(xQueueSend(commands,&outbound,0)!=pdPASS){if(action==Action::Backup)memset(outbound.text,0,sizeof(outbound.text));return false;}
  if(action==Action::Eject)autoMountPaused=true;
  else if(action==Action::Mount)autoMountPaused=false;
  busy=true;if(action!=Action::Probe&&action!=Action::Space)dirty=true;
  return true;
}
static void init() {
  copy(worker.directory,sizeof(worker.directory),"/");
  copy(ui.directory,sizeof(ui.directory),"/");
  copy(ui.message,sizeof(ui.message),"Insert a FAT32 card and tap Mount.");
  commands=xQueueCreate(1,sizeof(Command));
  if(!commands){copy(ui.message,sizeof(ui.message),"SD command queue unavailable.");return;}
  lastMediaCheck=millis();autoMountPaused=false;
  if(crowStartupPrefs::autoDisk())enqueue(Action::Mount); // boot attempt; later checks only when idle
  else autoMountPaused=true; // manual Mount still available
}
static void closeMenu(){if(g_menu_dropdown){lv_obj_del(g_menu_dropdown);g_menu_dropdown=nullptr;}}
static bool blocked(){return restartPending||busy||musicLease.load()||appLease.load()||prompt!=Prompt::None;}
static void request(lv_event_t*){if(prompt==Prompt::None)browserRequested=true;}
static void requestNote(lv_event_t*){if(prompt==Prompt::None)noteRequested=true;}
static void requestSettings(lv_event_t*){if(prompt==Prompt::None)settingsRequested=true;}
static void destroyWindow(lv_obj_t *win){if(win){if(g_active_window==win)g_active_window=nullptr;lv_obj_del(win);}}
static bool noteChanged(){return noteArea&&strcmp(lv_textarea_get_text(noteArea),noteOriginal);}
static bool docWithin(const char *path) {
  if(!noteWin||!noteFile[0])return false;
  size_t n=strlen(path);
  return !strncasecmp(path,noteFile,n)&&(noteFile[n]==0||noteFile[n]=='/');
}
#include "CrowFileClipboard.h"
static bool queueTrash(Action a,bool internal,const char*path=nullptr,unsigned offset=0){
  if(internal&&(!intReady||!intReady()))return false;
  if(!internal&&!ui.mounted)return false;
  char flags[]={internal?'I':'E',intMounted&&intMounted()?'1':'0',0};
  return enqueue(a,path,offset,nullptr,flags);
}
static void mountCb(lv_event_t*){if(!blocked())enqueue(Action::Mount);}
static void ejectCb(lv_event_t*){if(!blocked())enqueue(Action::Eject);}
static void refreshCb(lv_event_t*){if(ui.mounted&&!blocked())enqueue(Action::List,ui.directory,ui.offset);}
static void upCb(lv_event_t*) {
  if(!ui.mounted||blocked()||!strcmp(ui.directory,"/"))return;
  char p[PATH];if(parentOf(p,sizeof(p),ui.directory))enqueue(Action::List,p,0);
}
static void prevCb(lv_event_t*){if(!blocked()&&ui.offset>=PAGE)enqueue(Action::List,ui.directory,ui.offset-PAGE);}
static void nextCb(lv_event_t*){if(!blocked()&&ui.more)enqueue(Action::List,ui.directory,ui.offset+PAGE);}
static bool selectedPath(char *out,size_t n) {
  return ui.mounted&&selected>=0&&(unsigned)selected<ui.count&&
    childPath(out,n,ui.directory,ui.entries[selected].name);
}
static void rowCb(lv_event_t *e) {
  unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);
  if(blocked()||!ui.mounted||i>=ui.count)return;
  selected=(int)i;dirty=true;
}
static void openTextSelected(lv_event_t*) {
  if(blocked())return;
  char path[PATH];if(!selectedPath(path,sizeof(path))||ui.entries[selected].directory||!isText(path))return;
  if(noteChanged()){networkLabel(status,"Save or close the current Text Pad draft before opening another file.");return;}
  enqueue(Action::Read,path);
}
static void openSelected(lv_event_t*) {
  if(blocked())return;
  char path[PATH];if(!selectedPath(path,sizeof(path)))return;
  if(ui.entries[selected].directory){enqueue(Action::List,path);return;}
  if(fileAssociation&&fileAssociation(path))return;
  openTextSelected(nullptr);
}
static bool ask(Prompt kind,const char *path="",const char *initial="") {
  if(blocked())return false;
  copy(promptPath,sizeof(promptPath),path);
  copy(promptInitial,sizeof(promptInitial),initial);
  prompt=kind;promptRequested=true;dirty=true;return true;
}
static void folderCb(lv_event_t*){if(ui.mounted)ask(Prompt::Folder,ui.directory);}
static void renameCb(lv_event_t*) {
  if(blocked())return;
  char path[PATH];if(!selectedPath(path,sizeof(path)))return;
  if(docWithin(path)){networkLabel(status,"Close this document before renaming it or its folder.");return;}
  ask(Prompt::Rename,path,ui.entries[selected].name);
}
static void removeCb(lv_event_t*) {
  if(blocked())return;
  char path[PATH];if(!selectedPath(path,sizeof(path)))return;
  if(docWithin(path)){networkLabel(status,"Close this document before deleting it or its folder.");return;}
  if(!transferPath(path,false)){networkLabel(status,"Protected system files cannot be moved to Trash.");return;}
  ask(Prompt::Remove,path);
}
static void browserDeleted(lv_event_t *e) {
  if(lv_event_get_target(e)!=browser)return;
  browser=cardInfo=pathLabel=status=nullptr;
  mountButton=ejectButton=refreshButton=upButton=prevButton=nextButton=newButton=nullptr;
  openButton=renameButton=removeButton=folderButton=nullptr;
  for(auto &row:rows)row=nullptr;
  resetFilesPanel();
  selected=-1;
}
static void noteDeleted(lv_event_t *e) {
  if(lv_event_get_target(e)!=noteWin)return;
#if LV_USE_KEYBOARD
  if(keyboard)lv_keyboard_set_textarea(keyboard,nullptr);
#endif
  noteWin=noteArea=noteStatus=noteSave=keyboard=nullptr;
  noteName=noteSaveAs=noteNew=nullptr;noteFile[0]=noteOriginal[0]=0;
  dirty=true;
}
static void noteClose(lv_event_t*) {
  if(blocked()||!noteWin)return;
  if(noteChanged()){ask(Prompt::DiscardClose);return;}
  destroyWindow(noteWin);
}
static void viewerDeleted(lv_event_t *e){if(lv_event_get_target(e)==viewer)viewer=nullptr;}
static void viewerOpen() {
  destroyWindow(viewer);
  viewer=make_window("SD text preview",112,40,800,480);
  lv_obj_add_event_cb(viewer,viewerDeleted,LV_EVENT_DELETE,nullptr);
  lv_obj_t *name=make_label(viewer,ui.file,12,39,&lv_font_montserrat_14,C_BLACK);
  lv_obj_set_width(name,760);lv_label_set_long_mode(name,LV_LABEL_LONG_DOT);
  make_label(viewer,ui.message,12,65,&lv_font_montserrat_14,C_DARK);
  lv_obj_t *box=lv_obj_create(viewer);
  lv_obj_set_pos(box,12,92);lv_obj_set_size(box,760,362);
  lv_obj_set_style_bg_color(box,lv_color_white(),0);
  lv_obj_set_style_pad_all(box,8,0);
  lv_obj_set_scroll_dir(box,LV_DIR_VER);
  lv_obj_set_scrollbar_mode(box,LV_SCROLLBAR_MODE_AUTO);
  lv_obj_t *label=make_label(box,ui.text,0,0,&lv_font_montserrat_14,C_BLACK);
  lv_obj_set_width(label,730);lv_label_set_long_mode(label,LV_LABEL_LONG_WRAP);
}
static void updateNoteName() {
  char buf[PATH+24];
  snprintf(buf,sizeof(buf),"%s%s",noteFile[0]?"File: ":"New note — folder: ",noteFile[0]?noteFile:noteFolder);
  networkLabel(noteName,buf);
}
static void resetNote() {
  noteFile[0]=noteOriginal[0]=0;
  copy(noteFolder,sizeof(noteFolder),ui.mounted?ui.directory:"/");
  if(noteArea)lv_textarea_set_text(noteArea,"");
  updateNoteName();
  networkLabel(noteStatus,"New note. Save assigns a filename; Save As lets you name it.");
}
static void noteNewCb(lv_event_t*) {
  if(blocked()||!noteArea)return;
  if(noteChanged()){ask(Prompt::DiscardNew);return;}
  resetNote();
}
static void browserNewCb(lv_event_t*) {
  if(blocked())return;
  if(noteWin){set_active(noteWin);noteNewCb(nullptr);}
  else requestNote(nullptr);
}
static void noteSaveCb(lv_event_t*) {
  if(!noteArea||blocked())return;
  if(!ui.mounted){networkLabel(noteStatus,"Mount an SD card first.");return;}
  const char *text=lv_textarea_get_text(noteArea);
  if(!text||strlen(text)>NOTE){networkLabel(noteStatus,"Note exceeds 4096 bytes.");return;}
  if(enqueue(noteFile[0]?Action::SaveEdit:Action::Save,noteFile[0]?noteFile:noteFolder,0,text))
    networkLabel(noteStatus,"Saving to SD...");
}
static void noteSaveAsCb(lv_event_t*) {
  if(!noteArea||blocked())return;
  if(!ui.mounted){networkLabel(noteStatus,"Mount an SD card first.");return;}
  if(strlen(lv_textarea_get_text(noteArea))>NOTE){networkLabel(noteStatus,"Note exceeds 4096 bytes.");return;}
  ask(Prompt::SaveAs,browser?ui.directory:noteFolder,"Note.txt");
}
#if LV_USE_KEYBOARD
static void noteFocus(lv_event_t*) {
  if(keyboard&&noteArea&&!blocked()){
    lv_obj_clear_flag(keyboard,LV_OBJ_FLAG_HIDDEN);lv_keyboard_set_textarea(keyboard,noteArea);
  }
}
#endif
static void openNote() {
  closeMenu();
  if(noteWin){set_active(noteWin);return;}
  noteWin=make_window_with_close("Text Pad",90,9,844,524,noteClose);
  lv_obj_add_event_cb(noteWin,noteDeleted,LV_EVENT_DELETE,nullptr);
  noteName=make_label(noteWin,"",10,38,&lv_font_montserrat_14,C_BLACK);
  lv_obj_set_width(noteName,810);lv_label_set_long_mode(noteName,LV_LABEL_LONG_DOT);
  noteArea=lv_textarea_create(noteWin);
  crowPlatinum::field(noteArea);
  lv_obj_set_pos(noteArea,10,61);lv_obj_set_size(noteArea,810,141);
  lv_textarea_set_one_line(noteArea,false);
  lv_textarea_set_max_length(noteArea,NOTE);
  lv_textarea_set_placeholder_text(noteArea,"Write a note...");
  lv_obj_set_style_text_font(noteArea,crowAccess::textFont(&lv_font_montserrat_16),0);
  noteSave=netButton(noteWin,"Save",10,210,130,39,noteSaveCb);
  noteSaveAs=netButton(noteWin,"Save As...",148,210,160,39,noteSaveAsCb);
  noteNew=netButton(noteWin,"New note",316,210,140,39,noteNewCb);
  noteStatus=make_label(noteWin,"",10,253,&lv_font_montserrat_14,C_DARK);
  lv_obj_set_width(noteStatus,810);lv_label_set_long_mode(noteStatus,LV_LABEL_LONG_DOT);
#if LV_USE_KEYBOARD
  keyboard=lv_keyboard_create(noteWin);
  lv_obj_set_size(keyboard,810,222);
  lv_obj_align(keyboard,LV_ALIGN_TOP_LEFT,10,278);
  lv_obj_set_style_text_font(keyboard,crowAccess::keyFont(&lv_font_montserrat_16),0);
  lv_obj_set_style_text_font(keyboard,crowAccess::keyFont(&lv_font_montserrat_16),LV_PART_ITEMS);
  lv_keyboard_set_mode(keyboard,LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_keyboard_set_textarea(keyboard,noteArea);
  lv_obj_clear_flag(keyboard,LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_event_cb(noteArea,noteFocus,LV_EVENT_FOCUSED,nullptr);
  lv_obj_add_event_cb(noteArea,noteFocus,LV_EVENT_CLICKED,nullptr);
#endif
  resetNote();dirty=true;
}
static void loadNote() {
  openNote();
  copy(noteFile,sizeof(noteFile),ui.file);
  parentOf(noteFolder,sizeof(noteFolder),noteFile);
  copy(noteOriginal,sizeof(noteOriginal),ui.text);
  lv_textarea_set_text(noteArea,ui.text);
  updateNoteName();networkLabel(noteStatus,ui.message);
}
static void settingsDeleted(lv_event_t *e) {
  if(lv_event_get_target(e)!=settings)return;
  crowTransfer::settingsClosed();
  settings=settingsInfo=settingsStatus=formatButton=nullptr;
}
static void formatCb(lv_event_t*) {
  if(blocked()||!ui.mounted)return;
  if(noteWin){networkLabel(settingsStatus,"Close Text Pad before formatting.");return;}
  ask(Prompt::Format);
}
static void openSettings() {
  closeMenu();
  if(settings){set_active(settings);dirty=true;return;}
  settings=make_window("Disk Settings",237,67,550,414);
  lv_obj_add_event_cb(settings,settingsDeleted,LV_EVENT_DELETE,nullptr);
  settingsInfo=make_label(settings,"",14,42,&lv_font_montserrat_16,C_BLACK);
  lv_obj_set_width(settingsInfo,510);lv_label_set_long_mode(settingsInfo,LV_LABEL_LONG_WRAP);
  lv_obj_t *warning=make_label(settings,"Formatting erases every file on the mounted SD card. Back up your data first.",14,101,&lv_font_montserrat_14,C_DARK);
  lv_obj_set_width(warning,510);lv_label_set_long_mode(warning,LV_LABEL_LONG_WRAP);
  formatButton=netButton(settings,"Format SD card...",14,160,260,43,formatCb);
  settingsStatus=make_label(settings,"",14,217,&lv_font_montserrat_14,C_DARK);
  lv_obj_set_width(settingsStatus,510);lv_label_set_long_mode(settingsStatus,LV_LABEL_LONG_WRAP);
  crowTransfer::addSettings(settings);
  dirty=true;
}
static void dialogDeleted(lv_event_t *e) {
  if(lv_event_get_target(e)!=dialog)return;
#if LV_USE_KEYBOARD
  if(dialogKeyboard)lv_keyboard_set_textarea(dialogKeyboard,nullptr);
#endif
  dialog=dialogField=dialogKeyboard=dialogStatus=nullptr;
  prompt=Prompt::None;promptRequested=false;dirty=true;
}
static void cancelPrompt(lv_event_t*) {destroyWindow(dialog);}
static void confirmPrompt(lv_event_t*) {
  if(!dialog||busy||prompt==Prompt::None)return;
  bool queued=false;
  const char *input=dialogField?lv_textarea_get_text(dialogField):"";
  char name[NAME+1],path[PATH];
  if(strlen(input)>NAME){networkLabel(dialogStatus,"Name is too long.");return;}
  switch(prompt) {
    case Prompt::Folder:
      if(!validName(input)){networkLabel(dialogStatus,"Enter a valid FAT folder name.");return;}
      queued=enqueue(Action::Mkdir,promptPath,0,nullptr,input);break;
    case Prompt::Rename:
      if(!validName(input)){networkLabel(dialogStatus,"Enter a valid FAT filename.");return;}
      if(docWithin(promptPath)){networkLabel(dialogStatus,"Close the document first.");return;}
      queued=enqueue(Action::Rename,promptPath,0,nullptr,input);break;
    case Prompt::Remove:
      if(docWithin(promptPath)){networkLabel(dialogStatus,"Close the document first.");return;}
      queued=queueTrash(Action::TrashMove,false,promptPath);break;
    case Prompt::SaveAs:
      if(!noteArea||!validName(input)){networkLabel(dialogStatus,"Enter a valid filename.");return;}
      copy(name,sizeof(name),input);
      if(!strchr(name,'.')){
        if(strlen(name)+4>NAME){networkLabel(dialogStatus,"Name is too long.");return;}
        strcat(name,".txt");
      }
      if(!isText(name)||!childPath(path,sizeof(path),promptPath,name)){
        networkLabel(dialogStatus,"Use a text extension (.txt, .md, .csv, .log, .ini, .json).");return;
      }
      if(strlen(lv_textarea_get_text(noteArea))>NOTE){networkLabel(dialogStatus,"Note exceeds 4096 bytes.");return;}
      queued=enqueue(Action::SaveAs,path,0,lv_textarea_get_text(noteArea));break;
    case Prompt::Format:
      if(noteWin||strcmp(input,"ERASE")){
        networkLabel(dialogStatus,"Close Text Pad and type ERASE (uppercase) exactly.");return;
      }
      if(ui.mounted)queued=enqueue(Action::Format,nullptr,0,nullptr,"ERASE");
      break;
    case Prompt::DiscardClose:
      destroyWindow(dialog);destroyWindow(noteWin);return;
    case Prompt::DiscardNew:
      destroyWindow(dialog);resetNote();return;
    default:return;
  }
  if(queued)destroyWindow(dialog);
  else networkLabel(dialogStatus,"Cannot start operation. Try again.");
}
static void openPrompt() {
  if(prompt==Prompt::None||dialog)return;
  closeMenu();
  const bool typed=prompt==Prompt::Folder||prompt==Prompt::Rename||prompt==Prompt::SaveAs||prompt==Prompt::Format;
  const char *title="",*message="",*confirm="OK";
  switch(prompt){
    case Prompt::Folder:title="New folder";message="Create a folder in:";confirm="Create";break;
    case Prompt::Rename:title="Rename";message="Rename this entry:";confirm="Rename";break;
    case Prompt::Remove:title="Move to Trash";message="Move this file or folder to Trash? You can put it back later.";confirm="Move to Trash";break;
    case Prompt::SaveAs:title="Save As";message="Save a new file in this folder (never overwrite):";confirm="Save";break;
    case Prompt::Format:title="Confirm SD format";message="ALL files on the SD card will be erased. Type ERASE to confirm.";confirm="Format card";break;
    case Prompt::DiscardClose:title="Unsaved changes";message="Close Text Pad and discard the unsaved draft?";confirm="Discard";break;
    case Prompt::DiscardNew:title="Unsaved changes";message="Discard the unsaved draft and start a new note?";confirm="Discard";break;
    default:return;
  }
  int w=844,h=typed?460:(prompt==Prompt::Remove?330:240);
  dialog=make_window(title,90,typed?42:(547-h)/2,w,h);
  lv_obj_add_event_cb(dialog,dialogDeleted,LV_EVENT_DELETE,nullptr);
  lv_obj_t *label=make_label(dialog,message,12,39,&lv_font_montserrat_16,C_BLACK);
  lv_obj_set_width(label,810);lv_label_set_long_mode(label,LV_LABEL_LONG_WRAP);
  if(promptPath[0]){
    lv_obj_t *pathLabel=make_label(dialog,promptPath,12,72,&lv_font_montserrat_14,C_DARK);
    lv_obj_set_width(pathLabel,810);lv_label_set_long_mode(pathLabel,prompt==Prompt::Remove?LV_LABEL_LONG_WRAP:LV_LABEL_LONG_DOT);
  }
  if(typed){
    dialogField=lv_textarea_create(dialog);
    lv_obj_set_pos(dialogField,12,101);lv_obj_set_size(dialogField,808,42);
    lv_textarea_set_one_line(dialogField,true);
    lv_textarea_set_max_length(dialogField,NAME);
    lv_textarea_set_text(dialogField,promptInitial);
    lv_obj_set_style_text_font(dialogField,&lv_font_montserrat_16,0);
#if LV_USE_KEYBOARD
    dialogKeyboard=lv_keyboard_create(dialog);
    lv_obj_set_size(dialogKeyboard,808,220);
    lv_obj_align(dialogKeyboard,LV_ALIGN_TOP_LEFT,12,151);
    lv_obj_set_style_text_font(dialogKeyboard,crowAccess::keyFont(&lv_font_montserrat_16),LV_PART_ITEMS);
    lv_keyboard_set_mode(dialogKeyboard,prompt==Prompt::Format?LV_KEYBOARD_MODE_TEXT_UPPER:LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_textarea(dialogKeyboard,dialogField);
#endif
  }
  int y=typed?379:(prompt==Prompt::Remove?232:142);
  netButton(dialog,"Cancel",12,y,145,38,cancelPrompt);
  netButton(dialog,confirm,165,y,200,38,confirmPrompt);
  dialogStatus=make_label(dialog,"",12,y+41,&lv_font_montserrat_14,C_DARK);
  lv_obj_set_width(dialogStatus,808);lv_label_set_long_mode(dialogStatus,LV_LABEL_LONG_DOT);
}
#include "CrowFilesPanel.h"
static void renderBrowser() {
  // The attached widget is the label; hide/show its whole desktop tile,
  // not merely the label, and leave the Apps-folder SD Card launcher available.
  if(desktopLabel) {
    lv_obj_t *tile=lv_obj_get_parent(desktopLabel);
    bool visible=ui.mounted&&!ui.lockedOut;
    if(tile&&lv_obj_has_flag(tile,LV_OBJ_FLAG_HIDDEN)==visible) {
      if(visible)lv_obj_clear_flag(tile,LV_OBJ_FLAG_HIDDEN);
      else lv_obj_add_flag(tile,LV_OBJ_FLAG_HIDDEN);
    }
    networkLabel(desktopLabel,"Ext Disk");
  }
  bool locked=blocked();
  netDisable(noteSave,locked||!ui.mounted);
  netDisable(noteSaveAs,locked||!ui.mounted);
  netDisable(noteNew,locked);
  netDisable(noteArea,locked);
  netDisable(keyboard,locked);
  char buf[PATH+96];
  if(ui.mounted&&ui.spaceKnown) {
    snprintf(buf,sizeof(buf),"FAT: %.2f GB total  |  %.2f GB free",
      ui.total/1000000000.0,ui.freeBytes/1000000000.0);
  } else copy(buf,sizeof(buf),ui.mounted?"SD card mounted (capacity unavailable)":"SD card not mounted");
  networkLabel(settingsInfo,buf);
  netDisable(formatButton,locked||!ui.mounted||noteWin);
  if(settings)networkLabel(settingsStatus,appLease.load()?"Another app is using the SD card. Please wait.":musicLease.load()?"Stop Player before using the SD card.":busy?"Working with SD card...":noteWin?"Close Text Pad before formatting.":ui.message);
  if(!browser)return;
  renderFilesPanel(buf,locked);
}
static void openBrowser() {
  closeMenu();
  if(browser){set_active(browser);renderBrowser();return;}
  buildFilesPanel();
  renderBrowser();
}
static void uiService(lv_timer_t*) {
  if(renderedMusicLease!=musicLease.load()||renderedAppLease!=appLease.load()){renderedMusicLease=musicLease.load();renderedAppLease=appLease.load();dirty=true;}
  if(completed){
    if(ui.action!=Action::List&&ui.action!=Action::Read&&!(ui.action==Action::Mount&&!ui.mounted))++musicRevision;
    using crowCoreEvents::Source;
    if(ui.action==Action::Mount&&ui.ok&&ui.mounted)crowCoreEvents::post(Source::Disk,"EXT Disk mounted",false,true);
    else if(ui.action==Action::Eject)crowCoreEvents::post(Source::Disk,ui.ok?"EXT Disk ejected":"EXT Disk removed or unavailable",!ui.ok,true);
    else if(!ui.ok&&ui.action!=Action::Probe&&ui.action!=Action::Mount)crowCoreEvents::post(Source::Disk,"File operation failed",true,true);
    else if(ui.action==Action::Format&&ui.ok)crowCoreEvents::post(Source::Disk,"EXT Disk formatted",false,true);
    completed=false;busy=false;dirty=true;selected=-1;selectionMask=0;lastFileTap=-1;
    if(trashAction(ui.action)&&ui.action!=Action::TrashList){++transferSerial;transferIntAffected=outbound.name[0]=='I';copy(transferMessage,sizeof(transferMessage),ui.message);if(ui.action==Action::TrashMove&&clipCount)clearClipboard();}
    if(ui.action==Action::Transfer){++transferSerial;transferIntAffected=outbound.name[1]=='I'||outbound.name[2]=='I';copy(transferMessage,sizeof(transferMessage),ui.message);if(clipCut&&(ui.ok||transferChanged))clearClipboard();}
    if((ui.action==Action::Mount&&ui.mounted)||ui.action==Action::Eject||ui.action==Action::Format||!ui.mounted){
      if(clipCount&&!clipInt)clearClipboard();
    }
    if((ui.action==Action::Mount&&ui.mounted)||ui.action==Action::Eject||ui.action==Action::Format){
      // Never retain a path binding across removal/reformat. Keep draft RAM text.
      if(noteWin){
        if(noteFile[0]){noteFile[0]=0;noteOriginal[0]=0;}
        copy(noteFolder,sizeof(noteFolder),"/");
        updateNoteName();networkLabel(noteStatus,"Card changed. Draft retained; Save As to keep it.");
      }
      destroyWindow(viewer);
    }
    if(ui.action==Action::Read&&ui.ok){
      if(ui.editable)loadNote();else viewerOpen();
    }
    if(ui.action==Action::Save||ui.action==Action::SaveAs||ui.action==Action::SaveEdit){
      if(noteWin){
        if(ui.ok){
          copy(noteFile,sizeof(noteFile),ui.file);parentOf(noteFolder,sizeof(noteFolder),noteFile);
          copy(noteOriginal,sizeof(noteOriginal),outbound.text);updateNoteName();
        }
        networkLabel(noteStatus,ui.message);
      }
    }
  }
  if(browserRequested){browserRequested=false;if(prompt==Prompt::None)openBrowser();}
  if(noteRequested){noteRequested=false;if(prompt==Prompt::None)openNote();}
  if(settingsRequested){settingsRequested=false;if(prompt==Prompt::None)openSettings();}
  if(promptRequested){promptRequested=false;openPrompt();}
  // Checks use the same command queue and lease as all existing SD operations.
  // Never attempt to mount again just after the user intentionally ejected it.
  #if CROW_SD_AUTO_DETECT
  if(commands&&!blocked()&&!ui.lockedOut) {
    uint32_t now=millis();
    if(ui.mounted&&uint32_t(now-lastMediaCheck)>=MEDIA_CHECK_MS) {
      if(enqueue(Action::Probe)) lastMediaCheck=now;
    } else if(!ui.mounted&&!autoMountPaused&&ui.retryMount&&
              uint32_t(now-lastMediaCheck)>=MEDIA_RETRY_MS) {
      if(enqueue(Action::Mount)) lastMediaCheck=now;
    }
  }
  #endif
  if(!dirty)return;
  dirty=false;renderBrowser();
}
static void startUi(){lv_timer_create(uiService,150,nullptr);}
static void attachDesktopLabel(lv_obj_t *label){desktopLabel=label;renderBrowser();}
} // namespace storage
