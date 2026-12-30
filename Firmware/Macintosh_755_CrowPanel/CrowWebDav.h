#pragma once
// Included inside crowTransfer, after HTTP helpers. Lightweight local-drive subset.
// All filesystem calls run under the existing SD lease, never on the GUI task.
static constexpr char DAV_ROOT[]="/dav";
static constexpr char DAV_ALLOW[]="Allow: OPTIONS, PROPFIND, HEAD, GET, PUT, MKCOL, MOVE\r\nDAV: 1\r\n";
static bool davRoute(const char*p){return p&&!strncmp(p,DAV_ROOT,4)&&(p[4]==0||p[4]=='/');}
static bool davPath(const char*url,char*out,size_t cap){
  if(!davRoute(url)||strchr(url,'?')||strchr(url,'#'))return false;
  if(!url[4]){storage::copy(out,cap,"/");return true;}
  if(!decode(url+4,out,cap))return false;
  size_t n=strlen(out);if(n>1&&out[n-1]=='/')out[--n]=0;
  if(!storage::safeRelative(out))return false;
  // Validate every FAT component, including encoded slash and dot paths.
  for(char*p=out+1;*p;){char*e=strchr(p,'/');if(e)*e=0;
    bool ok=storage::validName(p)&&strncasecmp(p,".crow-",6);if(e)*e='/';if(!ok)return false;if(!e)break;p=e+1;}
  return true;
}
static bool davWritable(const char*p,bool mkdirRoot=false){return networkWritable(p,mkdirRoot);}
static bool davResponse(int fd,int code,const char*why,const char*extra="",uint64_t size=0){
  char h[480];int n=snprintf(h,sizeof(h),"HTTP/1.1 %d %s\r\nContent-Length: %llu\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n%s\r\n",code,why,(unsigned long long)size,extra);
  return n>0&&(size_t)n<sizeof(h)&&replyBytes(fd,h,n);
}
static bool davNumber(const char*p,uint64_t&n){n=0;if(!p||!*p)return false;for(;*p;++p){if(*p<'0'||*p>'9'||n>(UINT64_MAX-unsigned(*p-'0'))/10)return false;n=n*10+unsigned(*p-'0');}return true;}
static bool davContinue(int fd,const Request&r){
  if(!r.expect)return true;if(strcasecmp(r.expect,"100-continue"))return false;
  return replyBytes(fd,"HTTP/1.1 100 Continue\r\n\r\n",25);
}
struct DavBody {
  int fd;Session&s;uint32_t at;
  int take(void*p,size_t n){if(!n)return 0;unsigned buffered=s.buffered-s.bodyOffset;if(buffered){if(n>buffered)n=buffered;memcpy(p,s.header+s.bodyOffset,n);s.bodyOffset+=n;return (int)n;}return recvSome(fd,p,n,at);}
  bool exact(void*p,size_t n){auto*b=(uint8_t*)p;while(n){int got=take(b,n);if(got<=0)return false;b+=got;n-=got;}return true;}
  bool line(char*b,size_t cap){size_t n=0;for(;;){char c;if(!exact(&c,1))return false;if(c=='\r'){char lf;if(!exact(&lf,1)||lf!='\n')return false;b[n]=0;return true;}if(c<' '||n+1>=cap)return false;b[n++]=c;}}
};
static bool davBody(int fd,Session&s,const Request&r,uint32_t limit,bool writing,uint32_t&done){
  done=0;uint64_t size=0;bool chunked=r.transferEncoding;
  if(chunked){if(!r.encoding||strcasecmp(r.encoding,"chunked")||r.length)return false;}
  else if(r.length){if(!davNumber(r.length,size)||size>limit)return false;}
  if(!davContinue(fd,r))return false;
  DavBody b{fd,s,millis()};
  auto transfer=[&](uint64_t count){if(count>limit-done)return false;
    while(count){size_t n=count>CHUNK?CHUNK:(size_t)count;int got=b.take(s.stage,n);if(got<=0)return false;
      if(writing&&!writeChunk(s,s.stage,got))return false;done+=(uint32_t)got;count-=got;
      if(writing){received=done;delay(1);}if(stopRequested.load())return false;}
    return true;};
  if(!chunked)return transfer(size)&&s.buffered==s.bodyOffset;
  for(;;){char line[96];if(!b.line(line,sizeof(line)))return false;char*p=line;uint64_t n=0;unsigned digits=0;
    while(*p&&*p!=';'){int h=hexDigit(*p++);if(h<0||n>(UINT64_MAX-h)/16)return false;n=n*16+h;++digits;}
    if(!digits)return false;if(!n){for(unsigned i=0;i<16;++i){if(!b.line(line,sizeof(line)))return false;if(!line[0])return s.buffered==s.bodyOffset;}return false;}
    if(!transfer(n))return false;char crlf[2];if(!b.exact(crlf,2)||crlf[0]!='\r'||crlf[1]!='\n')return false;
  }
}
static bool davNoBody(const Request&r){uint64_t n=0;return !r.transferEncoding&&(!r.length||(davNumber(r.length,n)&&n==0))&&!r.expect;}
static bool davChunk(int fd,const char*p,size_t n){char h[24];int len=snprintf(h,sizeof(h),"%lx\r\n",(unsigned long)n);return len>0&&replyBytes(fd,h,len)&&replyBytes(fd,p,n)&&replyBytes(fd,"\r\n",2);}
static bool davChunk(int fd,const char*p){return davChunk(fd,p,strlen(p));}
static bool davEscaped(int fd,const char*p,bool url){
  // Stream in bounded pieces; filename bytes are percent-encoded in hrefs and XML-escaped in labels.
  char buf[256];size_t n=0;static const char hex[]="0123456789ABCDEF";
  for(;*p;++p){unsigned char c=*p;char tmp[4]={};const char*piece=tmp;size_t count=1;tmp[0]=c;
    if(url){if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~'||c=='/')){tmp[0]='%';tmp[1]=hex[c>>4];tmp[2]=hex[c&15];count=3;}}
    else {switch(c){case '&':piece="&amp;";count=5;break;case '<':piece="&lt;";count=4;break;case '>':piece="&gt;";count=4;break;case '\"':piece="&quot;";count=6;break;case '\'':piece="&apos;";count=6;break;}}
    if(n+count>sizeof(buf)){if(!davChunk(fd,buf,n))return false;n=0;}memcpy(buf+n,piece,count);n+=count;
  }return !n||davChunk(fd,buf,n);
}
static void davDate(time_t when,char*out,size_t size){struct tm t{};if(!gmtime_r(&when,&t)||!strftime(out,size,"%a, %d %b %Y %H:%M:%S GMT",&t))storage::copy(out,size,"Thu, 01 Jan 1970 00:00:00 GMT");}
static bool davProps(int fd,const char*path,const struct stat&st){
  bool dir=S_ISDIR(st.st_mode);const char*name=!strcmp(path,"/")?"Ext Disk":strrchr(path,'/')+1;
  if(!davChunk(fd,"<D:response><D:href>/dav")||!davEscaped(fd,path,true)||(dir&&strcmp(path,"/")&&!davChunk(fd,"/"))||!davChunk(fd,"</D:href><D:propstat><D:prop><D:displayname>")||!davEscaped(fd,name,false)||!davChunk(fd,"</D:displayname>"))return false;
  char b[512],date[64];davDate(st.st_mtime,date,sizeof(date));
  int n=snprintf(b,sizeof(b),"<D:resourcetype>%s</D:resourcetype><D:getcontentlength>%llu</D:getcontentlength><D:getcontenttype>%s</D:getcontenttype><D:getlastmodified>%s</D:getlastmodified></D:prop><D:status>HTTP/1.1 200 OK</D:status></D:propstat></D:response>",dir?"<D:collection/>":"",(unsigned long long)(dir?0:st.st_size),dir?"httpd/unix-directory":"application/octet-stream",date);
  return n>0&&(size_t)n<sizeof(b)&&davChunk(fd,b,n);
}
static void davPropfind(int fd,Session&s,const Request&r,const char*path,const char*physical,const struct stat&st){
  if(!r.depth||(strcmp(r.depth,"0")&&strcmp(r.depth,"1"))){davResponse(fd,403,"Finite Depth Required");return;}
  uint32_t n=0;if(!davBody(fd,s,r,8192,false,n)){davResponse(fd,400,"Bad Request");return;}
  DIR*d=nullptr;if(S_ISDIR(st.st_mode)&&!strcmp(r.depth,"1")){d=opendir(physical);if(!d){davResponse(fd,403,"Forbidden");return;}}
  const char*header="HTTP/1.1 207 Multi-Status\r\nContent-Type: application/xml; charset=utf-8\r\nTransfer-Encoding: chunked\r\nConnection: close\r\nDAV: 1\r\nCache-Control: no-store\r\n\r\n";
  bool ok=replyBytes(fd,header,strlen(header))&&davChunk(fd,"<?xml version=\"1.0\" encoding=\"utf-8\"?><D:multistatus xmlns:D=\"DAV:\">")&&davProps(fd,path,st);
  if(d){while(ok&&!stopRequested.load()){
    errno=0;auto*e=readdir(d);if(!e){if(errno)ok=false;break;}
    if(!storage::validName(e->d_name)||!strncasecmp(e->d_name,".crow-",6))continue;
    char rel[storage::PATH],full[storage::PATH+32];struct stat info{};
    if(!storage::childPath(rel,sizeof(rel),path,e->d_name)||!storage::fullPath(full,sizeof(full),rel)||stat(full,&info))continue;
    if(!S_ISDIR(info.st_mode)&&!S_ISREG(info.st_mode))continue;ok=davProps(fd,rel,info);delay(1);
  }closedir(d);}
  if(ok&&!stopRequested.load()&&davChunk(fd,"</D:multistatus>"))replyBytes(fd,"0\r\n\r\n",5);
}
static void davDownload(int fd,Session&s,const Request&r,const char*physical,const struct stat&st){
  bool head=!strcmp(r.method,"HEAD");
  if(!davNoBody(r)||(!S_ISREG(st.st_mode)&&!(head&&S_ISDIR(st.st_mode)))){davResponse(fd,405,"Method Not Allowed",DAV_ALLOW);return;}
  uint64_t size=S_ISDIR(st.st_mode)?0:(uint64_t)st.st_size;
  // Full-file streaming; Range may be ignored by HTTP servers and gets 200.
  if(!head){s.file=open(physical,O_RDONLY);if(s.file<0){davResponse(fd,403,"Forbidden");return;}}
  char extra[160],date[64];davDate(st.st_mtime,date,sizeof(date));snprintf(extra,sizeof(extra),"Content-Type: application/octet-stream\r\nLast-Modified: %s\r\n",date);
  if(!davResponse(fd,200,"OK",extra,size)||head)return;
  uint64_t done=0;while(done<size&&!stopRequested.load()){
    size_t n=(size-done)>CHUNK?CHUNK:(size_t)(size-done);ssize_t got=read(s.file,s.stage,n);if(got<=0||!replyBytes(fd,(const char*)s.stage,got))break;done+=got;delay(1);
  }cleanup(s);
}
static void davPut(int fd,Session&s,const Request&r,const char*path,bool replace){
  uint64_t size=0;if(r.transferEncoding){if(!r.encoding||strcasecmp(r.encoding,"chunked")||r.length){davResponse(fd,400,"Bad Request");return;}}
  else if(!davNumber(r.length,size)){davResponse(fd,411,"Length Required");return;}
  if(size>MAX_FILE){davResponse(fd,413,"Content Too Large");return;}
  uint64_t total=0,free=0;if(esp_vfs_fat_info(storage::MOUNT,&total,&free)==ESP_OK&&size>free){davResponse(fd,507,"Insufficient Storage");return;}
  if(!storage::parentOf(s.folder,sizeof(s.folder),path)){davResponse(fd,409,"Conflict");return;}
  storage::copy(s.name,sizeof(s.name),strrchr(path,'/')+1);
  if(!prepare(s,false,replace)){cleanup(s);davResponse(fd,409,"Conflict");return;}
  received=0;expected=(uint32_t)size;state=Status::Receiving;uint32_t done=0;
  if(davBody(fd,s,r,MAX_FILE,true,done)&&commit(s,replace)){++saved;s.changed=true;state=Status::Saved;
    davResponse(fd,replace?204:201,replace?"No Content":"Created");}
  else{state=stopRequested.load()?Status::Cancelled:Status::FileError;davResponse(fd,500,"Upload Failed");}cleanup(s);
}
static bool davDestination(const Request&r,char*out,size_t cap){
  if(!r.destination)return false;const char*p=r.destination;
  if(!strncasecmp(p,"http://",7)){p+=7;const char*slash=strchr(p,'/');if(!slash||!r.host||strlen(r.host)!=(size_t)(slash-p)||strncasecmp(p,r.host,slash-p))return false;p=slash;}
  return davPath(p,out,cap);
}
static void handleDav(int fd,Session&s,const Request&r){
  char path[storage::PATH],physical[storage::PATH+32];
  if(r.origin){davResponse(fd,403,"Forbidden");return;} // no cross-origin DAV requests
  if(r.expect&&strcasecmp(r.expect,"100-continue")){davResponse(fd,417,"Expectation Failed");return;}
  if(!davPath(r.path,path,sizeof(path))||!storage::fullPath(physical,sizeof(physical),path)){davResponse(fd,400,"Bad Request");return;}
  if(!strcmp(r.method,"OPTIONS")){davResponse(fd,200,"OK",DAV_ALLOW);return;}
  struct stat st{};bool exists=stat(physical,&st)==0;if(!exists&&errno!=ENOENT){davResponse(fd,403,"Forbidden");return;}
  if(!strcmp(r.method,"PROPFIND")){if(exists)davPropfind(fd,s,r,path,physical,st);else davResponse(fd,404,"Not Found");return;}
  if(!strcmp(r.method,"HEAD")||!strcmp(r.method,"GET")){if(exists)davDownload(fd,s,r,physical,st);else davResponse(fd,404,"Not Found");return;}
  if(!davWritable(path,!strcmp(r.method,"MKCOL"))){davResponse(fd,403,"Forbidden");return;}
  if(!strcmp(r.method,"PUT")){
    // No ETags are advertised. Only the "*" existence conditions can be
    // satisfied; reject unsupported conditional replacements rather than
    // silently ignoring the user's no-overwrite request.
    if((r.ifMatch&&(strcmp(r.ifMatch,"*")||!exists))||
       (r.ifNoneMatch&&(strcmp(r.ifNoneMatch,"*")||exists))||
       (exists&&(!appDataFile(path)||!S_ISREG(st.st_mode)))){
      davResponse(fd,412,"Precondition Failed");return;
    }
    davPut(fd,s,r,path,exists);return;
  }
  if(!strcmp(r.method,"MKCOL")){if(!davNoBody(r)){davResponse(fd,415,"Unsupported Media Type");return;}if(exists){davResponse(fd,405,"Method Not Allowed",DAV_ALLOW);return;}
    if(mkdir(physical,0775)==0){s.changed=true;davResponse(fd,201,"Created");}else davResponse(fd,409,"Conflict");return;}
  if(!strcmp(r.method,"MOVE")){ // No recursive remote operations.
    char dest[storage::PATH],full[storage::PATH+32];
    if(!davNoBody(r)||!exists||!S_ISREG(st.st_mode)||!davDestination(r,dest,sizeof(dest))||!davWritable(dest)||!storage::fullPath(full,sizeof(full),dest)||!strcasecmp(path,dest)){davResponse(fd,409,"Conflict");return;}
    if(r.overwrite&&strcmp(r.overwrite,"T")&&strcmp(r.overwrite,"F")){davResponse(fd,400,"Bad Request");return;}
    struct stat target{};bool replacing=stat(full,&target)==0;
    if(!replacing&&errno!=ENOENT){davResponse(fd,409,"Conflict");return;}
    if(replacing&&(!appDataFile(dest)||!S_ISREG(target.st_mode)||(r.overwrite&&!strcmp(r.overwrite,"F")))){
      davResponse(fd,412,"Precondition Failed");return;
    }
    if((replacing?replaceRegular(physical,full):rename(physical,full)==0)){
      s.changed=true;davResponse(fd,replacing?204:201,replacing?"No Content":"Created");
    }else davResponse(fd,409,"Conflict");return;}
  davResponse(fd,405,"Method Not Allowed",DAV_ALLOW);
}
