#pragma once
// Shared volume policy and worker. All IO happens on Arduino loop, under the
// same busy flag that excludes SD clients; INT utility jobs also respect it.
static bool (*intReady)()=nullptr;
static const char *intRoot=nullptr;
static unsigned transferSerial=0;
static bool transferChanged=false,transferIntAffected=false;
static char transferMessage[180]{};
static bool transferActive(){return busy&&(outbound.action==Action::Transfer||outbound.action==Action::TrashMove||outbound.action==Action::TrashRestore||outbound.action==Action::TrashEmpty||outbound.action==Action::TrashList||outbound.action==Action::Backup);}
static bool transferPath(const char*p,bool internal,bool root=false){
  if(!safeRelative(p))return false;
  if(!strcmp(p,"/"))return root;
  const char*s=p+1;
  while(*s){
    const char*end=strchr(s,'/');size_t n=end?size_t(end-s):strlen(s);
    char name[NAME+1];if(!n||n>NAME)return false;
    memcpy(name,s,n);name[n]=0;
    if(!validName(name)||strchr(name,'~')||!strncasecmp(name,".cros-",6))return false;
    if(!end)break;s=end+1;
  }
  if(!internal&&!strncasecmp(p,"/CroS",5)&&(p[5]==0||p[5]=='/')){
    if(root&&!strcasecmp(p,"/CroS/AppData"))return true;
    return !strncasecmp(p,"/CroS/AppData/",14)&&p[14];
  }
  return true;
}
static bool transferFull(char*out,size_t n,const char*p,bool internal){
  const char*base=internal?intRoot:MOUNT;
  if(!base||!safeRelative(p))return false;
  int k=snprintf(out,n,"%s%s",base,p);return k>=0&&size_t(k)<n;
}
static bool withinTransfer(const char*parent,const char*path){
  size_t n=strlen(parent);return !strncasecmp(parent,path,n)&&(path[n]==0||path[n]=='/');
}
struct TransferItem{char src[PATH+128],dst[PATH+128];bool directory;};
static bool transferCopyFile(const TransferItem&i,char*buf){
  char tmp[PATH+128];size_t prefix=strrchr(i.dst,'/')-i.dst+1;
  if(prefix+32>=sizeof(tmp))return false;
  memcpy(tmp,i.dst,prefix);
  static uint32_t nonce=0;
  snprintf(tmp+prefix,sizeof(tmp)-prefix,".cros-%08lx.part",(unsigned long)(millis()+(++nonce)));
  int in=open(i.src,O_RDONLY);if(in<0)return false;
  int out=open(tmp,O_WRONLY|O_CREAT|O_EXCL,0600);if(out<0){close(in);return false;}
  bool ok=true;uint64_t total=0;struct stat st{};
  if(fstat(in,&st)||!S_ISREG(st.st_mode))ok=false;
  while(ok){
    ssize_t n=read(in,buf,4096);if(n<0&&errno==EINTR)continue;
    if(n<0){ok=false;break;}if(!n)break;
    size_t pos=0;while(pos<(size_t)n){ssize_t w=write(out,buf+pos,(size_t)n-pos);if(w<0&&errno==EINTR)continue;if(w<=0){ok=false;break;}pos+=w;}
    total+=n;
    if(total>(uint64_t)st.st_size){ok=false;break;}
    if(!(total%65536))delay(1);
  }
  if(total!=(uint64_t)st.st_size)ok=false;
  if(close(in)!=0)ok=false;if(fsync(out)!=0)ok=false;if(close(out)!=0)ok=false;
  if(ok&&unusedPath(i.dst)&&rename(tmp,i.dst)==0)return true;
  unlink(tmp);return false;
}
static void transferFiles(const Command&q){
  transferChanged=false;
  const bool cut=q.name[0]=='M',srcInt=q.name[1]=='I',dstInt=q.name[2]=='I';
  if(strlen(q.name)!=3||(q.name[0]!='M'&&q.name[0]!='C')||
     (q.name[1]!='I'&&q.name[1]!='E')||(q.name[2]!='I'&&q.name[2]!='E')||
     ((!srcInt||!dstInt)&&!worker.mounted)||((srcInt||dstInt)&&!intRoot)||
     !transferPath(q.path,dstInt,true)){result(false,"Disk or destination unavailable.");return;}
  auto*items=(TransferItem*)heap_caps_malloc(sizeof(TransferItem)*PAGE,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!items){result(false,"Not enough PSRAM for transfer.");return;}
  unsigned n=0;const char*p=q.text;const char*error=nullptr;
  // Validate the entire batch before performing any writes.
  while(*p&&!error){
    const char*e=strchr(p,'\n');char rel[PATH],dst[PATH];struct stat st{};
    if(!e||e-p>=PATH||e==p||n>=PAGE){error="Invalid clipboard.";break;}
    memcpy(rel,p,e-p);rel[e-p]=0;p=e+1;auto&i=items[n];
    const char*base=strrchr(rel,'/');
    if(!base||!transferPath(rel,srcInt)||!childPath(dst,sizeof(dst),q.path,base+1)||!transferPath(dst,dstInt)||
       !transferFull(i.src,sizeof(i.src),rel,srcInt)||!transferFull(i.dst,sizeof(i.dst),dst,dstInt)||
       stat(i.src,&st)||(!S_ISREG(st.st_mode)&&!S_ISDIR(st.st_mode))){error="Source missing, protected or invalid.";break;}
    i.directory=S_ISDIR(st.st_mode);
    if(!i.directory&&(!cut||srcInt!=dstInt)&&uint64_t(st.st_size)>128ULL*1024*1024){error="Copy limit is 128 MiB per file.";break;}
    if(i.directory&&(!cut||srcInt!=dstInt)){error="Folders can only be moved within one disk.";break;}
    if((srcInt==dstInt&&withinTransfer(rel,dst))||!unusedPath(i.dst)){error="Destination exists, or is inside the source.";break;}
    for(unsigned j=0;j<n;++j)if(!strcasecmp(items[j].dst,i.dst)){error="Duplicate destination names.";break;}
    ++n;
  }
  if(!n&&!error)error="Clipboard empty.";
  char*allocation=nullptr,*buffer=nullptr;
  if(!error&&(!cut||srcInt!=dstInt)){
    allocation=(char*)heap_caps_malloc(4096+63,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
    if(allocation)buffer=(char*)(((uintptr_t)allocation+63)&~uintptr_t(63));
    else error="Not enough DMA RAM for copying.";
  }
  unsigned done=0;
  if(!error)for(;done<n;++done){
    auto&i=items[done];
    if(cut&&srcInt==dstInt){
      if(!unusedPath(i.dst)||rename(i.src,i.dst)){error="Move failed.";break;}
      transferChanged=true;
    }else{
      if(!unusedPath(i.dst)||!transferCopyFile(i,buffer)){error="Copy failed; source retained.";break;}
      transferChanged=true;
      if(cut&&unlink(i.src)){error="Copy saved, but source could not be removed.";break;}
    }
  }
  if(allocation)heap_caps_free(allocation);heap_caps_free(items);
  if(worker.mounted)refreshAfterWrite();
  char msg[180];if(error)snprintf(msg,sizeof(msg),"%u/%u completed. %s",done,n,error);
  else snprintf(msg,sizeof(msg),"%u item(s) %s.",done,cut?"moved":"copied");
  result(!error,msg);
}
