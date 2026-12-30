#pragma once
// One audio task owns I2S, MP3 decoder, and network stream. Plain direct HTTP MP3 only.
#if CROWPLAYER_MP3
#include <HTTPClient.h>
#include <WiFiClient.h>
#include <AudioFileSourceBuffer.h>
#endif
namespace crowRadio {
static constexpr size_t URL_SIZE=384;
enum class State:uint8_t {Idle,Connecting,Playing,Stopped,Error};
static std::atomic<State> state{State::Idle};
static std::atomic<bool> startRequested{false},stopRequested{false};
static char requestedUrl[URL_SIZE]={}; // UI writes only before publishing startRequested
static std::atomic<unsigned> seconds{0};
static uint32_t startedAt=0;
static char detail[100]={}; // worker writes before publishing state; UI reads only terminal states
static bool validUrl(const char *url){
  if(!url||strncmp(url,"http://",7)||!url[7]||strlen(url)>=URL_SIZE)return false;
  const char *host=url+7;const char *slash=strchr(host,'/');
  for(const char *p=host;*p;++p)if((unsigned char)*p<=32||(unsigned char)*p>=127||*p=='#'||*p=='\\')return false;
  for(const char *p=host;*p&&p!=slash;++p)if(*p=='@'||*p=='?'||*p=='&')return false;
  return *host!='/';
}
#if CROWPLAYER_MP3
class StreamSource:public AudioFileSource{
  WiFiClient client;HTTPClient http;bool opened=false;uint32_t pos=0;
public:
  ~StreamSource() override{close();}
  bool open(const char *url)override{
    close();pos=0;if(!validUrl(url)||WiFi.status()!=WL_CONNECTED)return false;
    if(!http.begin(client,url))return false;
    http.setConnectTimeout(4000);http.setTimeout(4000);http.useHTTP10(true);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    const char *headers[]={"Content-Type","Transfer-Encoding","icy-metaint"};
    http.collectHeaders(headers,3);http.addHeader("Icy-MetaData","0");
    int code=http.GET();
    // Reject playlists, redirects, chunked responses, and unexpected ICY metadata.
    String type=http.header("Content-Type"),transfer=http.header("Transfer-Encoding"),meta=http.header("icy-metaint");
    opened=code==200 && (type.indexOf("audio/mpeg")>=0||type.indexOf("audio/mp3")>=0||
      type.indexOf("application/octet-stream")>=0||!type.length()) &&
      transfer.indexOf("chunked")<0 && meta.toInt()==0;
    if(!opened)close();return opened;
  }
  uint32_t getSize()override{return 0;}
  uint32_t getPos()override{return pos;}
  bool isOpen()override{return opened;}
  bool close()override{http.end();client.stop();opened=false;return true;}
  bool seek(int32_t,int)override{return false;}
  uint32_t pull(void *data,uint32_t len,bool wait){
    if(!opened||stopRequested.load()||!len)return 0;
    auto *s=http.getStreamPtr();if(!s)return 0;
    uint32_t start=millis();
    while(wait&&s->available()==0&&http.connected()&&!stopRequested.load()&&(uint32_t)(millis()-start)<2000)vTaskDelay(1);
    if(stopRequested.load())return 0;
    int avail=s->available();if(avail<=0)return 0;
    if(len>(uint32_t)avail)len=avail;
    int n=s->read((uint8_t*)data,len);if(n<0)n=0;pos+=(unsigned)n;return n;
  }
  uint32_t read(void *d,uint32_t n)override{return pull(d,n,true);}
  uint32_t readNonBlock(void *d,uint32_t n)override{return pull(d,n,false);}
};
static StreamSource *source=nullptr;
static AudioFileSourceBuffer *buffer=nullptr;
static AudioGeneratorMP3 *decoder=nullptr;
static void *bufferMemory=nullptr;
static crowPlayer::SharedOutput sink;
static bool decoderBegun=false;
static void cleanup(){
  if(decoder){if(decoderBegun)decoder->stop();delete decoder;decoder=nullptr;}
  decoderBegun=false;
  if(buffer){delete buffer;buffer=nullptr;}
  if(source){source->close();delete source;source=nullptr;}
  if(bufferMemory){free(bufferMemory);bufferMemory=nullptr;}
  crowPlayer::stopStream(false);
}
static void done(State s,const char *why){
  cleanup();if(crowPlayer::streamFault){crowSound::driver.store(crowSound::Driver::Failed);s=State::Error;why="I2S audio error; restart to retry.";}
  snprintf(detail,sizeof(detail),"%s",why);
  state.store(s);stopRequested.store(false);crowSound::radioActive.store(false);
}
static void begin(){
  state.store(State::Connecting);seconds.store(0);
  crowPlayer::playedUs=0;crowPlayer::resetMeters();
  source=new(std::nothrow) StreamSource();
  if(!source||!source->open(requestedUrl)){done(stopRequested.load()?State::Stopped:State::Error,"Cannot open direct HTTP MP3 stream.");return;}
  if(stopRequested.load()){done(State::Stopped,"Stopped.");return;}
  bufferMemory=heap_caps_malloc(32768,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!bufferMemory){done(State::Error,"No radio buffer memory.");return;}
  buffer=new(std::nothrow) AudioFileSourceBuffer(source,bufferMemory,32768);
  decoder=new(std::nothrow) AudioGeneratorMP3();
  if(!buffer||!decoder){done(State::Error,"Decoder memory unavailable.");return;}
  decoderBegun=true;
  if(!decoder->begin(buffer,&sink)){done(State::Error,"MP3 decoder could not start.");return;}
  startedAt=millis();state.store(State::Playing);
}
#endif
static void initEngine(){}
static bool start(const char *url){
#if CROWPLAYER_MP3
  if(!validUrl(url)||crowSound::radioActive.load()||crowSound::doomActive.load()||crowSound::recordingActive.load()||crowPlayer::running()||
     storage::musicLease.load()||crowSound::driver.load()!=crowSound::Driver::Ready)return false;
  storage::copy(requestedUrl,sizeof(requestedUrl),url);stopRequested.store(false);
  crowSound::radioActive.store(true);state.store(State::Connecting);startRequested.store(true);return true;
#else
  (void)url;return false;
#endif
}
static void stop(){if(crowSound::radioActive.load())stopRequested.store(true);}
static bool workerService(){
#if CROWPLAYER_MP3
  if(!crowSound::radioActive.load())return false;
  if(startRequested.exchange(false)){
    if(stopRequested.load())done(State::Stopped,"Stopped.");else begin();
  }
  if(stopRequested.load()){done(State::Stopped,"Stopped.");return true;}
  if(state.load()==State::Playing&&decoder){
    sink.yield=false;bool ok=decoder->loop();
    seconds.store((millis()-startedAt)/1000);
    if(stopRequested.load())done(State::Stopped,"Stopped.");
    else if(sink.failed||crowPlayer::streamFault)done(State::Error,"Audio output failed.");
    else if(!ok)done(State::Error,"Stream ended or decoder lost data.");
  }
  return true;
#else
  return false;
#endif
}
} // namespace crowRadio
