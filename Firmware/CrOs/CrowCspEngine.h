#pragma once
#include "CrowCspFormat.h"
#include "CrowLuaRuntime.h"
#include <esp_heap_caps.h>
#include <new>
#include <atomic>
// GUI submits work with the existing SD lease; Arduino loop owns all file IO.
// Only bounded PSRAM workspaces are allocated; no additional RTOS task.
namespace crowCsp {
using namespace crowCspFormat;
static constexpr unsigned MAX_APPS=16,SCAN_LIMIT=96,BLOCK=1024;
static constexpr const char* ROOT="/CroS",*INSTALLED="/CroS/Installed";
enum class Job:uint8_t {Scan,Inspect,Install,Load,Remove};
enum class Phase:uint8_t {Idle,Pending,Working,Done};
static constexpr unsigned ICON_SIDE=48,ICON_ALPHA=ICON_SIDE*ICON_SIDE,ICON_BYTES=8+ICON_ALPHA;
struct IconMask {bool valid;uint32_t fingerprint;uint8_t alpha[ICON_ALPHA];};
struct Catalog {Meta entries[MAX_APPS];IconMask icons[MAX_APPS];unsigned count,invalid;bool incomplete;};
struct Work {
  Job job;char path[storage::PATH],id[IDLEN+1];uint32_t expected;bool ok,changed;char message[160];
  Program program;Catalog catalog;size_t length,codeOffset;char bytes[PACKAGE_MAX+1];
};
static Work*work=nullptr;
static std::atomic<Phase> phase{Phase::Idle};
static uint8_t*dmaBase=nullptr,*dma=nullptr;
static bool busy(){return phase.load()!=Phase::Idle;}
static bool answer(bool ok,const char*s){work->ok=ok;storage::copy(work->message,sizeof(work->message),s);return ok;}
static bool extension(const char*s){const char*e=s?strrchr(s,'.'):nullptr;return e&&!strcasecmp(e,".csp");}
static bool appPath(char*out,size_t cap,const char*id){
  if(!idOK(id))return false;
  int n=snprintf(out,cap,"%s/%s.csp",INSTALLED,id);return n>0&&(size_t)n<cap;
}
static bool readPackage(const char*relative){
  work->length=0;char physical[storage::PATH+16];struct stat st{};
  if(!extension(relative)||!storage::fullPath(physical,sizeof(physical),relative)||
      stat(physical,&st)!=0||!S_ISREG(st.st_mode)||st.st_size<=0||st.st_size>PACKAGE_MAX)
    return answer(false,"Package missing or not a regular CSP file of 1-16384 bytes.");
  int fd=open(physical,O_RDONLY);if(fd<0)return answer(false,"Cannot read package.");
  size_t length=0,expected=(size_t)st.st_size;bool ok=true;
  while(length<expected){
    size_t want=expected-length; if(want>BLOCK)want=BLOCK;
    ssize_t n=read(fd,dma,want);if(n<=0){ok=false;break;}
    memcpy(work->bytes+length,dma,(size_t)n);length+=(size_t)n;
  }
  if(ok&&read(fd,dma,1)!=0)ok=false;
  if(close(fd)!=0)ok=false;
  if(!ok||length!=expected)return answer(false,"Package read failed or file changed.");
  work->bytes[length]=0;work->length=length;
  const char*error=nullptr;
  if(!parsePackage(work->bytes,length,work->program,work->codeOffset,error))return answer(false,error?error:"Invalid package.");
  return true;
}
static bool checkSyntax(){
  if(work->program.meta.runtime!=Runtime::Lua)return true;
  if(!crowLua::syntax(work->bytes+work->codeOffset,work->length-work->codeOffset,work->message,sizeof(work->message)))return answer(false,work->message);
  return true;
}
static bool directory(const char*relative,bool create){
  char full[storage::PATH+16];struct stat st{};
  if(!storage::fullPath(full,sizeof(full),relative))return false;
  if(stat(full,&st)==0)return S_ISDIR(st.st_mode);
  if(errno!=ENOENT||!create)return false;
  if(mkdir(full,0777)!=0&&errno!=EEXIST)return false;
  return stat(full,&st)==0&&S_ISDIR(st.st_mode);
}
// Optional, fixed-size mono artwork in the installed app's own data folder.
 // No image parsing, path supplied by script, or access outside AppData.
static void loadIcon(const char*id,IconMask&out){
  out.valid=false;
  if(!idOK(id))return;
  char rel[storage::PATH],full[storage::PATH+16];struct stat st{};
  int n=snprintf(rel,sizeof(rel),"/CroS/AppData/%s/icon.csi",id);
  if(n<=0||(size_t)n>=sizeof(rel)||!storage::fullPath(full,sizeof(full),rel)||
     stat(full,&st)||!S_ISREG(st.st_mode)||st.st_size!=ICON_BYTES)return;
  int fd=open(full,O_RDONLY);if(fd<0)return;
  size_t off=0;bool ok=true;
  while(off<ICON_BYTES){
    size_t want=ICON_BYTES-off;if(want>BLOCK)want=BLOCK;
    ssize_t got=read(fd,dma,want);
    if(got<=0||(size_t)got>want){ok=false;break;}
    // Validate the eight magic bytes even if the first read was short.
    for(size_t i=0;i<(size_t)got;++i){
      size_t at=off+i;
      if(at<8){if(dma[i]!=(uint8_t)"CROSIC1\n"[at]){ok=false;break;}}
      else out.alpha[at-8]=dma[i];
    }
    if(!ok)break;off+=(size_t)got;
  }
  if(ok&&read(fd,dma,1)!=0)ok=false;
  if(close(fd)!=0)ok=false;
  if(!ok||off!=ICON_BYTES)return;
  bool visible=false;for(auto a:out.alpha)if(a){visible=true;break;}
  if(!visible)return;
  out.fingerprint=fingerprint(reinterpret_cast<const char*>(out.alpha),ICON_ALPHA);
  out.valid=true;
}
static bool scan(){
  auto&cat=work->catalog;memset(&cat,0,sizeof(cat));char full[storage::PATH+16];
  if(!storage::fullPath(full,sizeof(full),INSTALLED))return answer(false,"Invalid installed app directory.");
  DIR*d=opendir(full);
  if(!d){if(errno==ENOENT)return answer(true,"No installed Ext Disk apps.");return answer(false,"Cannot open installed app directory.");}
  unsigned seen=0;
  while(true){
    errno=0;dirent*e=readdir(d);if(!e){if(errno)cat.incomplete=true;break;}
    if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
    if(++seen>SCAN_LIMIT){cat.incomplete=true;break;}
    if(seen%8==0)delay(1);
    if(!extension(e->d_name))continue;
    char rel[storage::PATH],expected[storage::PATH];
    if(!storage::childPath(rel,sizeof(rel),INSTALLED,e->d_name)||!readPackage(rel)||
        !appPath(expected,sizeof(expected),work->program.meta.id)||strcasecmp(expected,rel)){
      ++cat.invalid;continue;
    }
    bool duplicate=false;for(unsigned i=0;i<cat.count;++i)if(!strcmp(cat.entries[i].id,work->program.meta.id))duplicate=true;
    if(duplicate){++cat.invalid;continue;}
    if(cat.count==MAX_APPS){cat.incomplete=true;break;}
    cat.entries[cat.count++]=work->program.meta;
  }
  closedir(d);
  for(unsigned i=1;i<cat.count;++i){
    Meta m=cat.entries[i];unsigned j=i;while(j&&strcasecmp(cat.entries[j-1].name,m.name)>0){cat.entries[j]=cat.entries[j-1];--j;}cat.entries[j]=m;
  }
  for(unsigned i=0;i<cat.count;++i)loadIcon(cat.entries[i].id,cat.icons[i]);
  return answer(true,cat.incomplete?"Catalogue limit reached. Showing first 16 valid apps.":cat.invalid?"Installed apps loaded; invalid packages ignored.":"Installed apps loaded.");
}
static bool install(){
  // Refuse overflow, including directories whose scan was incomplete.
  if(!scan()||work->catalog.incomplete||work->catalog.count>=MAX_APPS)return answer(false,"Installed app limit reached or directory unreadable (16 apps).");
  if(!readPackage(work->path))return false;
  Meta m=work->program.meta;
  if(m.fingerprint!=work->expected||strcmp(m.id,work->id))return answer(false,"Package changed after inspection. Reopen it.");
  if(!checkSyntax())return false;
  if(!directory(ROOT,true)||!directory(INSTALLED,true))return answer(false,"Cannot create CroS/Installed directory.");
  char rel[storage::PATH],dest[storage::PATH+16],temp[storage::PATH+16],tempRel[storage::PATH];
  if(!appPath(rel,sizeof(rel),m.id)||!storage::fullPath(dest,sizeof(dest),rel))return answer(false,"Invalid package identifier.");
  if(!storage::unusedPath(dest))return answer(false,"This app ID already exists. Uninstall it before replacing.");
  int fd=-1;
  for(unsigned i=0;i<32;++i){
    snprintf(tempRel,sizeof(tempRel),"%s/.csp%02u.tmp",INSTALLED,i);
    if(!storage::fullPath(temp,sizeof(temp),tempRel))break;
    fd=open(temp,O_WRONLY|O_CREAT|O_EXCL,0666);if(fd>=0||errno!=EEXIST)break;
  }
  if(fd<0)return answer(false,"Cannot create temporary install file.");
  size_t off=0;bool ok=true;
  while(off<work->length){
    size_t chunk=work->length-off;if(chunk>BLOCK)chunk=BLOCK;
    memcpy(dma,work->bytes+off,chunk);
    size_t done=0;while(done<chunk){ssize_t n=write(fd,dma+done,chunk-done);if(n<=0){ok=false;break;}done+=(size_t)n;}
    if(!ok)break;off+=chunk;
  }
  if(fsync(fd)!=0)ok=false;if(close(fd)!=0)ok=false;
  if(!ok||off!=work->length||!storage::unusedPath(dest)||rename(temp,dest)!=0){
    unlink(temp);return answer(false,"Installation failed; source package unchanged.");
  }
  work->changed=true;
  if(!scan())return answer(true,"App installed. Refresh Applications to see it.");
  return answer(true,"App installed on Ext Disk.");
}
static bool loadOrRemove(){
  char rel[storage::PATH],physical[storage::PATH+16];
  if(!appPath(rel,sizeof(rel),work->id)||!readPackage(rel))return false;
  if(strcmp(work->program.meta.id,work->id)||work->program.meta.fingerprint!=work->expected)
    return answer(false,"Installed package changed. Refresh Applications.");
  if(work->job==Job::Load){
    if(work->program.meta.runtime==Runtime::Lua&&!crowLua::start(work->program.meta,work->bytes+work->codeOffset,work->length-work->codeOffset,work->message,sizeof(work->message),true))return answer(false,work->message);
    return answer(true,"App loaded.");
  }
  if(!storage::fullPath(physical,sizeof(physical),rel)||unlink(physical)!=0)return answer(false,"Cannot uninstall this package.");
  work->changed=true;
  if(!scan())return answer(true,"App removed. Refresh Applications.");
  return answer(true,"App uninstalled. Source packages and other files retained.");
}
static bool submit(Job job,const char*path=nullptr,const char*id=nullptr,uint32_t expected=0){
  if(busy()||!storage::ui.mounted||storage::blocked()||(path&&!storage::safeRelative(path))||
      (id&&!idOK(id)))return false;
  void*p=heap_caps_malloc(sizeof(Work),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!p)return false;
  dmaBase=(uint8_t*)heap_caps_malloc(BLOCK+63,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
  if(!dmaBase){heap_caps_free(p);return false;}
  dma=(uint8_t*)(((uintptr_t)dmaBase+63)&~uintptr_t(63));
  work=new(p)Work{};work->job=job;work->expected=expected;
  if(path)storage::copy(work->path,sizeof(work->path),path);if(id)storage::copy(work->id,sizeof(work->id),id);
  storage::appLease.store(true);phase.store(Phase::Pending);return true;
}
static void service(){
  crowLua::service(); // Lua callbacks and cleanup, no extra task or SD IO
  if(phase.load()!=Phase::Pending)return;
  phase.store(Phase::Working);
  if(!storage::worker.mounted)answer(false,"Ext Disk is not mounted.");
  else switch(work->job){
    case Job::Scan:scan();break;
    case Job::Inspect:if(readPackage(work->path)&&checkSyntax())answer(true,"Package validated.");break;
    case Job::Install:install();break;
    case Job::Load:case Job::Remove:loadOrRemove();break;
  }
  phase.store(Phase::Done);
}
static void release(){
  if(phase.load()!=Phase::Done)return;
  if(dmaBase)heap_caps_free(dmaBase);dmaBase=dma=nullptr;
  if(work)heap_caps_free(work);work=nullptr;
  storage::appLease.store(false);phase.store(Phase::Idle);
}
}
