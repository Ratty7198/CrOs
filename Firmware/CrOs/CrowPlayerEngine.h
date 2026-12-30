#pragma once
// CrowPlayer: single audio-worker ownership, no second I2S driver.
// WAV is native; optional ESP8266Audio MP3 decoder is routed to the same PCM sink.
#include <new>
#include <stdlib.h>
#include <stdint.h>
#include <esp_heap_caps.h>
#ifndef CROWPLAYER_MP3
#define CROWPLAYER_MP3 1 // Set to 0 above SoundControl.h in the sketch for WAV-only operation.
#endif
#if CROWPLAYER_MP3
#include <AudioGeneratorMP3.h>
#include <AudioFileSource.h>
#include <AudioOutput.h>
#endif

namespace crowPlayer {
static constexpr unsigned MAX_TRACKS=128,MAX_DEPTH=3,MAX_ENTRIES=4096;
enum class Mode:uint8_t{Idle,Scanning,Loading,Playing,Paused,Error};
enum class Action:uint8_t{Scan,Start,Pause,Resume,Stop,Next,Previous};
enum class Notice:uint8_t{Ready,Scanned,Limit,Empty,NoCard,Busy,Unsupported,FileError,AudioError,Stopped,Finished};
struct Command{Action action;int index;};
struct Track{char path[storage::PATH];};
static Track *tracks=nullptr; // PSRAM, worker writes only during scan; UI reads when published
static QueueHandle_t queue=nullptr;
static std::atomic<Mode> mode{Mode::Idle};
static std::atomic<Notice> notice{Notice::Ready};
static std::atomic<bool> pending{false},shuffle{false},repeat{false};
static std::atomic<int> current{-1};
static std::atomic<unsigned> count{0},levelL{0},levelR{0},progress{0},sampleRate{0},channelCount{0};
static std::atomic<uint32_t> elapsed{0},duration{0};
static uint32_t playlistRevision=UINT32_MAX; // UI only
static unsigned scanCount=0,visited=0;
static bool limited=false,scanError=false;
static FILE *wave=nullptr;
static uint32_t dataSize=0,dataRemaining=0,waveRate=0;
static uint16_t waveChannels=0,waveBits=0;
static uint8_t waveBytes[crowSound::FRAMES*4];
static bool streamOn=false,streamFault=false;
static unsigned activeRate=0;
static uint64_t playedUs=0;
static uint32_t lastMeter=0;
static unsigned peakL=0,peakR=0;
static uint32_t randomState=0x4c8d1237;
static bool isMP3(const char *p){const char *e=strrchr(p,'.');return e&&!strcasecmp(e,".mp3");}
static bool isWave(const char *p){const char *e=strrchr(p,'.');return e&&!strcasecmp(e,".wav");}
static bool accepted(const char *p){return isWave(p)||(CROWPLAYER_MP3&&isMP3(p));}
static const char *baseName(const char *p){const char *s=strrchr(p,'/');return s?s+1:p;}
static int compareTracks(const void *a,const void *b){
  return strcasecmp(static_cast<const Track*>(a)->path,static_cast<const Track*>(b)->path);
}
static void scanDir(const char *relative,unsigned depth){
  if(scanCount==MAX_TRACKS||visited>=MAX_ENTRIES){limited=true;return;}
  char full[storage::PATH+16];
  if(!storage::fullPath(full,sizeof(full),relative)){limited=true;return;}
  DIR *d=opendir(full);
  if(!d){scanError=true;return;}
  while(scanCount<MAX_TRACKS&&visited<MAX_ENTRIES){
    errno=0;
    dirent *entry=readdir(d);
    if(!entry){if(errno)scanError=true;break;}
    if(entry->d_name[0]=='.')continue;
    ++visited;
    char child[storage::PATH],physical[storage::PATH+16];
    if(!storage::childPath(child,sizeof(child),relative,entry->d_name)||
       !storage::fullPath(physical,sizeof(physical),child)){limited=true;continue;}
    struct stat info{};
    if(stat(physical,&info)!=0){scanError=true;continue;}
    if(S_ISDIR(info.st_mode)){if(depth<MAX_DEPTH)scanDir(child,depth+1);else limited=true;}
    else if(S_ISREG(info.st_mode)&&accepted(child)){
      storage::copy(tracks[scanCount++].path,sizeof(Track::path),child);
    }
    if((visited&31u)==0)vTaskDelay(1);
  }
  if(scanCount==MAX_TRACKS||visited>=MAX_ENTRIES)limited=true;
  closedir(d);
}
static void scan(){
  count.store(0);current.store(-1);elapsed.store(0);duration.store(0);progress.store(0);sampleRate.store(0);channelCount.store(0);
  if(!tracks)tracks=static_cast<Track*>(heap_caps_malloc(sizeof(Track)*MAX_TRACKS,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if(!tracks){notice.store(Notice::FileError);mode.store(Mode::Error);return;}
  scanCount=visited=0;limited=scanError=false;
  scanDir("/",0);
  qsort(tracks,scanCount,sizeof(Track),compareTracks);
  count.store(scanCount);if(scanCount)current.store(0);
  notice.store(limited?Notice::Limit:scanError?Notice::FileError:scanCount?Notice::Scanned:Notice::Empty);
  mode.store(scanError&&!scanCount?Mode::Error:Mode::Idle);
  Serial.printf("[CrowPlayer] Scan: %u files (MP3 %s).\n",scanCount,CROWPLAYER_MP3?"enabled":"disabled");
}
static uint16_t le16(const uint8_t *p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
static uint32_t le32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static bool validRate(unsigned rate){return rate>=8000&&rate<=48000;}
struct WaveInfo{uint32_t rate,bytes,offset;uint16_t channels,bits;};
static bool readWaveInfo(FILE *f,WaveInfo &out){
  // Validate the RIFF container, including odd chunk padding and file boundaries.
  uint8_t h[16];
  if(fseek(f,0,SEEK_END))return false;
  long size=ftell(f);
  if(size<44||fseek(f,0,SEEK_SET)||fread(h,1,12,f)!=12||memcmp(h,"RIFF",4)||memcmp(h+8,"WAVE",4))return false;
  uint64_t end=8ull+le32(h+4);
  if(end>(uint64_t)size||end<12)return false;
  bool fmt=false,haveData=false;out={};
  for(unsigned i=0;i<256;++i){
    long pos=ftell(f);
    if(pos<0||(uint64_t)pos+8>end||fread(h,1,8,f)!=8)break;
    uint32_t len=le32(h+4);
    uint64_t start=(uint64_t)pos+8,next=start+len+(len&1u);
    if(next>end)return false;
    if(!memcmp(h,"fmt ",4)&&!fmt){
      if(len<16||fread(h,1,16,f)!=16||le16(h)!=1)return false;
      out.channels=le16(h+2);out.rate=le32(h+4);out.bits=le16(h+14);
      if((out.channels!=1&&out.channels!=2)||(out.bits!=8&&out.bits!=16)||!validRate(out.rate))return false;
      unsigned align=out.channels*out.bits/8;
      if(le16(h+12)!=align||le32(h+8)!=out.rate*align)return false;
      fmt=true;
    } else if(!memcmp(h,"data",4)&&!haveData){
      out.offset=(uint32_t)start;out.bytes=len;haveData=true;
    }
    if(fmt&&haveData)break;
    if(next>0x7fffffffu||fseek(f,(long)next,SEEK_SET))return false;
  }
  if(!fmt||!haveData||!out.bytes||out.bytes%(out.channels*out.bits/8))return false;
  return !fseek(f,(long)out.offset,SEEK_SET);
}
static void resetMeters(){levelL.store(0);levelR.store(0);peakL=peakR=0;lastMeter=millis();}
static bool stopStream(bool drain){
  bool ok=true;
  if(streamOn){
    if(drain)ok=crowSound::zeroBlocks(crowSound::DMA_COUNT+1);
    crowSound::amplifier(false);
    if(i2s_channel_disable(crowSound::tx)!=ESP_OK)ok=false;
    streamOn=false;
  }
  if(!ok)streamFault=true;
  resetMeters();
  return ok;
}
static bool startStream(unsigned rate){
  if(streamOn&&activeRate==rate)return true;
  if(!validRate(rate)||!crowSound::tx||crowSound::driver.load()!=crowSound::Driver::Ready||!stopStream(true))return false;
  i2s_std_clk_config_t clock=I2S_STD_CLK_DEFAULT_CONFIG(rate);
  if(i2s_channel_reconfig_std_clock(crowSound::tx,&clock)!=ESP_OK||
     i2s_channel_enable(crowSound::tx)!=ESP_OK){streamFault=true;return false;}
  streamOn=true;activeRate=rate;
  if(!crowSound::zeroBlocks(crowSound::DMA_COUNT+1)){streamFault=true;stopStream(false);return false;}
  crowSound::amplifier(true);
  if(!crowSound::zeroBlocks(2)){streamFault=true;stopStream(false);return false;}
  if(!crowSound::radioActive.load())sampleRate.store(rate);return true;
}
// Scale the actual samples by the existing master volume. Measure real PCM peak levels.
static bool sendPCM(const int16_t *input,unsigned frames,unsigned rate){
  if(!frames||frames>crowSound::FRAMES||!startStream(rate))return false;
  uint32_t s=crowSound::desired.load();
  int gain=crowSound::silent(s)?0:crowSound::volume(s);
  for(unsigned i=0;i<frames;++i){
    int l=(int32_t)input[2*i]*gain/200,r=(int32_t)input[2*i+1]*gain/200;
    crowSound::pcm[2*i]=(int16_t)l;crowSound::pcm[2*i+1]=(int16_t)r;
    unsigned lp=(unsigned)abs(l),rp=(unsigned)abs(r);
    if(lp>peakL)peakL=lp;if(rp>peakR)peakR=rp;
  }
  for(unsigned i=frames*2;i<crowSound::FRAMES*2;++i)crowSound::pcm[i]=0;
  if(!crowSound::writeBlock()){streamFault=true;return false;}
  playedUs+=(uint64_t)frames*1000000u/rate;
  if(!crowSound::radioActive.load())elapsed.store((uint32_t)(playedUs/1000));
  if((uint32_t)(millis()-lastMeter)>=150){
    if(!crowSound::radioActive.load()){levelL.store(peakL*100/16384);levelR.store(peakR*100/16384);}
    peakL=peakR=0;lastMeter=millis();
  }
  return true;
}
static int16_t decoded[crowSound::FRAMES*2];
#if CROWPLAYER_MP3
// ESP8266Audio uses its decoder only; POSIX file adapter preserves the existing SDMMC mount.
class CardSource:public AudioFileSource{
  FILE *f=nullptr;uint32_t size=0;
public:
  bool failed=false;
  ~CardSource() override{close();}
  bool open(const char *p) override{
    close();failed=false;f=fopen(p,"rb");
    if(!f)return false;
    if(fseek(f,0,SEEK_END)){close();return false;}
    long n=ftell(f);if(n<=0||fseek(f,0,SEEK_SET)){close();return false;}
    size=(uint32_t)n;return true;
  }
  uint32_t read(void *p,uint32_t n)override{
    if(!f)return 0;
    size_t read=fread(p,1,n,f);if(ferror(f))failed=true;
    return (uint32_t)read;
  }
  bool seek(int32_t p,int origin)override{return f&&!fseek(f,p,origin);}
  bool close()override{if(f){fclose(f);f=nullptr;}return true;}
  bool isOpen()override{return f!=nullptr;}
  uint32_t getSize()override{return size;}
  uint32_t getPos()override{long pos=f?ftell(f):0;return pos<0?0:(uint32_t)pos;}
};
class SharedOutput:public AudioOutput{
public:
  unsigned rate=44100,channelsIn=2,used=0;bool yield=false,failed=false;
  bool begin()override{used=0;yield=failed=false;rate=44100;channelsIn=2;return true;}
  bool SetRate(int hz)override{
    if(!validRate(hz)){failed=true;return false;}
    if(rate!=(unsigned)hz&&used&&!flushBuffer())return false;
    rate=hz;return true;
  }
  bool SetChannels(int ch)override{if(ch!=1&&ch!=2){failed=true;return false;}channelsIn=ch;if(!crowSound::radioActive.load())channelCount.store(ch);return true;}
  bool flushBuffer(){
    if(!used)return true;
    if(!sendPCM(decoded,used,rate)){failed=true;return false;}
    used=0;return true;
  }
  bool ConsumeSample(int16_t s[2])override{
    if(yield||failed)return false; // decoder retries unconsumed sample next loop
    decoded[used*2]=s[0];decoded[used*2+1]=channelsIn==1?s[0]:s[1];++used;
    if(used==crowSound::FRAMES){flushBuffer();yield=true;}
    return true;
  }
  bool stop()override{return true;} // worker drains & closes shared I2S
};
static CardSource mp3Source;
static SharedOutput mp3Out;
static AudioGeneratorMP3 *mp3=nullptr;
#endif
static void closeTrack(bool drain){
#if CROWPLAYER_MP3
  if(mp3){
    if(drain&&!mp3Out.failed)mp3Out.flushBuffer();
    mp3->stop();delete mp3;mp3=nullptr;mp3Source.close();
  }
#endif
  if(wave){fclose(wave);wave=nullptr;}
  stopStream(drain);
}
static void finish(Notice reason,bool error=false,bool drain=false){
  closeTrack(drain);
  if(streamFault){crowSound::driver.store(crowSound::Driver::Failed);reason=Notice::AudioError;error=true;}
  notice.store(reason);mode.store(error?Mode::Error:Mode::Idle);
}
static bool openTrack(int index){
  closeTrack(false);
  if(streamFault){finish(Notice::AudioError,true);return false;}
  if(index<0||index>=(int)count.load()){finish(Notice::Empty,true);return false;}
  current.store(index);mode.store(Mode::Loading);
  playedUs=0;elapsed.store(0);duration.store(0);progress.store(0);sampleRate.store(0);channelCount.store(0);resetMeters();
  char physical[storage::PATH+16];
  const char *p=tracks[index].path;
  if(!storage::fullPath(physical,sizeof(physical),p)){finish(Notice::FileError,true);return false;}
  if(isWave(p)){
    wave=fopen(physical,"rb");
    WaveInfo info{};
    if(!wave||!readWaveInfo(wave,info)){finish(wave?Notice::Unsupported:Notice::FileError,true);return false;}
    dataRemaining=dataSize=info.bytes;waveRate=info.rate;waveChannels=info.channels;waveBits=info.bits;
    duration.store((uint32_t)((uint64_t)dataSize*1000/(waveRate*waveChannels*waveBits/8)));
    channelCount.store(waveChannels);sampleRate.store(waveRate);
  }
#if CROWPLAYER_MP3
  else if(isMP3(p)){
    if(!mp3Source.open(physical)){finish(Notice::FileError,true);return false;}
    mp3=new(std::nothrow) AudioGeneratorMP3();
    if(!mp3){mp3Source.close();finish(Notice::FileError,true);return false;}
    if(!mp3->begin(&mp3Source,&mp3Out)){
      // Source/output were passed to begin; stop safely frees decoder resources.
      finish(Notice::Unsupported,true);return false;
    }
  }
#endif
  else{finish(Notice::Unsupported,true);return false;}
  notice.store(Notice::Ready);mode.store(Mode::Playing);
  Serial.printf("[CrowPlayer] Playing %s\n",p);
  return true;
}
static int adjacent(int step,bool automatic){
  int n=(int)count.load(),i=current.load();
  if(n<=0)return -1;
  if(automatic&&repeat.load()&&i>=0)return i;
  if(shuffle.load()&&n>1&&step>0){
    randomState^=randomState<<13;randomState^=randomState>>17;randomState^=randomState<<5;
    return (i+1+(int)(randomState%(n-1)))%n;
  }
  if(automatic&&i+1>=n)return -1; // repeat repeats current track; otherwise stop at end
  return (i+n+step)%n;
}
static void trackEnded(){
  closeTrack(true);
  if(streamFault){finish(Notice::AudioError,true);return;}
  progress.store(100);
  int next=adjacent(1,true);
  if(next>=0)openTrack(next);
  else finish(Notice::Finished);
}
static void playBlock(){
  if(wave){
    unsigned align=waveChannels*waveBits/8;
    unsigned frames=dataRemaining/align;
    if(frames>crowSound::FRAMES)frames=crowSound::FRAMES;
    if(!frames){trackEnded();return;}
    unsigned bytes=frames*align;
    if(fread(waveBytes,1,bytes,wave)!=bytes){finish(Notice::FileError,true);return;}
    for(unsigned i=0;i<frames;++i){
      const uint8_t *p=waveBytes+i*align;
      int16_t a=waveBits==16?(int16_t)le16(p):(int16_t)(((int)p[0]-128)*256);
      const uint8_t *q=p+waveBits/8;
      int16_t b=waveChannels==1?a:waveBits==16?(int16_t)le16(q):(int16_t)(((int)q[0]-128)*256);
      decoded[2*i]=a;decoded[2*i+1]=b;
    }
    if(!sendPCM(decoded,frames,waveRate)){finish(Notice::AudioError,true);return;}
    dataRemaining-=bytes;
    progress.store((unsigned)((uint64_t)(dataSize-dataRemaining)*100/dataSize));
    if(!dataRemaining)trackEnded();
    return;
  }
#if CROWPLAYER_MP3
  if(mp3){
    mp3Out.yield=false;
    bool alive=mp3->loop();
    if(mp3Out.failed||streamFault){finish(Notice::AudioError,true);return;}
    if(mp3Source.failed){finish(Notice::FileError,true);return;}
    if(mp3Source.getSize()&&mp3Source.isOpen())progress.store((unsigned)((uint64_t)mp3Source.getPos()*100/mp3Source.getSize()));
    if(!alive){
      if(!playedUs&&!mp3Out.used){finish(Notice::Unsupported,true);return;}
      trackEnded();
    }
    return;
  }
#endif
  finish(Notice::FileError,true);
}
static void dispatch(Command c){
  switch(c.action){
    case Action::Scan: closeTrack(false);scan();break;
    case Action::Start: openTrack(c.index);break;
    case Action::Pause:
      if(mode.load()==Mode::Playing){if(stopStream(true))mode.store(Mode::Paused);else finish(Notice::AudioError,true);}
      break;
    case Action::Resume: if(mode.load()==Mode::Paused)mode.store(Mode::Playing);break;
    case Action::Stop: finish(Notice::Stopped);elapsed.store(0);progress.store(0);break;
    case Action::Next: {int n=adjacent(1,false);if(n>=0)openTrack(n);break;}
    case Action::Previous: {int n=adjacent(-1,false);if(n>=0)openTrack(n);break;}
  }
}
static void initEngine(){queue=xQueueCreate(1,sizeof(Command));}
static bool workerService(){
  if(!queue)return false;
  Command cmd{};
  if(xQueueReceive(queue,&cmd,0)==pdPASS){dispatch(cmd);pending.store(false);}
  if(mode.load()==Mode::Playing){playBlock();return true;}
  return storage::musicLease.load();
}
// The LVGL task is the sole issuer of commands and releaser of the SD lease.
// Once queued, the lease remains until the worker closes all handles and publishes idle/error.
static bool running(){Mode m=mode.load();return m==Mode::Playing||m==Mode::Paused||m==Mode::Scanning||m==Mode::Loading||pending.load();}
static void releaseLease(){
  if(!running())storage::musicLease.store(false);
}
static void checkRevision(){
  releaseLease();
  if(!running()&&!storage::musicLease.load()&&playlistRevision!=storage::musicRevision){
    count.store(0);current.store(-1);progress.store(0);elapsed.store(0);duration.store(0);
    sampleRate.store(0);channelCount.store(0);notice.store(Notice::Ready);mode.store(Mode::Idle);
    playlistRevision=storage::musicRevision;
  }
}
static bool issue(Action action,int index=-1){
  checkRevision();
  if(!queue||pending.load()||storage::busy||storage::appLease.load()||crowSound::radioActive.load()||crowSound::doomActive.load()||storage::prompt!=storage::Prompt::None||!storage::ui.mounted)return false;
  if(action==Action::Scan&&running())return false;
  if(action!=Action::Scan&&action!=Action::Stop&&crowSound::driver.load()!=crowSound::Driver::Ready)return false;
  if(action==Action::Start&&(index<0||index>=(int)count.load()))return false;
  if((action==Action::Next||action==Action::Previous)&&!count.load())return false;
  bool already=storage::musicLease.exchange(true);
  pending.store(true);
  Mode old=mode.load();
  if(action==Action::Scan)mode.store(Mode::Scanning);
  if(action==Action::Start)mode.store(Mode::Loading);
  Command cmd{action,index};
  if(xQueueSend(queue,&cmd,0)!=pdPASS){mode.store(old);pending.store(false);if(!already)storage::musicLease.store(false);return false;}
  return true;
}
} // namespace crowPlayer
