#pragma once
// Bounded network worker: only the UI thread submits and consumes; worker never touches LVGL.
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "CrowTrust.h"
#include "CrowTrustCompact.h"
#include "CrowTlsMemory.h"
#include <atomic>
#include <esp_heap_caps.h>
#include <new>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <strings.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace crowSuiteNet {
enum class Job : uint8_t { Web, Weather, Inbox, ReadMail, SendMail };
enum class Phase : uint8_t { Idle, Running, Done };
struct Request {
  Job job;
  uint32_t token, uid, validity;
  char url[512], city[72], imap[96], smtp[96], user[128], password[128], to[128], subject[128], body[1536];
};
struct MailItem { uint32_t uid; char title[180], from[140], date[80]; };
struct Link { char url[512], title[88]; };
// Parsing buffers belong to the per-request PSRAM allocation, not a task's
// scarce internal stack. Only the network worker may use them while Running.
struct Scratch {
  char line[1024],greeting[1024],user[260],password[260],command[530];
  char current[512],target[512],location[512];
};
static constexpr unsigned WEATHER_DAYS=5;
struct Result {
  Job job; uint32_t token, validity; bool ok, truncated;
  char status[160], text[8192], finalUrl[512], place[120], observed[40];
  char day[WEATHER_DAYS][16]; float temperature, humidity, wind, hi[WEATHER_DAYS], lo[WEATHER_DAYS], feelsLike, precipChance; int code, codes[WEATHER_DAYS];
  unsigned linkCount, mailCount; Link links[10]; MailItem messages[6];
  Scratch scratch;
};
static Request request{};
// Large network workspace lives in PSRAM, allocated for a single job.
static Result *netResultPtr=nullptr;
static Result& netResult(){return *netResultPtr;}
static bool workspaceAllocationFailed=false; // GUI task owns allocation/release
static std::atomic<Phase> phase{Phase::Idle};
static std::atomic<bool> cancelled{false};
static constexpr size_t RAW_BYTES=16385; // Mail and Weather unchanged.
static constexpr size_t WEB_RAW_BYTES=512*1024+1; // 512 KiB HTTP source + NUL
static constexpr size_t WEB_FALLBACK_BYTES=128*1024+1;
static char *raw=nullptr; // PSRAM, worker-owned while phase is Running
static size_t rawCapacity=0; // includes NUL; allocated for each request
static uint32_t startAt;
static constexpr uint32_t MAX_JOB_MS=45000;
static constexpr uint32_t NET_STACK=16384;
static constexpr unsigned INTERNAL_CAPS=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
// Leave a modest reserve for system tasks. The actual secure connect still
// checks every TLS allocation. PSRAM allocation mode may hold TLS records there.
#if (defined(CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC) && CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC) || (defined(CONFIG_MBEDTLS_DEFAULT_MEM_ALLOC) && CONFIG_MBEDTLS_DEFAULT_MEM_ALLOC)
static constexpr unsigned TLS_FREE_MIN=24*1024,TLS_LARGEST_MIN=8*1024;
#else
static constexpr unsigned TLS_FREE_MIN=40*1024,TLS_LARGEST_MIN=17*1024;
#endif
static unsigned tlsFreeMin(){return crowTlsMemory::allExternal()?24*1024:TLS_FREE_MIN;}
static unsigned tlsLargestMin(){return crowTlsMemory::allExternal()?8*1024:TLS_LARGEST_MIN;}
static bool tlsMemoryOK(size_t freeBytes,size_t largest){
  return freeBytes>=tlsFreeMin()&&largest>=tlsLargestMin();
}
static void initTlsMemory(){crowTlsMemory::init();}
static void traceHeap(const char *stage){
  Serial.printf("[CroS Net] %s: internal=%lu largest=%lu PSRAM=%lu\n",stage,
    (unsigned long)heap_caps_get_free_size(INTERNAL_CAPS),
    (unsigned long)heap_caps_get_largest_free_block(INTERNAL_CAPS),
    (unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
}
static void copy(char *dst,size_t n,const char *s){if(n){snprintf(dst,n,"%s",s?s:"");}}
static void wipe(void *p,size_t n){volatile uint8_t*b=(volatile uint8_t*)p;while(n--)*b++=0;}
// No global constructor or internal-RAM fallback: leave the desktop running
// if a job cannot obtain PSRAM. The GUI only frees after phase == Done.
static void releaseWorkspace(){
  if(netResultPtr){wipe(netResultPtr,sizeof(Result));heap_caps_free(netResultPtr);netResultPtr=nullptr;}
  if(raw){wipe(raw,rawCapacity);heap_caps_free(raw);raw=nullptr;}
  rawCapacity=0;
}
static bool allocateWorkspace(Job job){
  releaseWorkspace();
  void *p=heap_caps_malloc(sizeof(Result),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!p){workspaceAllocationFailed=true;return false;}
  netResultPtr=new(p) Result{};
  const size_t sizes[]={job==Job::Web?WEB_RAW_BYTES:RAW_BYTES,WEB_FALLBACK_BYTES,RAW_BYTES};
  const unsigned attempts=job==Job::Web?3:1;
  for(unsigned i=0;i<attempts;++i){
    // Leave PSRAM headroom for TLS rather than filling the last large block.
    if(job==Job::Web&&i+1<attempts&&heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)<sizes[i]+128*1024)continue;
    raw=static_cast<char*>(heap_caps_malloc(sizes[i],MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(raw){rawCapacity=sizes[i];break;}
  }
  if(!raw){releaseWorkspace();workspaceAllocationFailed=true;return false;}
  if(job==Job::Web)Serial.printf("[CroS Web] HTTP source buffer: %lu KiB PSRAM\n",(unsigned long)((rawCapacity-1)/1024));
  return true;
}
static bool busy(){return phase.load()!=Phase::Idle;}
static bool expired(){return cancelled.load()||(uint32_t)(millis()-startAt)>MAX_JOB_MS;}
static bool fail(const char *msg){copy(netResult().status,sizeof(netResult().status),msg);return false;}
static bool clockOK(){return time(nullptr)>=1704067200;}
static bool ascii(const char*s,size_t max,bool spaces=true){
  if(!s||!*s||strlen(s)>=max)return false;
  for(;*s;++s)if((unsigned char)*s<(spaces?32:33)||(unsigned char)*s>126)return false;
  return true;
}
static bool hostOK(const char *s){
  if(!ascii(s,96,false))return false;
  for(;*s;++s)if(!isalnum((unsigned char)*s)&&*s!='.'&&*s!='-')return false;
  return true;
}
static bool addressOK(const char *s){
  if(!ascii(s,128,false))return false;
  const char *at=strchr(s,'@');if(!at||at==s||!at[1]||strchr(at+1,'@')||!hostOK(at+1))return false;
  for(const char *p=s;p<at;++p)if(!isalnum((unsigned char)*p)&&!strchr("._+-",*p))return false;
  return true;
}
struct Url{bool tls;uint16_t port;char host[96],path[512];};
static bool parseUrl(const char*s,Url&u){
  if(!ascii(s,512,false))return false;
  size_t scheme=!strncmp(s,"https://",8)?8:!strncmp(s,"http://",7)?7:0;if(!scheme)return false;
  u.tls=scheme==8;u.port=u.tls?443:80;
  const char *h=s+scheme,*end=h+strcspn(h,"/?#"),*colon=(const char*)memchr(h,':',end-h);
  size_t n=(colon?colon:end)-h;if(!n||n>=sizeof(u.host))return false;
  memcpy(u.host,h,n);u.host[n]=0;if(!hostOK(u.host))return false;
  if(colon){char *p;long port=strtol(colon+1,&p,10);if(p!=end||p==colon+1||port<1||port>65535)return false;u.port=port;}
  if(*end=='/')copy(u.path,sizeof(u.path),end);
  else if(*end=='?')snprintf(u.path,sizeof(u.path),"/%s",end);
  else copy(u.path,sizeof(u.path),"/");
  char *frag=strchr(u.path,'#');if(frag)*frag=0;return true;
}
static bool resolve(const char *base,const char *href,char *out,size_t cap){
  Url b{},test{};if(!parseUrl(base,b)||!ascii(href,512,false)||href[0]=='#')return false;
  char origin[120];
  if((b.tls&&b.port==443)||(!b.tls&&b.port==80))snprintf(origin,sizeof(origin),"%s://%s",b.tls?"https":"http",b.host);
  else snprintf(origin,sizeof(origin),"%s://%s:%u",b.tls?"https":"http",b.host,(unsigned)b.port);
  int n=-1;
  if(!strncmp(href,"http://",7)||!strncmp(href,"https://",8))n=snprintf(out,cap,"%s",href);
  else if(!strncmp(href,"//",2))n=snprintf(out,cap,"%s:%s",b.tls?"https":"http",href);
  else if(href[0]=='/')n=snprintf(out,cap,"%s%s",origin,href);
  else {
    if(strchr(href,':'))return false;
    char *q=strchr(b.path,'?');if(q)*q=0;
    if(href[0]=='?')n=snprintf(out,cap,"%s%s%s",origin,b.path,href);
    else{char*slash=strrchr(b.path,'/');if(slash)slash[1]=0;n=snprintf(out,cap,"%s%s%s",origin,b.path,href);}
  }
  return n>=0&&(size_t)n<cap&&parseUrl(out,test);
}
struct Socket {
  WiFiClient plain; WiFiClientSecure secure; Client *c=nullptr;
  bool open(const char *host,uint16_t port,bool tls){
    if(expired())return false;
    if(tls){
      if(!clockOK())return fail("Clock not set. Connect Wi-Fi and wait for time sync.");
      traceHeap("Before TLS");
      if(crowTlsMemory::active()){
        const size_t freePS=heap_caps_get_free_size(crowTlsMemory::TLS_PSRAM_CAPS);
        const size_t largestPS=heap_caps_get_largest_free_block(crowTlsMemory::TLS_PSRAM_CAPS);
        if(freePS<96*1024||largestPS<20*1024)return fail("Not enough PSRAM for TLS. Close unused apps and retry.");
      }
      const size_t freeBytes=heap_caps_get_free_size(INTERNAL_CAPS);
      const size_t largest=heap_caps_get_largest_free_block(INTERNAL_CAPS);
      if(!tlsMemoryOK(freeBytes,largest)){
        snprintf(netResult().status,sizeof(netResult().status),
          "TLS memory low: %lu KiB free, %lu KiB largest. Close unused apps and retry.",
          (unsigned long)(freeBytes/1024),(unsigned long)(largest/1024));
        return false;
      }
#if defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE) && CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
      // Same trusted CA identities, compact indexed bundle rather than
      // parsing all 22 PEM certs into heap on every connection.
      Serial.println("[CroS Net] TLS trust: compact CA bundle");
      secure.setCACertBundle(crowTrust::compactRoots,sizeof(crowTrust::compactRoots));
#else
      Serial.println("[CroS Net] TLS trust: PEM roots");
      secure.setCACert(crowTrust::roots);
#endif
      secure.setHandshakeTimeout(8);
      c=&secure;
      if(secure.connect(host,port,6000)>0){traceHeap("TLS established");return true;}
      char err[96]={};int code=secure.lastError(err,sizeof(err));
      traceHeap("TLS failed");Serial.printf("[CroS Net] TLS error %d (port %u)\n",code,(unsigned)port);
      if(code==-0x7F00)snprintf(netResult().status,sizeof(netResult().status),
        "TLS allocation failed (%d). See [CroS Net] allocation diagnostics.",code);
      else snprintf(netResult().status,sizeof(netResult().status),
        "TLS connection failed (%d). Check server, clock or certificate; see Serial Monitor.",code);
      return false;
    }
    c=&plain;return plain.connect(host,port,6000)>0;
  }
  ~Socket(){if(c)c->stop();}
  bool send(const char*s){return write((const uint8_t*)s,strlen(s));}
  bool write(const uint8_t*p,size_t n){
    if(!c)return false;
    while(n&&!expired()){size_t k=c->write(p,n);if(!k||k>n)return false;p+=k;n-=k;}
    return n==0;
  }
  // -1 timeout/failure; -2 clean EOF.
  int byte(){
    uint32_t began=millis();
    while(!expired()&&(uint32_t)(millis()-began)<5000){
      if(c->available()){int ch=c->read();if(ch>=0)return ch;}
      else if(!c->connected())return -2;
      vTaskDelay(pdMS_TO_TICKS(5)>0?pdMS_TO_TICKS(5):1);
    }
    return -1;
  }
  // Bulk body reads avoid a TLS available/read round-trip for every byte.
  // Keep each operation bounded and honor the existing cancellation/deadline.
  int readSome(char*dst,size_t cap){
    if(!c||!cap)return -1;
    uint32_t began=millis();
    while(!expired()&&(uint32_t)(millis()-began)<5000){
      int ready=c->available();
      if(ready>0){
        size_t take=cap;
        if(take>(size_t)ready)take=(size_t)ready;
        if(take>4096)take=4096;
        int got=c->read((uint8_t*)dst,take);
        if(got>0)return (size_t)got<=take?got:-1;
        if(got<0&&!c->connected())return -2;
      }else if(!c->connected())return -2;
      vTaskDelay(pdMS_TO_TICKS(5)>0?pdMS_TO_TICKS(5):1);
    }
    return -1;
  }
  bool line(char *dst,size_t cap){
    size_t n=0;for(;;){int ch=byte();if(ch<0)return false;if(ch=='\n'){dst[n]=0;return true;}if(ch=='\r')continue;
      if(n+1>=cap||ch==0)return false;dst[n++]=(char)ch;}
  }
};
static bool http(const char*url,char *final,size_t finalCap){
  Scratch &work=netResult().scratch;
  auto &current=work.current;auto &target=work.target;auto &line=work.line;auto &location=work.location;
  copy(current,sizeof(current),url);
  for(int redirects=0;redirects<=3;++redirects){
    Url u{};if(!parseUrl(current,u))return fail("Invalid HTTP/HTTPS URL.");
    Socket s;if(!s.open(u.host,u.port,u.tls)){if(!netResult().status[0])fail(u.tls?"HTTPS/TLS connection failed. Check clock and certificate.":"Could not connect to web server.");return false;}
    char host[112];snprintf(host,sizeof(host),"%s:%u",u.host,(unsigned)u.port);
    if(!s.send("GET ")||!s.send(u.path)||!s.send(" HTTP/1.0\r\nHost: ")||!s.send(host)||
       !s.send("\r\nUser-Agent: CrowPanel/5.9.7\r\nAccept: text/html,text/plain,application/json\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n"))return fail("HTTP request failed.");
    if(!s.line(line,sizeof(line))||strncmp(line,"HTTP/",5))return fail("Invalid HTTP response.");
    char *p=strchr(line,' ');int code=p?atoi(p+1):0;long length=-1;bool chunked=false,compressed=false,unsupportedType=false;
    location[0]=0;bool done=false;
    for(int i=0;i<64;++i){
      if(!s.line(line,sizeof(line)))return fail("HTTP response headers timed out or too long.");
      if(!*line){done=true;break;}
      if(!strncasecmp(line,"Content-Length:",15)){char*e;long x=strtol(line+15,&e,10);if(e!=line+15&&x>=0)length=x;}
      else if(!strncasecmp(line,"Location:",9)){const char*v=line+9;while(*v==' ')++v;copy(location,sizeof(location),v);}
      else if(!strncasecmp(line,"Transfer-Encoding:",18)){char *v=line+18;while(*v==' ')++v;if(!strcasecmp(v,"chunked"))chunked=true;else return fail("Unsupported HTTP transfer encoding.");}
      else if(!strncasecmp(line,"Content-Type:",13)){const char*v=line+13;while(*v==' ')++v;unsupportedType=strncasecmp(v,"text/",5)&&strncasecmp(v,"application/json",16)&&strncasecmp(v,"application/xhtml+xml",21);}
      else if(!strncasecmp(line,"Content-Encoding:",17)){const char*v=line+17;while(*v==' ')++v;compressed=strcasecmp(v,"identity")!=0;}
    }
    if(!done)return fail("Too many HTTP response headers.");
    if(code>=300&&code<400&&location[0]){
      if(!resolve(current,location,target,sizeof(target)))return fail("Unsupported redirect URL.");
      if(u.tls&&strncmp(target,"https://",8))return fail("HTTPS to HTTP redirect blocked.");
      copy(current,sizeof(current),target);continue;
    }
    if(code!=200){snprintf(netResult().status,sizeof(netResult().status),"HTTP %d: server did not return a page.",code);return false;}
    if(compressed)return fail("Compressed HTML is not supported by this browser.");
    if(unsupportedType)return fail("This browser can display text pages only.");
    size_t n=0;const size_t limit=rawCapacity-1;netResult().truncated=false;
    if(chunked){
      for(;;){
        if(!s.line(line,sizeof(line)))return fail("Incomplete chunked response.");
        char *end;unsigned long size=strtoul(line,&end,16);
        if(end==line||(*end&&*end!=';'))return fail("Invalid HTTP chunk.");
        if(!size)break;
        const size_t available=limit-n;
        const size_t take=size>available?available:(size_t)size;
        size_t received=0;
        while(received<take){
          int got=s.readSome(raw+n,take-received);if(got<=0)return fail("HTTP body interrupted.");
          n+=(size_t)got;received+=(size_t)got;
        }
        if(size>take){netResult().truncated=true;break;}
        if(s.byte()!='\r'||s.byte()!='\n')return fail("Invalid HTTP chunk boundary.");
        // A chunk exactly filling the buffer is complete if the next is zero.
      }
    }else{
      while(n<limit&&(length<0||n<(size_t)length)){
        size_t take=limit-n;if(length>=0&&(size_t)length-n<take)take=(size_t)length-n;
        int got=s.readSome(raw+n,take);
        if(got==-2){if(length>=0&&n<(size_t)length)return fail("Incomplete HTTP body.");break;}
        if(got<=0)return fail("HTTP body timed out.");n+=(size_t)got;
      }
      if(n==limit){
        if(length>=0)netResult().truncated=n<(size_t)length;
        else netResult().truncated=s.byte()!=-2; // unknown length: check for EOF
      }
    }
    raw[n]=0;copy(final,finalCap,current);return true;
  }
  return fail("Too many redirects.");
}
static void append(char *out,size_t cap,size_t &n,char c){if(n+1<cap){out[n++]=c;out[n]=0;}}
static void textBreak(char*out,size_t cap,size_t&n){if(n&&out[n-1]!='\n')append(out,cap,n,'\n');}
static const char* entity(const char*p,char&c){
  struct E{const char*name;char c;};static const E ents[]={{"amp;",'&'},{"lt;",'<'},{"gt;",'>'},{"quot;",'"'},{"apos;",'\''},{"#39;",'\''},{"nbsp;",' '}};
  for(const auto&e:ents)if(!strncmp(p+1,e.name,strlen(e.name))){c=e.c;return p+1+strlen(e.name);}
  return p+1;
}
static bool hrefAttr(const char *p,const char*end,char*out,size_t cap){
  while(p<end){
    while(p<end&&isspace((unsigned char)*p))++p;
    const char*k=p;while(p<end&&!isspace((unsigned char)*p)&&*p!='=')++p;
    size_t n=p-k;while(p<end&&isspace((unsigned char)*p))++p;
    if(p==end)break;
    if(*p!='='){if(!n)++p;continue;}++p;while(p<end&&isspace((unsigned char)*p))++p;
    char quote=(p<end&&(*p=='"'||*p=='\''))?*p++:0;const char*v=p;
    while(p<end&&(quote?*p!=quote:!isspace((unsigned char)*p)))++p;
    if(n==4&&!strncasecmp(k,"href",4)&&(size_t)(p-v)<cap){size_t j=0;while(v<p){char c=*v;if(c=='&'){auto*next=entity(v,c);if(next<=p)v=next;else ++v;}else ++v;append(out,cap,j,c);}return j>0;}
    if(quote&&p<end)++p;
  }return false;
}
// Script and style are raw text: '<', '>', quotes and pseudo-tags inside
// them must not be parsed as HTML. Find their matching closing tag directly.
static const char* skipHidden(const char*p,const char*tag){
  const size_t len=strlen(tag);
  while((p=strchr(p,'<'))!=nullptr){
    ++p;
    if(*p=='/'&&!strncasecmp(p+1,tag,len)){
      const char*tail=p+1+len;
      if(*tail=='>'||isspace((unsigned char)*tail)){
        const char*end=strchr(tail,'>');if(end)return end+1;
        break;
      }
    }
  }
  return nullptr;
}
static void renderHtml(const char *src,const char*base){
  netResult().text[0]=0;netResult().linkCount=0;size_t n=0;const char*p=src;
  while(*p&&n+1<sizeof(netResult().text)){
    if(*p=='<'){
      if(!strncmp(p,"<!--",4)){const char*end=strstr(p+4,"-->");if(!end)break;p=end+3;continue;}
      const char*a=p+1;bool closing=*a=='/';if(closing)++a;
      if(!isalpha((unsigned char)*a)&&*a!='!'){append(netResult().text,sizeof(netResult().text),n,*p++);continue;}
      const char*end=a;char q=0;while(*end){if(q){if(*end==q)q=0;}else if(*end=='\''||*end=='"')q=*end;else if(*end=='>')break;++end;}
      if(!*end)break;char tag[16]={};size_t k=0;const char*t=a;while(t<end&&isalnum((unsigned char)*t)){if(k+1<sizeof(tag))tag[k++]=tolower((unsigned char)*t);++t;}
      if(!closing&&(!strcmp(tag,"script")||!strcmp(tag,"style")||!strcmp(tag,"svg")||!strcmp(tag,"template"))){
        const char*after=skipHidden(end+1,tag);
        if(!after)break; // incomplete hidden content: never render script/style
        p=after;continue;
      }
      // A text-only browser should show useful <noscript> fallback content.
      if(!strcmp(tag,"br")||!strcmp(tag,"p")||!strcmp(tag,"div")||!strcmp(tag,"li")||!strcmp(tag,"tr")||!strcmp(tag,"title")||(tag[0]=='h'&&isdigit((unsigned char)tag[1])))textBreak(netResult().text,sizeof(netResult().text),n);
      if(!closing&&!strcmp(tag,"a")&&netResult().linkCount<10){
        char href[512]={};Link&l=netResult().links[netResult().linkCount];
        if(hrefAttr(t,end,href,sizeof(href))&&resolve(base,href,l.url,sizeof(l.url))){
          char mark[12];snprintf(mark,sizeof(mark),"[%u] ",netResult().linkCount+1);
          copy(l.title,sizeof(l.title),href);for(const char*c=mark;*c;++c)append(netResult().text,sizeof(netResult().text),n,*c);++netResult().linkCount;
        }
      }
      p=end+1;continue;
    }
    unsigned char c=*p;if(c=='&'){char decoded='&';p=entity(p,decoded);c=decoded;}else ++p;
    if(isspace(c)){if(n&&netResult().text[n-1]!=' '&&netResult().text[n-1]!='\n')append(netResult().text,sizeof(netResult().text),n,' ');}
    else if(c>=32&&c!=127)append(netResult().text,sizeof(netResult().text),n,c<128?(char)c:'?');
  }
  if(*p)netResult().truncated=true;
  if(!n)copy(netResult().text,sizeof(netResult().text),"No displayable text. This site may require JavaScript.");
}
static bool web(){
  if(!http(request.url,netResult().finalUrl,sizeof(netResult().finalUrl)))return false;
  const bool sourceLimited=netResult().truncated;
  const size_t downloaded=strlen(raw);
  renderHtml(raw,netResult().finalUrl);
  if(sourceLimited)snprintf(netResult().status,sizeof(netResult().status),
    "Page source limit (%lu KiB). Showing available text.",(unsigned long)((rawCapacity-1)/1024));
  else if(netResult().truncated)copy(netResult().status,sizeof(netResult().status),"Text preview limit reached. Page source downloaded.");
  else copy(netResult().status,sizeof(netResult().status),"Page loaded. Text and links only.");
  Serial.printf("[CroS Web] HTML=%lu bytes; text=%lu bytes; source limited=%s\n",
    (unsigned long)downloaded,(unsigned long)strlen(netResult().text),sourceLimited?"yes":"no");
  return true;
}

// Small bounded JSON reader for Open-Meteo's documented response fields.
namespace json {
static const char* ws(const char*p){while(p&&isspace((unsigned char)*p))++p;return p;}
static const char* strEnd(const char*p){if(!p||*p!='"')return nullptr;for(++p;*p;++p){if(*p=='"')return p+1;if(*p=='\\'&&p[1])++p;}return nullptr;}
static const char* skip(const char*p,unsigned depth=0){
  p=ws(p);if(!p||!*p||depth>16)return nullptr;
  if(*p=='"')return strEnd(p);
  if(*p=='{'||*p=='['){bool obj=*p=='{';char close=obj?'}':']';p=ws(p+1);if(*p==close)return p+1;
    for(;;){if(obj){p=ws(strEnd(p));if(!p||*p!=':')return nullptr;++p;}
      p=ws(skip(p,depth+1));if(!p)return nullptr;if(*p==close)return p+1;if(*p!=',')return nullptr;p=ws(p+1);}
  }
  const char*q=p;while(*q&&*q!=','&&*q!=']'&&*q!='}'&&!isspace((unsigned char)*q))++q;return q>p?q:nullptr;
}
static const char* key(const char*p,const char*k){
  p=ws(p);if(!p||*p!='{')return nullptr;p=ws(p+1);
  while(*p&&*p!='}'){const char*end=strEnd(p);if(!end)return nullptr;bool match=(size_t)(end-p)==strlen(k)+2&&!memcmp(p+1,k,strlen(k));p=ws(end);if(*p!=':')return nullptr;p=ws(p+1);if(match)return p;
    p=ws(skip(p));if(!p||*p!=',')break;p=ws(p+1);}
  return nullptr;
}
static const char* at(const char*p,unsigned i){p=ws(p);if(!p||*p!='[')return nullptr;p=ws(p+1);if(*p==']')return nullptr;while(i--){p=ws(skip(p));if(!p||*p!=',')return nullptr;p=ws(p+1);}return p;}
static bool number(const char*p,float&n){p=ws(p);if(!p)return false;char*e;float v=strtof(p,&e);if(e==p||!isfinite(v))return false;n=v;return true;}
static bool string(const char*p,char*dst,size_t cap){
  p=ws(p);const char*end=strEnd(p);if(!end||!cap)return false;size_t n=0;dst[0]=0;
  for(++p;p<end-1;++p){char c=*p;if(c=='\\'&&p+1<end-1){c=*++p;if(c=='u'&&p+4<end-1){p+=4;c='?';}else if(c=='n'||c=='r'||c=='t')c=' ';}append(dst,cap,n,c);}
  return true;
}
}
static bool dateParts(const char*s,int&y,int&m,int&d){
  if(!s||strlen(s)!=10||s[4]!='-'||s[7]!='-')return false;
  for(unsigned i=0;i<10;++i)if(i!=4&&i!=7&&!isdigit((unsigned char)s[i]))return false;
  y=(s[0]-'0')*1000+(s[1]-'0')*100+(s[2]-'0')*10+s[3]-'0';
  m=(s[5]-'0')*10+s[6]-'0';d=(s[8]-'0')*10+s[9]-'0';
  static const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
  if(y<1900||y>2200||m<1||m>12)return false;
  int n=days[m-1]+(m==2&&y%4==0&&(y%100!=0||y%400==0));return d>=1&&d<=n;
}
static int weatherCode(float code){return code>=0&&code<=99&&floorf(code)==code?(int)code:-1;}
static bool weather(){
  char encoded[220]={};size_t n=0;for(const unsigned char*p=(const unsigned char*)request.city;*p;++p){
    if(isalnum(*p)||*p=='-'||*p=='_'){append(encoded,sizeof(encoded),n,*p);}
    else{char x[4];snprintf(x,sizeof(x),"%%%02X",(unsigned)*p);for(const char*c=x;*c;++c)append(encoded,sizeof(encoded),n,*c);}
  }
  char url[512],final[512],name[70],country[46];
  snprintf(url,sizeof(url),"https://geocoding-api.open-meteo.com/v1/search?name=%s&count=1&language=en&format=json",encoded);
  if(!http(url,final,sizeof(final)))return false;
  const char*entry=json::at(json::key(raw,"results"),0);float lat,lon;
  if(!entry||!json::number(json::key(entry,"latitude"),lat)||!json::number(json::key(entry,"longitude"),lon)||fabs(lat)>90||fabs(lon)>180||
     !json::string(json::key(entry,"name"),name,sizeof(name)))return fail("No matching town or city found.");
  country[0]=0;json::string(json::key(entry,"country"),country,sizeof(country));
  snprintf(netResult().place,sizeof(netResult().place),"%s%s%s",name,*country?", ":"",country);
  snprintf(url,sizeof(url),"https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m,apparent_temperature&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max&timezone=auto&temperature_unit=celsius&wind_speed_unit=kmh&forecast_days=%u",lat,lon,WEATHER_DAYS);
  if(!http(url,final,sizeof(final)))return false;
  const char*c=json::key(raw,"current"),*d=json::key(raw,"daily");float code;
  if(!json::number(json::key(c,"temperature_2m"),netResult().temperature)||!json::number(json::key(c,"relative_humidity_2m"),netResult().humidity)||
     !json::number(json::key(c,"wind_speed_10m"),netResult().wind)||!json::number(json::key(c,"weather_code"),code)||
     !json::string(json::key(c,"time"),netResult().observed,sizeof(netResult().observed)))return fail("Weather response is incomplete.");
  if(netResult().temperature < -100 || netResult().temperature > 100 || netResult().humidity < 0 || netResult().humidity > 100 || netResult().wind < 0 || netResult().wind > 500)return fail("Invalid current weather values.");
  netResult().code=weatherCode(code);
  // Optional metrics may be null for some locations/models; never display a false zero.
  netResult().feelsLike=NAN;netResult().precipChance=NAN;float optional=0;
  if(json::number(json::key(c,"apparent_temperature"),optional)&&optional>=-100&&optional<=100)netResult().feelsLike=optional;
  if(json::number(json::at(json::key(d,"precipitation_probability_max"),0),optional)&&optional>=0&&optional<=100)netResult().precipChance=optional;
  for(unsigned i=0;i<WEATHER_DAYS;++i){
    if(!json::string(json::at(json::key(d,"time"),i),netResult().day[i],sizeof(netResult().day[i]))||
       !json::number(json::at(json::key(d,"temperature_2m_max"),i),netResult().hi[i])||
       !json::number(json::at(json::key(d,"temperature_2m_min"),i),netResult().lo[i])||
       !json::number(json::at(json::key(d,"weather_code"),i),code))return fail("Daily forecast is incomplete.");
    int y,m,day;if(!dateParts(netResult().day[i],y,m,day)||netResult().lo[i]>netResult().hi[i]||netResult().lo[i]<-100||netResult().hi[i]>100)return fail("Invalid daily forecast values.");
    netResult().codes[i]=weatherCode(code);
  }
  copy(netResult().status,sizeof(netResult().status),"Open-Meteo | model-based forecast, local forecast time.");return true;
}

// Secure IMAP (993, EXAMINE / PEEK) and SMTP submission (465, AUTH LOGIN).
static bool quoted(const char*src,char*out,size_t cap){
  if(!ascii(src,128,true))return false;size_t n=0;out[0]=0;append(out,cap,n,'"');
  while(*src){if(n+3>=cap)return false;if(*src=='"'||*src=='\\')append(out,cap,n,'\\');append(out,cap,n,*src++);}
  append(out,cap,n,'"');return true;
}
static bool taggedOK(const char*line,const char*tag){
  size_t n=strlen(tag);return !strncmp(line,tag,n)&&line[n]==' '&&!strncasecmp(line+n+1,"OK",2)&&(line[n+3]==' '||!line[n+3]);
}
static bool imapCommand(Socket&s,const char*tag,const char*cmd,unsigned *exists=nullptr,uint32_t *validity=nullptr,
                        uint32_t *uid=nullptr,char *literal=nullptr,size_t literalCap=0){
  if(!s.send(tag)||!s.send(" ")||!s.send(cmd)||!s.send("\r\n"))return false;
  if(literal&&literalCap)literal[0]=0;
  auto &line=netResult().scratch.line;unsigned loops=0;bool gotLiteral=false;
  while(!expired()&&loops++<160&&s.line(line,sizeof(line))){
    if(!strncmp(line,tag,strlen(tag))&&line[strlen(tag)]==' ')return taggedOK(line,tag);
    if(!strncmp(line,"* BYE",5))return false;
    if(exists&&line[0]=='*'&&line[1]==' '){char*end;unsigned long v=strtoul(line+2,&end,10);if(!strcmp(end," EXISTS"))*exists=(unsigned)v;}
    if(validity){const char *v=strstr(line,"[UIDVALIDITY ");if(v)*validity=(uint32_t)strtoul(v+13,nullptr,10);}
    if(uid){const char *v=strstr(line,"UID ");if(v)*uid=(uint32_t)strtoul(v+4,nullptr,10);}
    // IMAP literals terminate a response line as {octets}; consume exactly that many.
    const char *b=strrchr(line,'{');size_t len=strlen(line);
    if(b&&len&&line[len-1]=='}'){
      char*end;unsigned long sz=strtoul(b+1,&end,10);
      if(end==b+1||(*end!='}'&&*end!='+')||sz>32768)return false;
      size_t n=0;
      for(unsigned long i=0;i<sz;++i){int ch=s.byte();if(ch<0)return false;
        if(!gotLiteral&&literal&&literalCap&&n+1<literalCap){if(ch=='\r')continue;literal[n++]=(ch==10||ch==9||(ch>=32&&ch<=126))?(char)ch:'?';}}
      if(!gotLiteral&&literal&&literalCap){literal[n]=0;if(sz>=literalCap)netResult().truncated=true;}
      gotLiteral=true;
    }
  }
  return false;
}
static bool imapLogin(Socket&s,unsigned&exists,uint32_t&validity){
  if(!hostOK(request.imap)||!ascii(request.user,128,true)||!ascii(request.password,128,true))return fail("Enter IMAP hostname, account and app password.");
  if(!s.open(request.imap,993,true)){if(!netResult().status[0])fail("IMAP TLS connection failed. Check server, clock and certificate.");return false;}
  Scratch &work=netResult().scratch;
  auto &line=work.greeting;if(!s.line(line,sizeof(line))||strncmp(line,"* OK",4))return fail("IMAP server greeting failed.");
  auto &user=work.user;auto &pass=work.password;auto &cmd=work.command;
  bool ok=quoted(request.user,user,sizeof(user))&&quoted(request.password,pass,sizeof(pass));
  snprintf(cmd,sizeof(cmd),"LOGIN %s %s",ok?user:"",ok?pass:"");
  ok=ok&&imapCommand(s,"A1",cmd);wipe(pass,sizeof(pass));wipe(user,sizeof(user));wipe(cmd,sizeof(cmd));
  if(!ok)return fail("IMAP login failed. Check app password / server authentication.");
  if(!imapCommand(s,"A2","EXAMINE INBOX",&exists,&validity))return fail("Could not open Inbox read-only.");
  if(!validity)return fail("IMAP server did not return UIDVALIDITY.");
  return true;
}
static void header(const char*data,const char*key,char*out,size_t cap){
  size_t kn=strlen(key);out[0]=0;
  for(const char*p=data;*p;){
    const char *end=strchr(p,'\n');if(!end)end=p+strlen(p);
    if((size_t)(end-p)>kn&&!strncasecmp(p,key,kn)&&p[kn]==':'){
      p+=kn+1;while(*p==' '||*p=='\t')++p;
      size_t n=0;while(p<end)append(out,cap,n,*p++);
      while(*end=='\n'&&(end[1]==' '||end[1]=='\t')){
        p=end+1;while(*p==' '||*p=='\t')++p;end=strchr(p,'\n');if(!end)end=p+strlen(p);
        append(out,cap,n,' ');while(p<end)append(out,cap,n,*p++);
      }return;
    }
    p=*end?end+1:end;
  }
}
static bool inbox(){
  Socket s;unsigned count=0;uint32_t validity=0;if(!imapLogin(s,count,validity))return false;
  netResult().validity=validity;netResult().mailCount=0;
  for(unsigned i=0;i<6&&i<count;++i){
    char cmd[100],tag[12];snprintf(tag,sizeof(tag),"A%u",i+3);
    snprintf(cmd,sizeof(cmd),"FETCH %u (UID BODY.PEEK[HEADER.FIELDS (FROM SUBJECT DATE)])",count-i);
    MailItem&item=netResult().messages[netResult().mailCount];item.uid=0;raw[0]=0;
    if(!imapCommand(s,tag,cmd,nullptr,nullptr,&item.uid,raw,4096))return fail("Could not fetch Inbox headers.");
    if(!item.uid)continue;header(raw,"Subject",item.title,sizeof(item.title));header(raw,"From",item.from,sizeof(item.from));header(raw,"Date",item.date,sizeof(item.date));
    if(!item.title[0])copy(item.title,sizeof(item.title),"(No subject)");++netResult().mailCount;
  }
  copy(netResult().status,sizeof(netResult().status),netResult().mailCount?"Latest messages (read-only). Tap a message to preview.":"Inbox is empty.");
  return true;
}
static bool readMail(){
  Socket s;unsigned count=0;uint32_t validity=0;if(!imapLogin(s,count,validity))return false;
  if(!request.uid||request.validity!=validity)return fail("Inbox changed. Refresh before opening this message.");
  char cmd[100];uint32_t uid=0;
  snprintf(cmd,sizeof(cmd),"UID FETCH %lu (UID BODY.PEEK[TEXT]<0.4096>)",(unsigned long)request.uid);
  if(!imapCommand(s,"A3",cmd,nullptr,nullptr,&uid,netResult().text,sizeof(netResult().text))||uid!=request.uid)return fail("Message is unavailable. Refresh Inbox.");
  copy(netResult().status,sizeof(netResult().status),"First 4096 bytes of message body; MIME/attachments not decoded.");
  if(!netResult().text[0])copy(netResult().text,sizeof(netResult().text),"(Empty body)");
  return true;
}
static bool smtpReply(Socket&s,int expected){
  auto &line=netResult().scratch.line;for(unsigned i=0;i<40;++i){if(!s.line(line,sizeof(line))||strlen(line)<4||atoi(line)!=expected)return false;
    if(line[3]==' ')return true;if(line[3]!='-')return false;}
  return false;
}
static size_t base64(const uint8_t*data,size_t len,char*out,size_t cap){
  static const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  size_t n=0;if(cap<((len+2)/3)*4+1)return 0;
  for(size_t i=0;i<len;i+=3){uint32_t v=(uint32_t)data[i]<<16;if(i+1<len)v|=(uint32_t)data[i+1]<<8;if(i+2<len)v|=data[i+2];
    out[n++]=alphabet[(v>>18)&63];out[n++]=alphabet[(v>>12)&63];out[n++]=i+1<len?alphabet[(v>>6)&63]:'=';out[n++]=i+2<len?alphabet[v&63]:'=';}
  out[n]=0;return n;
}
static bool sendAuth(Socket&s,const char*value){
  char b[180];size_t n=base64((const uint8_t*)value,strlen(value),b,sizeof(b));
  bool ok=n&&s.send(b)&&s.send("\r\n");wipe(b,sizeof(b));return ok;
}
static bool smtp(){
  if(!hostOK(request.smtp)||!addressOK(request.user)||!addressOK(request.to)||!ascii(request.subject,128,true)||
     !ascii(request.password,128,true)||!*request.body)return fail("Enter SMTP server, valid email addresses, ASCII subject and app password.");
  Socket s;if(!s.open(request.smtp,465,true)){if(!netResult().status[0])fail("SMTP TLS connection failed. Check server, clock and certificate.");return false;}
  if(!smtpReply(s,220)||!s.send("EHLO crowpanel.local\r\n")||!smtpReply(s,250))return fail("SMTP greeting failed.");
  if(!s.send("AUTH LOGIN\r\n")||!smtpReply(s,334)||!sendAuth(s,request.user)||!smtpReply(s,334)||!sendAuth(s,request.password)||!smtpReply(s,235))
    return fail("SMTP AUTH LOGIN failed. Check app password / server authentication.");
  char line[320];snprintf(line,sizeof(line),"MAIL FROM:<%s>\r\n",request.user);
  if(!s.send(line)||!smtpReply(s,250))return fail("SMTP rejected sender.");
  snprintf(line,sizeof(line),"RCPT TO:<%s>\r\n",request.to);
  if(!s.send(line)||!smtpReply(s,250))return fail("SMTP rejected recipient.");
  if(!s.send("DATA\r\n")||!smtpReply(s,354))return fail("SMTP DATA rejected.");
  // Generate standards-compliant ASCII headers, encode UTF-8 body with base64 (no dot-stuffing needed).
  time_t now=time(nullptr);struct tm t{};gmtime_r(&now,&t);char date[48];strftime(date,sizeof(date),"%a, %d %b %Y %H:%M:%S +0000",&t);
  snprintf(line,sizeof(line),"From: <%s>\r\n",request.user);if(!s.send(line))return fail("SMTP interrupted.");
  snprintf(line,sizeof(line),"To: <%s>\r\n",request.to);if(!s.send(line))return fail("SMTP interrupted.");
  snprintf(line,sizeof(line),"Subject: %s\r\nDate: %s\r\n",request.subject,date);if(!s.send(line)||
     !s.send("MIME-Version: 1.0\r\nContent-Type: text/plain; charset=UTF-8\r\nContent-Transfer-Encoding: base64\r\n\r\n"))return fail("SMTP interrupted.");
  // Normalize line endings before encoding in 57-byte chunks (76 base64 chars).
  // The raw PSRAM workspace is unused by SMTP; reuse it as bounded body scratch.
  char *normalized=raw;static constexpr size_t NORMALIZED_CAP=3072;size_t n=0;
  for(const char*p=request.body;*p&&n+2<NORMALIZED_CAP;++p){if(*p=='\r'){if(p[1]=='\n')++p;normalized[n++]='\r';normalized[n++]='\n';}else if(*p=='\n'){normalized[n++]='\r';normalized[n++]='\n';}else normalized[n++]=*p;}
  bool wrote=true;for(size_t i=0;i<n&&wrote;i+=57){char b[77];size_t k=n-i<57?n-i:57;base64((const uint8_t*)normalized+i,k,b,sizeof(b));
    wrote=s.send(b)&&s.send("\r\n");wipe(b,sizeof(b));}
  wipe(normalized,NORMALIZED_CAP);
  if(!wrote)return fail("SMTP interrupted before completion.");
  if(!s.send(".\r\n")||!smtpReply(s,250))return fail("SMTP acceptance not confirmed. Check Sent/server before retrying.");
  // A positive reply means accepted by server, not necessarily delivered.
  copy(netResult().status,sizeof(netResult().status),"Message accepted by SMTP server (delivery not confirmed).");return true;
}
static void run(){
  crowTlsMemory::beginJob();
  memset(&netResult(),0,sizeof(netResult()));netResult().job=request.job;netResult().token=request.token;startAt=millis();
  if(cancelled.load())fail("Cancelled.");
  else if(WiFi.status()!=WL_CONNECTED)fail("Connect Wi-Fi first.");
  // Check actual internal heap headroom only when opening a TLS socket.
  else switch(request.job){
    case Job::Web: netResult().ok=web();break;
    case Job::Weather: netResult().ok=weather();break;
    case Job::Inbox: netResult().ok=inbox();break;
    case Job::ReadMail: netResult().ok=readMail();break;
    case Job::SendMail: netResult().ok=smtp();break;
  }
  // A cancelled send can have reached the server; don't report definite failure.
  if(cancelled.load()&&!netResult().ok)fail(request.job==Job::SendMail?"Cancelled; check server before retrying.":"Cancelled.");
  wipe(&request,sizeof(request));wipe(raw,rawCapacity);wipe(&netResult().scratch,sizeof(Scratch));
#if defined(INCLUDE_uxTaskGetStackHighWaterMark) && INCLUDE_uxTaskGetStackHighWaterMark
  Serial.printf("[CroS Net] worker stack high-water: %u bytes\n",(unsigned)uxTaskGetStackHighWaterMark(nullptr));
#endif
  crowTlsMemory::endJob();
  traceHeap("Job finished");phase.store(Phase::Done);
}
static void task(void*){run();vTaskDelete(nullptr);}
static bool submit(const Request &r){
  if(busy())return false;
  workspaceAllocationFailed=false;
  if(!allocateWorkspace(r.job))return false;
  request=r;cancelled.store(false);phase.store(Phase::Running);
  traceHeap("Before worker");
  if(xTaskCreate(task,"crow-netapps",NET_STACK,nullptr,1,nullptr)!=pdPASS){traceHeap("Worker allocation failed");wipe(&request,sizeof(request));releaseWorkspace();phase.store(Phase::Idle);return false;}
  return true;
}
static void cancel(uint32_t token){
  // Called only by GUI task. The worker never reads or changes this UI-owned token.
  if(phase.load()==Phase::Running&&token)cancelled.store(true);
}
} // namespace crowSuiteNet
