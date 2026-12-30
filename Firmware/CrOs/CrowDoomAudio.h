#pragma once
// Shared speaker SFX mixer. Include after the crowSound base and before its audioTask.
// No second I2S driver or audio task, no sample allocations, no music decoder.
#include <freertos/semphr.h>
#include "src/crowdoom/CrowDoomAudioBridge.h"

namespace crowDoomAudio {
static constexpr unsigned VOICES=16;
struct Voice { const uint8_t *data=nullptr;uint32_t length=0,pos=0,frac=0,step=0;int vol=0; };
static Voice voices[VOICES]{};
static SemaphoreHandle_t guard=nullptr;
static std::atomic<bool> requested{false},ready{false},paused{false},healthy{false};
static bool streamOn=false; // only the existing audio worker touches the driver
// Audio write-gap telemetry, measured on the audio task (not a confirmed underrun count).
static uint32_t lastWrittenAt=0,statsAt=0,maxWriteGap=0,longWriteGaps=0,writeBlocks=0;
static void resetWriteStats(){
  lastWrittenAt=statsAt=millis();maxWriteGap=longWriteGaps=writeBlocks=0;
}
static void noteWrite(){
  const uint32_t now=millis(),gap=now-lastWrittenAt;
  constexpr uint32_t cushion=crowSound::DMA_COUNT*crowSound::FRAMES*1000/crowSound::RATE;
  lastWrittenAt=now;
  if(gap>maxWriteGap)maxWriteGap=gap;
  if(gap>cushion)++longWriteGaps;
  ++writeBlocks;
  if(now-statsAt>=10000){
    Serial.printf("[CrowDoom] audio: %u blocks, worst gap %u ms, gaps >%u ms: %u\n",
         (unsigned)writeBlocks,(unsigned)maxWriteGap,(unsigned)cushion,(unsigned)longWriteGaps);
    statsAt=now;maxWriteGap=longWriteGaps=writeBlocks=0;
  }
}
static bool take(){return guard&&xSemaphoreTake(guard,portMAX_DELAY)==pdTRUE;}
static void give(){xSemaphoreGive(guard);}
static void clearLocked(){for(auto &v:voices)v=Voice{};}
static int gain(int v){return v<0?0:v>127?127:v;}
static bool claim(){
  if(crowSound::doomActive.load()||crowSound::radioActive.load()||storage::musicLease.load()||
      crowSound::driver.load()!=crowSound::Driver::Ready)return false;
  if(!guard)guard=xSemaphoreCreateMutex();
  if(!take())return false;
  clearLocked();paused.store(false);ready.store(false);healthy.store(true);requested.store(true);
  crowSound::doomActive.store(true);give();return true;
}
static void clear(){
  if(take()){clearLocked();give();}
}
// Game worker calls release BEFORE releasing the WAD. The mixer uses the
// same mutex whenever dereferencing borrowed WAD samples. I2S only sees pcm.
static void release(){
  if(take()){
    clearLocked();ready.store(false);requested.store(false);give();
  }else{ready.store(false);requested.store(false);}
}
static void pause(bool p){paused.store(p);}
static bool begin(){
  if(!requested.load()||!healthy.load())return false;
  ready.store(true);return true;
}
static bool startVoice(int c,const uint8_t *data,uint32_t len,uint32_t rate,int vol){
  if(c<0||c>=(int)VOICES||!data||!len||rate<4000||rate>48000||!take())return false;
  bool ok=requested.load()&&ready.load()&&healthy.load();
  if(ok){auto &v=voices[c];v=Voice{data,len,0,0,(rate<<16)/crowSound::RATE,gain(vol)};}
  give();return ok;
}
static void stopVoice(int c){if(c>=0&&c<(int)VOICES&&take()){voices[c]=Voice{};give();}}
static void updateVoice(int c,int vol){if(c>=0&&c<(int)VOICES&&take()){voices[c].vol=gain(vol);give();}}
static bool isPlaying(int c){
  if(c<0||c>=(int)VOICES||!take())return false;
  bool yes=healthy.load()&&voices[c].data&&voices[c].pos<voices[c].length;
  give();return yes;
}
static void mixBlock(){
  // The panel's single speaker uses a mono mix duplicated to both I2S slots.
  // The game engine already adjusts volume for distance.
  memset(crowSound::pcm,0,sizeof(crowSound::pcm));
  if(!take())return;
  if(!requested.load()||!ready.load()||paused.load()||!healthy.load()){give();return;}
  // Accumulate each active voice in one pass; don't scan 16 empty voices
  // for every sample while the display and audio compete for PSRAM bandwidth.
  // Small, bounded 640-byte scratch array on the existing audio worker stack.
  int32_t mono[crowSound::FRAMES]={};
  for(auto &v:voices){
    const uint8_t *sample=v.data;
    if(!sample||v.pos>=v.length)continue;
    uint32_t pos=v.pos,frac=v.frac;
    const uint32_t length=v.length,step=v.step;
    const int volume=v.vol;
    for(unsigned i=0;i<crowSound::FRAMES&&pos<length;++i){
      mono[i]+=((int)sample[pos]-128)*volume;
      frac+=step;pos+=frac>>16;frac&=0xffff;
    }
    v.pos=pos;v.frac=frac;
    if(pos>=length)v.data=nullptr;
  }
  give(); // PCM scratch is private, no further WAD reads outside the lock.
  const uint32_t master=crowSound::desired.load();
  const int gainMaster=crowSound::silent(master)?0:crowSound::volume(master);
  for(unsigned i=0;i<crowSound::FRAMES;++i){
    int32_t sum=mono[i]*gainMaster/100;
    if(sum>crowSound::MAX_PCM)sum=crowSound::MAX_PCM;
    if(sum<-crowSound::MAX_PCM)sum=-crowSound::MAX_PCM;
    crowSound::pcm[2*i]=crowSound::pcm[2*i+1]=(int16_t)sum;
  }
}
static bool stopOutput(){
  if(!streamOn)return true;
  crowSound::amplifier(false);
  const bool ok=i2s_channel_disable(crowSound::tx)==ESP_OK;
  streamOn=false;return ok;
}
static bool openOutput(){
  if(streamOn)return true;
  if(!crowSound::tx||crowSound::driver.load()!=crowSound::Driver::Ready)return false;
  i2s_std_clk_config_t clock=I2S_STD_CLK_DEFAULT_CONFIG(crowSound::RATE);
  if(i2s_channel_reconfig_std_clock(crowSound::tx,&clock)!=ESP_OK||
     i2s_channel_enable(crowSound::tx)!=ESP_OK)return false;
  streamOn=true;
  if(!crowSound::zeroBlocks(crowSound::DMA_COUNT+1)){stopOutput();return false;}
  crowSound::amplifier(true);
  if(!crowSound::zeroBlocks(2)){stopOutput();return false;}
  resetWriteStats();
  Serial.println("[CrowDoom] Sound effects using CroS shared speaker (16 kHz, 60 ms DMA queue).");
  return true;
}
static void failOutput(){
  stopOutput();healthy.store(false);clear();
  crowSound::driver.store(crowSound::Driver::Failed);
  Serial.println("[CrowDoom] Audio output failed; game continues silently.");
}
// Called only by the EXISTING audio task. Holds the audio claim until I2S
// is disabled, so Radio/Player cannot race the shutdown.
static bool service(){
  if(!crowSound::doomActive.load())return false;
  if(!requested.load()){
    if(!stopOutput())crowSound::driver.store(crowSound::Driver::Failed);
    healthy.store(false);crowSound::doomActive.store(false);return true;
  }
  if(!ready.load()||!healthy.load())return true;
  if(!openOutput()){failOutput();return true;}
  mixBlock();if(!crowSound::writeBlock())failOutput();else noteWrite();
  return true;
}
}
extern "C" int crowdoom_audio_begin(void){return crowDoomAudio::begin();}
extern "C" void crowdoom_audio_clear(void){crowDoomAudio::clear();}
extern "C" int crowdoom_audio_play(int c,const uint8_t*d,uint32_t n,uint32_t r,int v){return crowDoomAudio::startVoice(c,d,n,r,v);}
extern "C" void crowdoom_audio_stop(int c){crowDoomAudio::stopVoice(c);}
extern "C" void crowdoom_audio_volume(int c,int v){crowDoomAudio::updateVoice(c,v);}
extern "C" int crowdoom_audio_playing(int c){return crowDoomAudio::isPlaying(c);}
