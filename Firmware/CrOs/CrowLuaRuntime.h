#pragma once
// A real, text-only Lua 5.4 interpreter. No LVGL calls and no disk/network APIs.
// Only the Arduino loop owns lua_State; GUI submits button events via atomics.
#include "CrowCspFormat.h"
#include "src/crowlua/lua.hpp"
#include <esp_heap_caps.h>
#include <atomic>
#include <new>
#include <stddef.h>
namespace crowLua {
using crowCspFormat::Meta;
static constexpr unsigned ROWS=4,BUTTONS=6,VALUE_LEN=96,LABEL_LEN=32,TEXT_LEN=144,STATUS_LEN=160;
static constexpr size_t ARENA_LIMIT=256*1024;
static constexpr size_t DOCUMENT_LEN=4096,ASSET_MAX=32*1024,ASSET_LINES=1024,ASSET_BLOCK=1024;
static constexpr unsigned ASSET_CALLS=3,STATE_MAX=4096,LIST_STATE_MAX=8192,STATE_SLOTS=8;
static constexpr unsigned GROUPS=16,ENTRIES=7,CHECK_ROWS=4;
enum class CheckEvent:uint8_t {Select,Toggle,Previous,Next,Count};
enum class BrowseEvent:uint8_t {Search,Home,Reload,All,Group,Item,ListPrevious,ListNext,PagePrevious,PageNext,Favourite,Count};
static constexpr uint32_t ASSET_IO_US=250000;
static constexpr uint32_t MAX_INSTRUCTIONS=50000,HOOK_INTERVAL=200,MAX_US=40000;
struct Arena {size_t used,peak;};
struct alignas(max_align_t) Allocation {size_t capacity;};
// Header tracks actual allocated capacity, not Lua's logical size. Shrinking keeps
// the block; larger reallocations charge the transient second block as well.
static void* alloc(void*ud,void*ptr,size_t osize,size_t nsize){
  auto&a=*static_cast<Arena*>(ud);auto*old=ptr?static_cast<Allocation*>(ptr)-1:nullptr;
  if(!nsize){if(old){a.used-=sizeof(Allocation)+old->capacity;heap_caps_free(old);}return nullptr;}
  if(old&&nsize<=old->capacity)return ptr;
  if(nsize>ARENA_LIMIT-sizeof(Allocation)||a.used>ARENA_LIMIT-sizeof(Allocation)-nsize)return nullptr;
  auto*b=(Allocation*)heap_caps_malloc(sizeof(Allocation)+nsize,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!b)return nullptr;b->capacity=nsize;a.used+=sizeof(Allocation)+nsize;if(a.used>a.peak)a.peak=a.used;
  if(old){size_t n=osize<old->capacity?osize:old->capacity;memcpy(b+1,ptr,n);a.used-=sizeof(Allocation)+old->capacity;heap_caps_free(old);}
  return b+1;
}
struct Row {bool input;char label[LABEL_LEN+1],value[VALUE_LEN+1];};
struct Button {char label[LABEL_LEN+1];int ref;};
struct BrowseGroup {char title[LABEL_LEN+1];unsigned count;};
struct BrowseModel {
  bool active,home,favourite,listPrevious,listNext,pagePrevious,pageNext,hasArticle;
  unsigned groupCount,itemCount,selected;int ref;
  BrowseGroup group[GROUPS];char item[ENTRIES][VALUE_LEN+1];
  char heading[VALUE_LEN+1],range[65],article[VALUE_LEN+1],page[VALUE_LEN+1];
};
struct CheckItem {char title[VALUE_LEN+1],detail[VALUE_LEN+1];bool checked,priority;};
struct CheckModel {
  bool active,checkable,previous,next;unsigned count,selected;int ref;
  char range[65];CheckItem item[CHECK_ROWS];
};
struct Model {Meta meta;char text[TEXT_LEN+1],status[STATUS_LEN+1];unsigned rows,buttons;Row row[ROWS];Button button[BUTTONS];
  bool documentMode;char document[DOCUMENT_LEN+1];BrowseModel browse;CheckModel check;
};
struct Session {
  Arena arena;lua_State*L;Model model,before;char input[ROWS][VALUE_LEN+1];unsigned event,browseIndex,checkIndex;BrowseEvent browseEvent;CheckEvent checkEvent;bool checkDispatch;
  bool building,faulted,borrowedAssetLease,ownsAssetLease;uint32_t started,instructions,ioUs;unsigned assetCalls,stateWrites;
};
enum class Phase:uint8_t {Off,Ready,Pending,Running,Done};
static std::atomic<Phase> phase{Phase::Off};
static std::atomic<bool> closeRequested{false};
static Session*session=nullptr; // published by phase; no GUI reads after requesting close
static bool active(){return phase.load()!=Phase::Off;}
static Session* context(lua_State*L){return *static_cast<Session**>(lua_getextraspace(L));}
static void bindContext(lua_State*L,Session*s){*static_cast<Session**>(lua_getextraspace(L))=s;}
static bool valid(const char*p,size_t n,size_t max,bool multiline=false){
  if(!p||n>max||memchr(p,0,n)||!storage::validText(p,n))return false;
  if(!multiline)for(size_t i=0;i<n;++i)if((uint8_t)p[i]<32||(uint8_t)p[i]==127)return false;
  return true;
}
static void copyValue(lua_State*L,int arg,char*out,size_t cap,bool multiline=false,bool empty=true){
  size_t n=0;const char*p=luaL_checklstring(L,arg,&n);
  if((!empty&&!n)||!valid(p,n,cap-1,multiline))luaL_error(L,"Invalid text or length (max %d bytes)",(int)cap-1);
  memcpy(out,p,n);out[n]=0;
}
static unsigned fieldIndex(lua_State*L,Session*s,int arg){lua_Integer n=luaL_checkinteger(L,arg);if(n<1||(uint64_t)n>s->model.rows)luaL_error(L,"Invalid field ID");return (unsigned)n-1;}
static int text(lua_State*L){auto*s=context(L);copyValue(L,1,s->model.text,sizeof(s->model.text),true);return 0;}
static int status(lua_State*L){auto*s=context(L);copyValue(L,1,s->model.status,sizeof(s->model.status),true);return 0;}
static int newRow(lua_State*L,bool input){
  auto*s=context(L);if(!s->building)return luaL_error(L,"Fields may only be created at launch");
  if(s->model.rows>=(s->model.browse.active?1u:(s->model.documentMode||s->model.check.active)?2u:ROWS))return luaL_error(L,"Too many fields for this layout");
  auto&r=s->model.row[s->model.rows];r.input=input;copyValue(L,1,r.label,sizeof(r.label),false,false);
  if(lua_isnoneornil(L,2))r.value[0]=0;else copyValue(L,2,r.value,sizeof(r.value));
  lua_pushinteger(L,++s->model.rows);return 1;
}
static int label(lua_State*L){return newRow(L,false);}
static int input(lua_State*L){return newRow(L,true);}
static int button(lua_State*L){
  auto*s=context(L);if(!s->building)return luaL_error(L,"Buttons may only be created at launch");
  if(s->model.browse.active)return luaL_error(L,"Browser layout has its own controls");
  if(s->model.buttons>=BUTTONS)return luaL_error(L,"Maximum six buttons");
  auto&b=s->model.button[s->model.buttons];copyValue(L,1,b.label,sizeof(b.label),false,false);luaL_checktype(L,2,LUA_TFUNCTION);
  lua_pushvalue(L,2);b.ref=luaL_ref(L,LUA_REGISTRYINDEX);++s->model.buttons;return 0;
}
// Labels, not callbacks or button count, can change when an app changes view.
static int buttonTitle(lua_State*L){
  auto*s=context(L);lua_Integer i=luaL_checkinteger(L,1);
  if(s->model.browse.active||i<1||(uint64_t)i>s->model.buttons)return luaL_error(L,"Invalid button ID");
  copyValue(L,2,s->model.button[(unsigned)i-1].label,sizeof(s->model.button[0].label),false,false);
  return 0;
}
static int get(lua_State*L){auto*s=context(L);unsigned i=fieldIndex(L,s,1);lua_pushstring(L,s->model.row[i].value);return 1;}
static int set(lua_State*L){auto*s=context(L);unsigned i=fieldIndex(L,s,1);copyValue(L,2,s->model.row[i].value,sizeof(s->model.row[i].value));return 0;}
// One optional scrollable document; only the launch code can enable this layout.
static int document(lua_State*L){
  auto*s=context(L);
  if(s->model.check.active)return luaL_error(L,"Checklist layout has its own rows");
  if(!s->model.documentMode&&!s->model.browse.active){
    if(!s->building||s->model.rows>2)return luaL_error(L,"Document layout requires launch and at most two fields");
    s->model.documentMode=true;
  }
  copyValue(L,1,s->model.document,sizeof(s->model.document),true);return 0;
}
// A reusable touch catalogue browser. Lua supplies bounded text and a callback;
  // the LVGL task owns the controls. No package can create arbitrary widgets.
static int browse(lua_State*L){
  auto*s=context(L);
  if(!s->building||s->model.browse.active||s->model.documentMode||s->model.check.active||s->model.buttons||
     s->model.rows!=1||!s->model.row[0].input||fieldIndex(L,s,1)!=0)
    return luaL_error(L,"Browser requires one input, at launch, and no other controls");
  luaL_checktype(L,2,LUA_TFUNCTION);lua_pushvalue(L,2);
  auto&b=s->model.browse;b.ref=luaL_ref(L,LUA_REGISTRYINDEX);b.active=true;b.home=true;return 0;
}
static int browseHome(lua_State*L){
  auto&b=context(L)->model.browse;if(!b.active)return luaL_error(L,"Enable browser at launch");
  luaL_checktype(L,1,LUA_TTABLE);luaL_checktype(L,2,LUA_TTABLE);
  size_t n=lua_rawlen(L,1);if(!n||n>GROUPS||lua_rawlen(L,2)!=n)return luaL_error(L,"Browser supports 1 to 16 categories");
  for(unsigned i=0;i<n;++i){
    lua_rawgeti(L,1,i+1);copyValue(L,-1,b.group[i].title,sizeof(b.group[i].title),false,false);lua_pop(L,1);
    lua_rawgeti(L,2,i+1);lua_Integer count=luaL_checkinteger(L,-1);lua_pop(L,1);
    if(count<0||count>999)return luaL_error(L,"Invalid category count");
    b.group[i].count=(unsigned)count;
  }
  b.groupCount=(unsigned)n;b.home=true;return 0;
}
static int browseList(lua_State*L){
  auto&b=context(L)->model.browse;if(!b.active)return luaL_error(L,"Enable browser at launch");
  copyValue(L,1,b.heading,sizeof(b.heading));luaL_checktype(L,2,LUA_TTABLE);
  size_t n=lua_rawlen(L,2);lua_Integer selected=luaL_checkinteger(L,3);
  if(n>ENTRIES||selected<0||(uint64_t)selected>n)return luaL_error(L,"Invalid browser entries or selection");
  for(unsigned i=0;i<n;++i){lua_rawgeti(L,2,i+1);copyValue(L,-1,b.item[i],sizeof(b.item[i]),false,false);lua_pop(L,1);}
  b.itemCount=(unsigned)n;b.selected=(unsigned)selected;
  copyValue(L,4,b.range,sizeof(b.range));copyValue(L,5,b.article,sizeof(b.article));copyValue(L,6,b.page,sizeof(b.page));
  b.hasArticle=b.article[0]!=0;b.favourite=lua_toboolean(L,7);
  b.listPrevious=lua_toboolean(L,8);b.listNext=lua_toboolean(L,9);b.pagePrevious=lua_toboolean(L,10);b.pageNext=lua_toboolean(L,11);
  b.home=false;return 0;
}
// Reusable touch checklist. Two input fields and up to six action buttons;
// native UI owns the independent toggles, selections and paging.
static int checklist(lua_State*L){
  auto*s=context(L);
  if(!s->building||s->model.check.active||s->model.documentMode||s->model.browse.active||
     s->model.rows!=2||!s->model.row[0].input||!s->model.row[1].input)
    return luaL_error(L,"Checklist requires two inputs at launch");
  luaL_checktype(L,1,LUA_TFUNCTION);lua_pushvalue(L,1);
  auto&c=s->model.check;c.ref=luaL_ref(L,LUA_REGISTRYINDEX);c.active=true;return 0;
}
static int checklistItems(lua_State*L){
  auto&c=context(L)->model.check;if(!c.active)return luaL_error(L,"Enable checklist at launch");
  for(int i=1;i<=3;++i)luaL_checktype(L,i,LUA_TTABLE);
  size_t n=lua_rawlen(L,1);lua_Integer selected=luaL_checkinteger(L,4);
  if(n>CHECK_ROWS||lua_rawlen(L,2)!=n||lua_rawlen(L,3)!=n||selected<0||(uint64_t)selected>n)
    return luaL_error(L,"Checklist supports up to four visible rows");
  bool priorities=!lua_isnoneornil(L,9);if(priorities){luaL_checktype(L,9,LUA_TTABLE);if(lua_rawlen(L,9)!=n)return luaL_error(L,"Checklist priority length mismatch");}
  for(unsigned i=0;i<n;++i){
    lua_rawgeti(L,1,i+1);copyValue(L,-1,c.item[i].title,sizeof(c.item[i].title),false,false);lua_pop(L,1);
    lua_rawgeti(L,2,i+1);copyValue(L,-1,c.item[i].detail,sizeof(c.item[i].detail));lua_pop(L,1);
    lua_rawgeti(L,3,i+1);luaL_checktype(L,-1,LUA_TBOOLEAN);c.item[i].checked=lua_toboolean(L,-1);lua_pop(L,1);
    c.item[i].priority=false;if(priorities){lua_rawgeti(L,9,i+1);luaL_checktype(L,-1,LUA_TBOOLEAN);c.item[i].priority=lua_toboolean(L,-1);lua_pop(L,1);}
  }
  c.count=(unsigned)n;c.selected=(unsigned)selected;c.previous=lua_toboolean(L,5);c.next=lua_toboolean(L,6);
  copyValue(L,7,c.range,sizeof(c.range));c.checkable=lua_toboolean(L,8);return 0;
}
// Bounded, literal case-insensitive ASCII search, not a Lua pattern engine.
static int contains(lua_State*L){
  size_t n=0,m=0;const char*p=luaL_checklstring(L,1,&n),*q=luaL_checklstring(L,2,&m);
  if(n>1024||m>96||memchr(p,0,n)||memchr(q,0,m))return luaL_error(L,"Search text too long or invalid");
  bool found=!m;
  if(m&&m<=n)for(size_t i=0;i<=n-m;++i){if(!strncasecmp(p+i,q,m)){found=true;break;}}
  lua_pushboolean(L,found);return 1;
}
// Return the first matching literal in a small ordered pattern array.
static int firstMatch(lua_State*L){
  auto*s=context(L);size_t n=0;const char*p=luaL_checklstring(L,1,&n);
  luaL_checktype(L,2,LUA_TTABLE);size_t count=lua_rawlen(L,2);
  if(n>1024||memchr(p,0,n)||count>32)return luaL_error(L,"Invalid bounded match list");
  for(unsigned j=1;j<=count;++j){
    if(closeRequested.load()||uint32_t(micros()-s->started)>=MAX_US)return luaL_error(L,"Match limit reached");
    lua_rawgeti(L,2,j);size_t m=0;const char*q=luaL_checklstring(L,-1,&m);
    if(!m||m>96||memchr(q,0,m))return luaL_error(L,"Invalid match literal");
    bool found=false;if(m<=n)for(size_t i=0;i<=n-m;++i)if(!strncasecmp(p+i,q,m)){found=true;break;}
    lua_pop(L,1);if(found){lua_pushinteger(L,j);return 1;}
  }
  lua_pushinteger(L,0);return 1;
}
static bool assetPath(const Meta&m,const char*name,size_t n,char*out,size_t cap){
  if(!m.readAssets||!crowCspFormat::idOK(m.id)||!n||n>180||name[0]=='/'||memchr(name,0,n)||name[n-1]=='/')return false;
  // Restrict to portable text filenames, deny traversal/absolute paths, and
  // never expose the SD root or another package ID.
  for(size_t i=0;i<n;++i){unsigned char c=name[i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='/'))return false;
    if((i==0||name[i-1]=='/')&&c=='.')return false;
    if(c=='/'&&i&&name[i-1]=='/')return false;
  }
  const char*ext=strrchr(name,'.');
  if(!ext||(strcasecmp(ext,".txt")&&strcasecmp(ext,".md")&&strcasecmp(ext,".tsv")))return false;
  char rel[storage::PATH];int len=snprintf(rel,sizeof(rel),"/CroS/AppData/%s/%s",m.id,name);
  return len>0&&(size_t)len<sizeof(rel)&&storage::fullPath(out,cap,rel);
}
static int assetError(lua_State*L,const char*s){lua_pushnil(L);lua_pushstring(L,s);return 2;}
static void releaseAssetLease(Session*s){if(s&&s->ownsAssetLease){s->ownsAssetLease=false;storage::appLease.store(false);}}
static bool assetExpired(const Session*s,uint32_t began){
  return closeRequested.load()||uint32_t(micros()-began)>=ASSET_IO_US-s->ioUs;
}
// Assets are read-only, scoped, bounded and read on the Arduino worker.
// No Lua call that can longjmp occurs while an FD or DMA buffer is owned.
static int readAsset(lua_State*L,bool lines){
  auto*s=context(L);size_t n=0;const char*name=luaL_checklstring(L,1,&n);
  char full[storage::PATH+16];
  if(!assetPath(s->model.meta,name,n,full,sizeof(full)))return assetError(L,"Invalid package asset path");
  if(!(s->borrowedAssetLease||s->ownsAssetLease)||!storage::appLease.load()||!storage::worker.mounted)return assetError(L,"Ext Disk not available");
  if(s->assetCalls>=ASSET_CALLS||s->ioUs>=ASSET_IO_US)return assetError(L,"Asset read budget reached");
  ++s->assetCalls;uint32_t began=micros();struct stat st{};
  if(stat(full,&st)!=0||!S_ISREG(st.st_mode)||st.st_size<0||st.st_size>(off_t)ASSET_MAX){
    uint32_t elapsed=micros()-began;s->ioUs+=elapsed;s->started+=elapsed;return assetError(L,"Asset missing or exceeds 32 KiB");
  }
  size_t total=(size_t)st.st_size;
  // Lua owns the staging memory; even a Lua allocation error cannot leak it.
  char*buf=(char*)lua_newuserdatauv(L,total+1,0);
  uint8_t*base=(uint8_t*)heap_caps_malloc(ASSET_BLOCK+63,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
  if(!base){uint32_t elapsed=micros()-began;s->ioUs+=elapsed;s->started+=elapsed;return assetError(L,"Not enough DMA memory for asset");}
  uint8_t*dma=(uint8_t*)(((uintptr_t)base+63)&~uintptr_t(63));
  int fd=open(full,O_RDONLY);bool ok=fd>=0;size_t at=0;
  while(ok&&at<total){
    if(assetExpired(s,began)){ok=false;break;}
    size_t want=total-at;if(want>ASSET_BLOCK)want=ASSET_BLOCK;
    ssize_t got=read(fd,dma,want);if(got<=0||(size_t)got>want){ok=false;break;}
    memcpy(buf+at,dma,(size_t)got);at+=(size_t)got;
  }
  if(ok&&read(fd,dma,1)!=0)ok=false; // reject files that grew during the read
  if(fd>=0&&close(fd)!=0)ok=false;
  heap_caps_free(base);
  uint32_t elapsed=micros()-began;s->ioUs+=elapsed;s->started+=elapsed;
  if(!ok||at!=total||closeRequested.load())return assetError(L,"Asset read failed or cancelled");
  buf[total]=0;if(!valid(buf,total,ASSET_MAX,true))return assetError(L,"Asset must be valid UTF-8 text");
  if(!lines){lua_pushlstring(L,buf,total);return 1;}
  // The index is returned as bounded lines so packages need not use slow
  // per-character loops or unrestricted Lua string patterns.
  lua_newtable(L);size_t off=0;unsigned count=0;
  while(off<total){
    if(++count>ASSET_LINES)return assetError(L,"Asset has too many lines");
    const char*start=buf+off;const char*end=(const char*)memchr(start,'\n',total-off);
    size_t len=end?(size_t)(end-start):total-off;off+=len+(end?1:0);
    if(len&&start[len-1]=='\r')--len;
    lua_pushlstring(L,start,len);lua_rawseti(L,-2,count);
    if((count&31)==0&&(closeRequested.load()||uint32_t(micros()-s->started)>=MAX_US))return luaL_error(L,"Asset processing limit reached");
  }
  return 1;
}
static int asset(lua_State*L){return readAsset(L,false);}
static int assetLines(lua_State*L){return readAsset(L,true);}
// Optional, separately declared capability: one small private state file.
// A complete staged file is synced before replacing the previous state.
static int stateSave(lua_State*L){
  auto*s=context(L);size_t n=0;const char*data=luaL_checklstring(L,1,&n);
  // Optional integer slot 1..8 -> list-N.txt. Omitted -> legacy state.txt.
  lua_Integer slot=0;
  if(!lua_isnoneornil(L,2)){
    int ok=0;slot=lua_tointegerx(L,2,&ok);
    if(!ok||slot<1||slot>STATE_SLOTS)return assetError(L,"State slot must be an integer from 1 to 8");
  }
  const size_t limit=slot?LIST_STATE_MAX:STATE_MAX;
  if(!s->model.meta.localState||s->building||s->stateWrites||n>limit||!valid(data,n,limit,true))
    return assetError(L,"State write unavailable or exceeds size limit");
  if(!s->ownsAssetLease||!storage::appLease.load()||!storage::worker.mounted)
    return assetError(L,"Ext Disk not available");
  if(s->ioUs>=ASSET_IO_US)return assetError(L,"Storage budget reached");
  ++s->stateWrites;uint32_t began=micros();
  char final[storage::PATH+16],tmp[storage::PATH+16],bak[storage::PATH+16],rel[storage::PATH];
  const char*id=s->model.meta.id;const char*error=nullptr;
  int r=snprintf(rel,sizeof(rel),"/CroS/AppData/%s",id);
  if(r<0||(size_t)r>=sizeof(rel)||!storage::fullPath(final,sizeof(final),rel))return assetError(L,"Invalid state path");
  struct stat st{};
  if(stat(final,&st)||!S_ISDIR(st.st_mode))return assetError(L,"Package data folder missing");
  char filename[24],stem[24];
  if(slot){snprintf(stem,sizeof(stem),"list-%u",(unsigned)slot);snprintf(filename,sizeof(filename),"list-%u.txt",(unsigned)slot);}
  else{strcpy(stem,"state");strcpy(filename,"state.txt");}
  if(!assetPath(s->model.meta,filename,strlen(filename),final,sizeof(final)))return assetError(L,"Invalid state path");
  r=snprintf(rel,sizeof(rel),"/CroS/AppData/%s/.%s-new.tmp",id,stem);
  if(r<0||(size_t)r>=sizeof(rel)||!storage::fullPath(tmp,sizeof(tmp),rel))return assetError(L,"Invalid state path");
  r=snprintf(rel,sizeof(rel),"/CroS/AppData/%s/.%s-old.bak",id,stem);
  if(r<0||(size_t)r>=sizeof(rel)||!storage::fullPath(bak,sizeof(bak),rel))return assetError(L,"Invalid state path");
  bool old=stat(final,&st)==0;
  if((old&&!S_ISREG(st.st_mode))||(!old&&errno!=ENOENT))return assetError(L,"Invalid state file");
  bool backup=stat(bak,&st)==0;
  if(backup&&!S_ISREG(st.st_mode))return assetError(L,"Invalid state backup");
  if(backup||!storage::unusedPath(tmp))return assetError(L,"State recovery files exist; inspect Ext Disk");
  uint8_t*base=(uint8_t*)heap_caps_malloc(ASSET_BLOCK+63,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
  if(!base)return assetError(L,"Not enough DMA memory for state");
  uint8_t*dma=(uint8_t*)(((uintptr_t)base+63)&~uintptr_t(63));
  int fd=open(tmp,O_WRONLY|O_CREAT|O_EXCL,0664);bool owned=fd>=0,ok=owned;size_t at=0;
  while(ok&&at<n){
    if(assetExpired(s,began)){ok=false;break;}
    size_t want=n-at;if(want>ASSET_BLOCK)want=ASSET_BLOCK;memcpy(dma,data+at,want);
    size_t sent=0;while(sent<want){ssize_t got=write(fd,dma+sent,want-sent);if(got<=0){ok=false;break;}sent+=(size_t)got;}
    at+=sent;
  }
  if(fd>=0){if(fsync(fd))ok=false;if(close(fd))ok=false;}
  heap_caps_free(base);
  if(!ok||at!=n||assetExpired(s,began))error="Could not stage state file";
  if(!error&&old&&(!storage::unusedPath(bak)||rename(final,bak)!=0))error="Could not back up state";
  if(!error){
    if(!storage::unusedPath(final)||rename(tmp,final)!=0){
      if(old&&storage::unusedPath(final))rename(bak,final);
      error="Could not replace state; old state or backup retained";
    }else{owned=false;if(old&&unlink(bak))Serial.printf("[Lua] State saved; backup retained.\n");}
  }
  if(owned)unlink(tmp);
  uint32_t elapsed=micros()-began;s->ioUs+=elapsed;s->started+=elapsed;
  if(error)return assetError(L,error);lua_pushboolean(L,true);return 1;
}
static void drop(lua_State*L,const char*const*names){for(;*names;++names){lua_pushnil(L);lua_setglobal(L,*names);}}
static void dropFields(lua_State*L,const char*const*names){for(;*names;++names){lua_pushnil(L);lua_setfield(L,-2,*names);}}
// Guard library loops that execute in native C, outside the VM hook.
static int forward(lua_State*L){int n=lua_gettop(L);lua_pushvalue(L,lua_upvalueindex(1));lua_insert(L,1);lua_call(L,n,LUA_MULTRET);return lua_gettop(L);}
static int repeatBounded(lua_State*L){if(luaL_checkinteger(L,2)>4096)return luaL_error(L,"String repetition limit (4096)");return forward(L);}
static int arrayBounded(lua_State*L){luaL_checktype(L,1,LUA_TTABLE);if(lua_rawlen(L,1)>2048)return luaL_error(L,"Table length limit (2048)");return forward(L);}
static int concatBounded(lua_State*L){luaL_checktype(L,1,LUA_TTABLE);size_t n=lua_rawlen(L,1);lua_Integer a=luaL_optinteger(L,3,1),b=luaL_optinteger(L,4,(lua_Integer)n);
  if(n>2048||a<0||a>2048||b<0||b>2048)return luaL_error(L,"Table range limit (2048)");return forward(L);}
static void boundField(lua_State*L,const char*name,lua_CFunction fn){lua_getfield(L,-1,name);lua_pushcclosure(L,fn,1);lua_setfield(L,-2,name);}
static int sandbox(lua_State*L){
  // Explicit subset only. No io/os/package/debug/coroutine, loading, metatable
  // manipulation or script-side protected calls that could swallow timeout errors.
  luaL_requiref(L,LUA_GNAME,luaopen_base,1);lua_pop(L,1);
  static const char*const baseDrop[]={"dofile","loadfile","load","collectgarbage","getmetatable","setmetatable","pcall","xpcall","print","warn","rawget","rawset",nullptr};drop(L,baseDrop);
  luaL_requiref(L,LUA_MATHLIBNAME,luaopen_math,1);lua_pop(L,1);
  luaL_requiref(L,LUA_STRLIBNAME,luaopen_string,1);
  static const char*const stringDrop[]={"dump","find","match","gmatch","gsub","pack","unpack","packsize",nullptr};dropFields(L,stringDrop);boundField(L,"rep",repeatBounded);lua_pop(L,1);
  luaL_requiref(L,LUA_TABLIBNAME,luaopen_table,1);
  static const char*const tableDrop[]={"sort","move",nullptr};dropFields(L,tableDrop);
  boundField(L,"insert",arrayBounded);boundField(L,"remove",arrayBounded);boundField(L,"concat",concatBounded);lua_pop(L,1);
  static const luaL_Reg api[]={{"text",text},{"status",status},{"label",label},{"input",input},{"button",button},{"button_title",buttonTitle},{"get",get},{"set",set},{"document",document},{"contains",contains},{"first_match",firstMatch},{"browser",browse},{"browser_home",browseHome},{"browser_list",browseList},{"checklist",checklist},{"checklist_items",checklistItems},{nullptr,nullptr}};
  luaL_newlib(L,api);
  if(context(L)->model.meta.readAssets){
    lua_pushcfunction(L,asset);lua_setfield(L,-2,"asset");
    lua_pushcfunction(L,assetLines);lua_setfield(L,-2,"asset_lines");
  }
  if(context(L)->model.meta.localState){lua_pushcfunction(L,stateSave);lua_setfield(L,-2,"state_save");}
  lua_setglobal(L,"cros");return 0;
}
static void hook(lua_State*L,lua_Debug*){
  auto*s=context(L);s->instructions+=HOOK_INTERVAL;
  if(closeRequested.load()||s->instructions>=MAX_INSTRUCTIONS||uint32_t(micros()-s->started)>=MAX_US)luaL_error(L,"Lua execution limit reached");
}
static int run(Session*s,int nargs=0){
  s->instructions=0;s->assetCalls=0;s->stateWrites=0;s->ioUs=0;s->started=micros();lua_sethook(s->L,hook,LUA_MASKCOUNT,HOOK_INTERVAL);
  int r=lua_pcall(s->L,nargs,0,0);lua_sethook(s->L,nullptr,0,0);return r;
}
static void errorText(lua_State*L,char*out,size_t cap,const char*fallback){
  const char*p=L&&lua_type(L,-1)==LUA_TSTRING?lua_tostring(L,-1):fallback;
  if(!p)p=fallback;size_t n=0;while(p[n]&&n+1<cap){unsigned char c=p[n];out[n]=(c>=32&&c<127)?char(c):' ';++n;}out[n]=0;
}
static bool syntax(const char*code,size_t len,char*out,size_t cap){
  Arena a{};lua_State*L=lua_newstate(alloc,&a);if(!L){storage::copy(out,cap,"Not enough PSRAM for Lua syntax check.");return false;}
  int r=luaL_loadbufferx(L,code,len,"@package.lua","t");if(r!=LUA_OK)errorText(L,out,cap,"Lua syntax check failed");
  lua_close(L);return r==LUA_OK;
}
static void destroy(){ // worker only; GUI no longer holds session data
  if(session){releaseAssetLease(session);if(session->L)lua_close(session->L);heap_caps_free(session);session=nullptr;}
  closeRequested=false;phase=Phase::Off;
}
static bool start(const Meta&meta,const char*code,size_t len,char*out,size_t cap,bool launchLease=false){
  if(active()){storage::copy(out,cap,"Close the running Lua app first.");return false;}
  void*p=heap_caps_malloc(sizeof(Session),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!p){storage::copy(out,cap,"Not enough PSRAM for Lua.");return false;}
  session=new(p)Session{};auto*s=session;closeRequested=false;s->model.meta=meta;s->building=true;s->borrowedAssetLease=launchLease&&meta.readAssets;
  s->L=lua_newstate(alloc,&s->arena);if(!s->L){storage::copy(out,cap,"Not enough PSRAM for Lua state.");destroy();return false;}
  bindContext(s->L,s);lua_pushcfunction(s->L,sandbox);
  int r=run(s);if(r==LUA_OK)r=luaL_loadbufferx(s->L,code,len,"@package.lua","t");if(r==LUA_OK)r=run(s);
  if(r!=LUA_OK){errorText(s->L,out,cap,"Lua launch failed");destroy();return false;}
  s->building=false;s->borrowedAssetLease=false;
  if(!s->model.rows&&!s->model.buttons&&!s->model.text[0]&&!s->model.documentMode&&!s->model.browse.active){storage::copy(out,cap,"Lua app did not create any UI.");destroy();return false;}
  Serial.printf("[Lua] %s ready; peak VM memory %lu bytes\n",s->model.meta.id,(unsigned long)s->arena.peak);
  phase=Phase::Ready;return true;
}
static bool prepareEvent(const char values[ROWS][VALUE_LEN+1]){ // GUI only
  if(phase.load()!=Phase::Ready||closeRequested.load()||!session||session->faulted)return false;
  for(unsigned i=0;i<session->model.rows;++i)if(session->model.row[i].input&&(!valid(values[i],strlen(values[i]),VALUE_LEN)))return false;
  if(session->model.meta.readAssets){
    if(!storage::ui.mounted||storage::blocked())return false;
    storage::appLease.store(true);session->ownsAssetLease=true;
  }
  memcpy(session->input,values,sizeof(session->input));return true;
}
static bool submit(unsigned index,const char values[ROWS][VALUE_LEN+1]){
  if(phase.load()!=Phase::Ready||!session||session->model.browse.active||index>=session->model.buttons||!prepareEvent(values))return false;
  session->checkDispatch=false;session->event=index;phase=Phase::Pending;return true;
}
static bool submitBrowser(BrowseEvent event,unsigned index,const char values[ROWS][VALUE_LEN+1]){
  if(phase.load()!=Phase::Ready||!session||!session->model.browse.active||(unsigned)event>=(unsigned)BrowseEvent::Count)return false;
  const auto&b=session->model.browse;
  if(event==BrowseEvent::Group&&(!b.home||index>=b.groupCount))return false;
  if(event==BrowseEvent::Item&&(b.home||index>=b.itemCount))return false;
  if(event==BrowseEvent::ListPrevious&&(b.home||!b.listPrevious))return false;
  if(event==BrowseEvent::ListNext&&(b.home||!b.listNext))return false;
  if(event==BrowseEvent::PagePrevious&&(b.home||!b.pagePrevious))return false;
  if(event==BrowseEvent::PageNext&&(b.home||!b.pageNext))return false;
  if(event==BrowseEvent::Favourite&&(b.home||!b.hasArticle))return false;
  if(!prepareEvent(values))return false;
  session->browseEvent=event;session->browseIndex=index;phase=Phase::Pending;return true;
}
static bool submitChecklist(CheckEvent event,unsigned index,const char values[ROWS][VALUE_LEN+1]){
  if(phase.load()!=Phase::Ready||!session||!session->model.check.active||(unsigned)event>=(unsigned)CheckEvent::Count)return false;
  const auto&c=session->model.check;
  if((event==CheckEvent::Select||event==CheckEvent::Toggle)&&index>=c.count)return false;
  if(event==CheckEvent::Toggle&&!c.checkable)return false;
  if(event==CheckEvent::Previous&&!c.previous)return false;
  if(event==CheckEvent::Next&&!c.next)return false;
  if(!prepareEvent(values))return false;
  session->checkDispatch=true;session->checkEvent=event;session->checkIndex=index;phase=Phase::Pending;return true;
}
static void requestClose(){if(active())closeRequested=true;}
static void service(){ // Arduino loop
  if(phase.load()==Phase::Off)return;
  if(closeRequested.load()){destroy();return;}
  if(phase.load()!=Phase::Pending||!session)return;
  phase=Phase::Running;auto*s=session;s->before=s->model;
  for(unsigned i=0;i<s->model.rows;++i)if(s->model.row[i].input)storage::copy(s->model.row[i].value,sizeof(s->model.row[i].value),s->input[i]);
  s->model.status[0]=0;
  int nargs=0;
  if(s->model.browse.active){
    lua_rawgeti(s->L,LUA_REGISTRYINDEX,s->model.browse.ref);
    lua_pushinteger(s->L,(unsigned)s->browseEvent+1);lua_pushinteger(s->L,s->browseIndex+1);nargs=2;
  }else if(s->model.check.active&&s->checkDispatch){
    lua_rawgeti(s->L,LUA_REGISTRYINDEX,s->model.check.ref);
    lua_pushinteger(s->L,(unsigned)s->checkEvent+1);lua_pushinteger(s->L,s->checkIndex+1);nargs=2;
  }else lua_rawgeti(s->L,LUA_REGISTRYINDEX,s->model.button[s->event].ref);
  int r=run(s,nargs);
  releaseAssetLease(s);
  if(closeRequested.load()){destroy();return;}
  if(r!=LUA_OK){s->model=s->before;s->faulted=true;errorText(s->L,s->model.status,sizeof(s->model.status),"Lua callback failed");
    Serial.printf("[Lua] App stopped: %s\n",s->model.status);lua_close(s->L);s->L=nullptr;}
  phase=Phase::Done;
}
static const Model* model(){auto p=phase.load();return (p==Phase::Ready||p==Phase::Done)&&session&&!closeRequested.load()?&session->model:nullptr;}
static bool faulted(){return session&&(phase.load()==Phase::Ready||phase.load()==Phase::Done)&&session->faulted;}
static void acknowledge(){if(phase.load()==Phase::Done)phase=Phase::Ready;}
}
