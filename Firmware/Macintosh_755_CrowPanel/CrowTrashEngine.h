#pragma once
// Included in storage. Reserved DOS 8.3 root avoids a second FAT short-name alias.
// Each item contains a synced original-path record and a same-volume renamed DATA.
static constexpr char TRASH_ROOT[]="/CROSTRSH";
struct TrashItem {char id[9],original[PATH];bool folder;};
struct TrashPage {TrashItem rows[PAGE];unsigned count,offset;bool more,internal,extFull,intFull;};
static TrashPage trashWork{},trashUi{};
static bool (*intMounted)()=nullptr;
static bool (*backupJob)(const Command&)=nullptr;
static bool trashAction(Action a){return a==Action::TrashList||a==Action::TrashMove||a==Action::TrashRestore||a==Action::TrashEmpty;}
static bool trashRoot(char*out,size_t cap,bool internal){
  const char*base=internal?intRoot:MOUNT;if(!base)return false;
  int n=snprintf(out,cap,"%s%s",base,TRASH_ROOT);return n>0&&size_t(n)<cap;
}
static bool trashMarker(const char*root,bool create=false){
  char path[PATH+128];int n=snprintf(path,sizeof(path),"%s/CROS.ID",root);
  if(n<=0||(size_t)n>=sizeof(path))return false;
  static constexpr char magic[]="CroS Trash 1";
  if(create){int fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0600);return fd>=0&&writeAll(fd,magic,sizeof(magic)-1);}
  FILE*f=fopen(path,"rb");if(!f)return false;char b[sizeof(magic)]{};size_t got=fread(b,1,sizeof(b),f);bool ok=got==sizeof(magic)-1&&!memcmp(b,magic,got)&&!ferror(f);fclose(f);return ok;
}
static bool trashId(const char*s){if(!s||strlen(s)!=8||s[0]!='T')return false;for(unsigned i=1;i<8;i++)if(s[i]<'0'||s[i]>'9')return false;return true;}
static bool trashPaths(bool internal,const char*id,char*folder,char*meta,char*data){
  char root[PATH+128];if(!trashId(id)||!trashRoot(root,sizeof(root),internal))return false;
  int n=snprintf(folder,PATH+128,"%s/%s",root,id);if(n<0||n>=PATH+118)return false;
  snprintf(meta,PATH+128,"%s/PATH",folder);snprintf(data,PATH+128,"%s/DATA",folder);return true;
}
static bool trashRead(bool internal,const char*id,TrashItem&item){
  char folder[PATH+128],meta[PATH+128],data[PATH+128];struct stat st{};
  if(!trashPaths(internal,id,folder,meta,data)||stat(data,&st)||(!S_ISDIR(st.st_mode)&&!S_ISREG(st.st_mode)))return false;
  FILE*f=fopen(meta,"rb");if(!f)return false;
  size_t n=fread(item.original,1,PATH,f);bool ok=n>1&&n<PATH&&!ferror(f)&&!memchr(item.original,0,n)&&fgetc(f)==EOF;fclose(f);
  if(!ok)return false;item.original[n]=0;if(!transferPath(item.original,internal))return false;
  copy(item.id,sizeof(item.id),id);item.folder=S_ISDIR(st.st_mode);return true;
}
static bool trashHas(bool internal){
  char root[PATH+128];if(!trashRoot(root,sizeof(root),internal)||!trashMarker(root))return false;
  DIR*d=opendir(root);if(!d)return false;bool found=false;dirent*e;
  unsigned scanned=0;while(scanned++<MAX_SCAN&&(e=readdir(d))){if(trashId(e->d_name)){TrashItem item{};if(trashRead(internal,e->d_name,item)){found=true;break;}}}
  closedir(d);return found;
}
static void trashScan(bool internal,unsigned offset){
  trashWork.count=0;trashWork.offset=offset;trashWork.more=false;trashWork.internal=internal;
  char root[PATH+128];if(!trashRoot(root,sizeof(root),internal)||!trashMarker(root))return;
  DIR*d=opendir(root);if(!d)return;unsigned seen=0;dirent*e;
  unsigned scanned=0;while(scanned++<MAX_SCAN&&(e=readdir(d))){TrashItem item{};if(!trashId(e->d_name)||!trashRead(internal,e->d_name,item))continue;
    if(seen++<offset)continue;if(trashWork.count==PAGE){trashWork.more=true;break;}
    trashWork.rows[trashWork.count++]=item;
  }closedir(d);
}
static bool trashMove(bool internal,const char*original){
  char root[PATH+128],src[PATH+128],folder[PATH+128],meta[PATH+128],data[PATH+128];struct stat st{};
  if(!transferPath(original,internal)||!transferFull(src,sizeof(src),original,internal)||stat(src,&st)||(!S_ISREG(st.st_mode)&&!S_ISDIR(st.st_mode))||!trashRoot(root,sizeof(root),internal))return false;
  if(stat(root,&st)){if(errno!=ENOENT||mkdir(root,0700))return false;if(!trashMarker(root,true)){rmdir(root);return false;}}else if(!S_ISDIR(st.st_mode)||!trashMarker(root))return false;
  static unsigned nonce=0;char id[9];bool reserved=false;
  for(unsigned i=0;i<1000;++i){snprintf(id,sizeof(id),"T%07u",(unsigned)((millis()+(++nonce))%10000000));if(!trashPaths(internal,id,folder,meta,data))return false;if(mkdir(folder,0700)==0){reserved=true;break;}if(errno!=EEXIST)return false;}
  if(!reserved)return false;
  int fd=open(meta,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0){rmdir(folder);return false;}
  bool ok=writeAll(fd,original,strlen(original));
  if(ok&&rename(src,data)==0)return true;
  unlink(meta);rmdir(folder);return false;
}
static bool trashRestore(bool internal,const char*id){
  TrashItem item{};char root[PATH+128],folder[PATH+128],meta[PATH+128],data[PATH+128],dest[PATH+128];
  if(!trashRoot(root,sizeof(root),internal)||!trashMarker(root))return false;
  if(!trashRead(internal,id,item)||!trashPaths(internal,id,folder,meta,data)||!transferFull(dest,sizeof(dest),item.original,internal)||!unusedPath(dest))return false;
  if(rename(data,dest))return false;unlink(meta);rmdir(folder);return true;
}
// Iterative bounded purge; no recursion or open directory stack. Only DATA in
// a validated trash entry is ever traversed, and only on explicit confirmation.
static bool trashEraseData(const char*base){
  char path[PATH+128];copy(path,sizeof(path),base);size_t root=strlen(path);
  for(unsigned steps=0;steps<100000;++steps){
    struct stat st{};if(stat(path,&st))return false;
    if(S_ISDIR(st.st_mode)){
      DIR*d=opendir(path);if(!d)return false;char name[NAME+1]={};dirent*e;
      while((e=readdir(d))){if(strcmp(e->d_name,".")&&strcmp(e->d_name,"..")){copy(name,sizeof(name),e->d_name);break;}}
      closedir(d);
      if(name[0]){size_t n=strlen(path);if(n+strlen(name)+2>sizeof(path)||strchr(name,'/'))return false;path[n]='/';copy(path+n+1,sizeof(path)-n-1,name);continue;}
      if(rmdir(path))return false;
    }else if(!S_ISREG(st.st_mode)||unlink(path))return false;
    if(strlen(path)==root)return true;*strrchr(path,'/')=0;if(!(steps%32))delay(1);
  }return false;
}
static bool trashEmpty(bool internal){
  char root[PATH+128];if(!trashRoot(root,sizeof(root),internal)||!trashMarker(root))return false;
  for(unsigned n=0;n<4096;++n){
    DIR*d=opendir(root);if(!d)return errno==ENOENT;
    char id[9]={};dirent*e;TrashItem item{};
    while((e=readdir(d))){if(trashId(e->d_name)&&trashRead(internal,e->d_name,item)){copy(id,sizeof(id),e->d_name);break;}}
    closedir(d);if(!id[0])return true;
    char folder[PATH+128],meta[PATH+128],data[PATH+128];
    if(!trashPaths(internal,id,folder,meta,data)||!trashEraseData(data))return false;
    if(unlink(meta)||rmdir(folder))return false;
  }return false;
}
static void trashFlags(bool internalMounted){trashWork.extFull=worker.mounted&&trashHas(false);if(internalMounted)trashWork.intFull=trashHas(true);}
static void trashDispatch(const Command&q){
  bool internal=q.name[0]=='I',intOn=q.name[1]=='1';
  if((internal&&!intOn)||(!internal&&!worker.mounted)){trashWork.count=0;trashWork.more=false;trashWork.internal=internal;trashFlags(intOn);result(false,"Selected disk is not mounted.");return;}
  bool ok=true;const char*msg="Trash loaded.";
  if(q.action==Action::TrashMove){ok=trashMove(internal,q.path);msg=ok?"Moved to Trash.":"Could not move to Trash; source retained.";}
  else if(q.action==Action::TrashRestore){ok=trashRestore(internal,q.path);msg=ok?"Put back in original folder.":"Cannot put back: original folder missing or name already exists.";}
  else if(q.action==Action::TrashEmpty){ok=trashEmpty(internal);msg=ok?"Trash emptied.":"Empty incomplete; remaining items retained.";}
  if(q.action!=Action::TrashList&&worker.mounted)refreshAfterWrite();
  trashScan(internal,q.action==Action::TrashList?q.offset:0);trashFlags(intOn);result(ok,msg);
}
