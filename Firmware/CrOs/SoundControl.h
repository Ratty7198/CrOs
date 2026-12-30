#pragma once
// CrowPanel Advanced V5.6: direct I2S audio for the V1.2/V1.3 speaker path.
// Speaker playback; separate on-demand PDM capture in CrowFieldData.h.
// I2S and NVS writes run in a dedicated worker, never in an LVGL callback.
#include <Arduino.h>
#include <Preferences.h>
#include <atomic>
#include <math.h>
#include <driver/gpio.h>
#include <driver/i2s_std.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include "SoundIcons.h"

#ifndef CROWPANEL_AUDIO_BCLK
  #ifdef AUDIO_GPIO_BCLK
    #define CROWPANEL_AUDIO_BCLK AUDIO_GPIO_BCLK
  #else
    #define CROWPANEL_AUDIO_BCLK 22
  #endif
#endif
#ifndef CROWPANEL_AUDIO_WS
  #ifdef AUDIO_GPIO_LRCLK
    #define CROWPANEL_AUDIO_WS AUDIO_GPIO_LRCLK
  #else
    #define CROWPANEL_AUDIO_WS 21
  #endif
#endif
#ifndef CROWPANEL_AUDIO_DOUT
  #ifdef AUDIO_GPIO_SDATA
    #define CROWPANEL_AUDIO_DOUT AUDIO_GPIO_SDATA
  #else
    #define CROWPANEL_AUDIO_DOUT 23
  #endif
#endif
#ifndef CROWPANEL_AUDIO_PA
  #ifdef AUDIO_GPIO_CTRL
    #define CROWPANEL_AUDIO_PA AUDIO_GPIO_CTRL
  #else
    #define CROWPANEL_AUDIO_PA 30
  #endif
#endif
#ifndef CROWPANEL_AUDIO_PA_ACTIVE_LEVEL
  #ifdef AUDIO_POWER_ENABLE
    #define CROWPANEL_AUDIO_PA_ACTIVE_LEVEL AUDIO_POWER_ENABLE
  #else
    // Elecrow's V1.2 Arduino audio example uses active LOW.
    #define CROWPANEL_AUDIO_PA_ACTIVE_LEVEL 0
  #endif
#endif

namespace crowSound {
static_assert(CROWPANEL_AUDIO_PA_ACTIVE_LEVEL==0||CROWPANEL_AUDIO_PA_ACTIVE_LEVEL==1,
              "Speaker enable level must be 0 or 1");
// 6 * 160 frames = about 60 ms of DMA audio at 16 kHz (was 40 ms).
// Keep the existing block size so Player, Radio and system effects are unchanged.
static constexpr uint32_t RATE=16000, FRAMES=160, DMA_COUNT=6;
#if defined(INCLUDE_vTaskPrioritySet) && INCLUDE_vTaskPrioritySet
static constexpr unsigned AUDIO_TASK_PRIORITY=1;
#else
// Fallback when dynamic priority changes were disabled in the SDK build.
static constexpr unsigned AUDIO_TASK_PRIORITY=2;
#endif
static constexpr int16_t MAX_PCM=16000; // deliberately below full-scale
static constexpr uint32_t VOL_MASK=0x7fu,MUTED=0x100u,STARTUP=0x200u,LORA_ALERT=0x400u;
static constexpr uint32_t SETTING_MASK=VOL_MASK|MUTED|STARTUP|LORA_ALERT;
static constexpr uint32_t DEFAULT_SOUND_SETTINGS=35; // alerts and startup are opt-in
static constexpr uint32_t SAVE_DELAY=1200, ALERT_INTERVAL=2500;
enum class Tone:uint8_t{Test,Startup,Message};
enum class Driver:uint8_t{Starting,Ready,Failed};
static std::atomic<uint32_t> desired{DEFAULT_SOUND_SETTINGS};
static std::atomic<Driver> driver{Driver::Starting};
static std::atomic<bool> radioActive{false},doomActive{false},recordingActive{false};
static std::atomic<bool> playing{false},saveFailed{false},prefsOK{false};
static std::atomic<uint32_t> persisted{DEFAULT_SOUND_SETTINGS};
static Preferences prefs;
static QueueHandle_t toneQueue=nullptr;
static i2s_chan_handle_t tx=nullptr; // worker-owned
static int16_t pcm[FRAMES*2];        // worker-owned stereo PCM, not on stack
static uint32_t observedSettings=DEFAULT_SOUND_SETTINGS,settingsChangedAt=0;
static bool writeAttempted=false;
static bool requested=false,quickRequested=false,updating=false;
static bool haveRxBaseline=false,hadAlert=false;
static uint32_t seenRx=0,lastAlertAt=0;
static retro::BarGlyph glyph;
static lv_obj_t *win=nullptr,*volumeSlider=nullptr,*volumeLabel=nullptr,*muteButton=nullptr,
 *bootCheck=nullptr,*messageCheck=nullptr,*testButton=nullptr,*statusLabel=nullptr;
static lv_obj_t *quickPanel=nullptr,*quickSlider=nullptr,*quickLabel=nullptr,*quickMute=nullptr;
static uint32_t rendered=UINT32_MAX;
static Driver renderedDriver=Driver::Starting;
static bool renderedPlaying=false,renderedSaveFailed=false,renderedPersistOK=false,renderedMusic=false;
static uint32_t renderedPersisted=UINT32_MAX;

static uint8_t volume(uint32_t s){return (uint8_t)(s&VOL_MASK);}
static bool silent(uint32_t s){return !volume(s)||(s&MUTED);}
static bool validSettings(uint32_t s){return !(s&~SETTING_MASK)&&volume(s)<=100;}
static void setVolume(int v) {
  unsigned n=v<0?0:v>100?100:(unsigned)v;
  uint32_t s=desired.load();
  desired.store((s&~VOL_MASK)|n);
}
static void setFlag(uint32_t flag,bool enabled) {
  uint32_t s=desired.load();
  desired.store(enabled?s|flag:s&~flag);
}
static void amplifier(bool enabled) {
  int active=CROWPANEL_AUDIO_PA_ACTIVE_LEVEL;
  gpio_set_level((gpio_num_t)CROWPANEL_AUDIO_PA,enabled?active:1-active);
}
static bool initializeDriver() {
  // Preload the inactive latch before enabling the GPIO output.
  amplifier(false);
  if(gpio_set_direction((gpio_num_t)CROWPANEL_AUDIO_PA,GPIO_MODE_OUTPUT)!=ESP_OK) {
    Serial.println("[Sound] Amplifier GPIO setup failed.");return false;
  }
  amplifier(false);
  // P4 PDM-to-PCM RX is available on I2S0; prefer I2S1 for standard speaker TX.
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  i2s_chan_config_t ch=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1,I2S_ROLE_MASTER);
#else
  i2s_chan_config_t ch=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO,I2S_ROLE_MASTER);
#endif
  ch.dma_desc_num=DMA_COUNT;
  ch.dma_frame_num=FRAMES;
  ch.auto_clear_after_cb=true;
  esp_err_t err=i2s_new_channel(&ch,&tx,nullptr);
#if defined(CONFIG_IDF_TARGET_ESP32P4)
  if(err!=ESP_OK){
    Serial.println("[Sound] I2S1 unavailable; trying automatic port (Recorder may be unavailable).");
    i2s_chan_config_t fallback=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO,I2S_ROLE_MASTER);
    fallback.dma_desc_num=DMA_COUNT;fallback.dma_frame_num=FRAMES;fallback.auto_clear_after_cb=true;
    tx=nullptr;err=i2s_new_channel(&fallback,&tx,nullptr);
  }
#endif
  if(err!=ESP_OK){tx=nullptr;Serial.printf("[Sound] I2S allocation failed: %s\n",esp_err_to_name(err));return false;}
  i2s_std_config_t cfg{};
  i2s_std_clk_config_t clock=I2S_STD_CLK_DEFAULT_CONFIG(RATE);
  i2s_std_slot_config_t slots=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO);
  cfg.clk_cfg=clock;cfg.slot_cfg=slots;
  cfg.gpio_cfg.mclk=I2S_GPIO_UNUSED;
  cfg.gpio_cfg.bclk=(gpio_num_t)CROWPANEL_AUDIO_BCLK;
  cfg.gpio_cfg.ws=(gpio_num_t)CROWPANEL_AUDIO_WS;
  cfg.gpio_cfg.dout=(gpio_num_t)CROWPANEL_AUDIO_DOUT;
  cfg.gpio_cfg.din=I2S_GPIO_UNUSED;
  err=i2s_channel_init_std_mode(tx,&cfg);
  if(err!=ESP_OK){
    i2s_del_channel(tx);tx=nullptr;
    Serial.printf("[Sound] I2S init failed: %s\n",esp_err_to_name(err));return false;
  }
  // Leave clocks and amplifier off between effects.
  Serial.printf("[Sound] Ready: I2S BCLK%d WS%d DOUT%d, PA%d active=%d, 16 kHz stereo.\n",
                CROWPANEL_AUDIO_BCLK,CROWPANEL_AUDIO_WS,CROWPANEL_AUDIO_DOUT,
                CROWPANEL_AUDIO_PA,CROWPANEL_AUDIO_PA_ACTIVE_LEVEL);
  return true;
}
static bool writeBlock() {
  size_t written=0;
  esp_err_t err=i2s_channel_write(tx,pcm,sizeof(pcm),&written,100);
  if(err!=ESP_OK||written!=sizeof(pcm)){
    Serial.printf("[Sound] I2S write failed: %s (%u bytes)\n",esp_err_to_name(err),(unsigned)written);return false;
  }
  return true;
}
static bool zeroBlocks(unsigned count) {
  memset(pcm,0,sizeof(pcm));
  for(unsigned i=0;i<count;++i)if(!writeBlock())return false;
  return true;
}
struct Sweep {unsigned milliseconds;float firstHz,lastHz;};
static Sweep effect(Tone tone) {
  // Original short sound effects (simple swept beeps, not a sampled startup chime).
  switch(tone){
    case Tone::Startup:return {440,380.0f,640.0f};
    case Tone::Message:return {170,1000.0f,760.0f};
    default:return {300,520.0f,650.0f};
  }
}
static void renderBlock(Sweep sweep,unsigned offset,float &phase,uint32_t state) {
  unsigned length=sweep.milliseconds*RATE/1000u;
  static constexpr float TAU=6.28318530718f;
  float gain=silent(state)?0.0f:(float)MAX_PCM*volume(state)/100.0f;
  for(unsigned i=0;i<FRAMES;++i){
    unsigned n=offset+i;
    float sample=0.0f;
    if(n<length){
      float t=(float)n/(float)(length-1);
      float rise=(float)n/(RATE*0.012f);
      float fall=(float)(length-1-n)/(RATE*0.035f);
      float env=rise<1.0f?rise:1.0f;
      if(fall<env)env=fall;
      // Smooth edge avoids hard clicks; frequency sweep keeps this a short alert effect.
      env=env*env*(3.0f-2.0f*env);
      sample=sinf(phase)*env*gain;
      phase+=TAU*(sweep.firstHz+(sweep.lastHz-sweep.firstHz)*t)/RATE;
      if(phase>=TAU)phase-=TAU;
    }
    pcm[2*i]=pcm[2*i+1]=(int16_t)sample;
  }
}
static bool permitted(Tone tone,uint32_t state) {
  if(silent(state))return false;
  if(tone==Tone::Startup)return state&STARTUP;
  if(tone==Tone::Message)return state&LORA_ALERT;
  return true;
}
static bool play(Tone tone) {
  uint32_t state=desired.load();
  if(!tx||driver.load()!=Driver::Ready||!permitted(tone,state)||storage::musicLease.load()||radioActive.load()||doomActive.load()||recordingActive.load())return false;
  i2s_std_clk_config_t clock=I2S_STD_CLK_DEFAULT_CONFIG(RATE);
  if(i2s_channel_reconfig_std_clock(tx,&clock)!=ESP_OK){driver.store(Driver::Failed);return false;}
  playing.store(true);
  esp_err_t err=i2s_channel_enable(tx);
  bool enabled=err==ESP_OK,ok=enabled;
  if(ok)ok=zeroBlocks(DMA_COUNT+1); // clock and zero-fill before speaker power
  if(ok&&permitted(tone,desired.load())){
    amplifier(true);
    ok=zeroBlocks(2);
    Sweep sweep=effect(tone);float phase=0.0f;
    unsigned length=sweep.milliseconds*RATE/1000u;
    for(unsigned offset=0;ok&&offset<length;offset+=FRAMES){
      state=desired.load();
      if(!permitted(tone,state)){amplifier(false);break;}
      renderBlock(sweep,offset,phase,state);
      ok=writeBlock();
    }
    // Drain queued frames with silence before the amplifier is disabled.
    if(ok)ok=zeroBlocks(DMA_COUNT+1);
  }
  amplifier(false);
  if(enabled&&i2s_channel_disable(tx)!=ESP_OK)ok=false;
  if(!ok){
    driver.store(Driver::Failed);
    Serial.println("[Sound] Playback stopped. Restart after checking speaker configuration.");
  }
  if(ok)Serial.println("[Sound] Effect sent to I2S.");
  playing.store(false);
  return ok;
}
static bool enqueueTone(Tone tone) {
  return !storage::musicLease.load()&&!radioActive.load()&&!doomActive.load()&&!recordingActive.load()&&toneQueue&&driver.load()==Driver::Ready&&permitted(tone,desired.load())&&
         xQueueSend(toneQueue,&tone,0)==pdPASS;
}
static void persistSettings(uint32_t now) {
  uint32_t state=desired.load();
  if(state!=observedSettings){
    observedSettings=state;settingsChangedAt=now;writeAttempted=false;
  }
  if(observedSettings==persisted.load()){saveFailed.store(false);return;}
  if(writeAttempted||
     (uint32_t)(now-settingsChangedAt)<SAVE_DELAY)return;
  writeAttempted=true;
  bool ok=prefsOK.load()&&prefs.putBytes("v1",&observedSettings,sizeof(observedSettings))==sizeof(observedSettings);
  saveFailed.store(!ok);
  if(ok)persisted.store(observedSettings);
}
} // namespace crowSound
#include "CrowDoomAudio.h"
#include "CrowPlayerEngine.h"
#include "CrowRadioEngine.h"
namespace crowSound {
static void audioTask(void*) {
  driver.store(initializeDriver()?Driver::Ready:Driver::Failed);
  if(driver.load()==Driver::Ready&&permitted(Tone::Startup,desired.load()))play(Tone::Startup);
  bool priorityRaised=false;
  while(true){
    Tone tone{};
    const bool gameAudio=doomActive.load();
#if defined(INCLUDE_vTaskPrioritySet) && INCLUDE_vTaskPrioritySet
    // Let the existing speaker task preempt game rendering when its stream
    // needs supplying. Restore normal priority when DOOM's audio stops.
    const bool urgent=gameAudio&&crowDoomAudio::ready.load()&&crowDoomAudio::healthy.load();
    if(urgent!=priorityRaised){
      vTaskPrioritySet(nullptr,urgent?3:AUDIO_TASK_PRIORITY);priorityRaised=urgent;
    }
#endif
    if(gameAudio){
      crowDoomAudio::service();
      xQueueReceive(toneQueue,&tone,0);
      // The I2S write already BLOCKS on DMA availability. Avoid an extra tick
      // after every 10 ms block. Yield normally while loading or on errors.
      if(!crowDoomAudio::streamOn||!crowDoomAudio::healthy.load())vTaskDelay(1);
      continue;
    }
    if(crowRadio::workerService()||crowPlayer::workerService()){
      // No alert effects or competing I2S owner during music/scan/pause.
      xQueueReceive(toneQueue,&tone,0);
      vTaskDelay(1);
    }else if(xQueueReceive(toneQueue,&tone,pdMS_TO_TICKS(30))==pdPASS)play(tone);
    if(!storage::musicLease.load()&&!radioActive.load()&&!doomActive.load())persistSettings(millis());
  }
}
static void init() {
  uint32_t saved=DEFAULT_SOUND_SETTINGS;
  prefsOK.store(prefs.begin("crow-sound",false));
  if(prefsOK.load()&&prefs.getBytesLength("v1")==sizeof(saved)){
    uint32_t read=0;
    if(prefs.getBytes("v1",&read,sizeof(read))==sizeof(read)&&validSettings(read))saved=read;
  }
  desired.store(saved);persisted.store(saved);
  observedSettings=saved;settingsChangedAt=millis();writeAttempted=false;
  crowPlayer::initEngine();
  crowRadio::initEngine();
  toneQueue=xQueueCreate(1,sizeof(Tone));
  if(!toneQueue||xTaskCreate(audioTask,"crow-sound",16384,nullptr,AUDIO_TASK_PRIORITY,nullptr)!=pdPASS){
    driver.store(Driver::Failed);toneQueue=nullptr;crowPlayer::queue=nullptr;
    Serial.println("[Sound] Audio task could not start; desktop continues.");
  }
}
// Only the LVGL task calls this, using the existing published received counter.
static void observeMesh(uint32_t received,uint32_t now) {
  if(!haveRxBaseline){haveRxBaseline=true;seenRx=received;return;}
  if(received==seenRx)return;
  bool forward=(int32_t)(received-seenRx)>0;
  seenRx=received;
  if(!forward||!permitted(Tone::Message,desired.load()))return;
  if(hadAlert&&(uint32_t)(now-lastAlertAt)<ALERT_INTERVAL)return;
  if(enqueueTone(Tone::Message)){hadAlert=true;lastAlertAt=now;}
}

static void closeQuick(){
  if(quickPanel){
    lv_obj_t *p=quickPanel;
    if(g_menu_dropdown==p)g_menu_dropdown=nullptr;
    lv_obj_del(p);
  }
}
static void quickDeleted(lv_event_t *e){
  if(lv_event_get_target(e)!=quickPanel)return;
  if(g_menu_dropdown==quickPanel)g_menu_dropdown=nullptr;
  quickPanel=quickSlider=quickLabel=quickMute=nullptr;
}
static void settingsDeleted(lv_event_t *e){
  if(lv_event_get_target(e)!=win)return;
  win=volumeSlider=volumeLabel=muteButton=bootCheck=messageCheck=testButton=statusLabel=nullptr;
}
static void updateControls(bool force=false){
  uint32_t s=desired.load(),stored=persisted.load();
  Driver d=driver.load();bool p=playing.load(),f=saveFailed.load(),po=prefsOK.load(),music=storage::musicLease.load()||radioActive.load()||doomActive.load();
  if(!force&&rendered==s&&renderedDriver==d&&renderedPlaying==p&&renderedSaveFailed==f&&
     renderedPersisted==stored&&renderedPersistOK==po&&renderedMusic==music)return;
  rendered=s;renderedDriver=d;renderedPlaying=p;renderedSaveFailed=f;renderedPersisted=stored;renderedPersistOK=po;renderedMusic=music;
  updating=true;
  char buf[32];snprintf(buf,sizeof(buf),"%u%%",volume(s));
  networkLabel(volumeLabel,buf);networkLabel(quickLabel,buf);
#if LV_USE_SLIDER
  if(volumeSlider&&lv_slider_get_value(volumeSlider)!=volume(s))lv_slider_set_value(volumeSlider,volume(s),LV_ANIM_OFF);
  if(quickSlider&&lv_slider_get_value(quickSlider)!=volume(s))lv_slider_set_value(quickSlider,volume(s),LV_ANIM_OFF);
#endif
  if(muteButton)networkLabel(lv_obj_get_child(muteButton,0),s&MUTED?"Unmute":"Mute");
  if(quickMute)networkLabel(lv_obj_get_child(quickMute,0),s&MUTED?"Unmute":"Mute");
  if(bootCheck){if(s&STARTUP)lv_obj_add_state(bootCheck,LV_STATE_CHECKED);else lv_obj_clear_state(bootCheck,LV_STATE_CHECKED);}
  if(messageCheck){if(s&LORA_ALERT)lv_obj_add_state(messageCheck,LV_STATE_CHECKED);else lv_obj_clear_state(messageCheck,LV_STATE_CHECKED);}
  retro::updateGlyph(glyph,silent(s)||d==Driver::Failed?&crow_sound_art::muted:&crow_sound_art::speaker);
  netDisable(testButton,d!=Driver::Ready||silent(s)||p||music);
  const char *msg=d==Driver::Failed?"Audio unavailable. Check speaker / serial log; restart to retry.":
    d==Driver::Starting?"Starting I2S audio...":
    music?"Music or radio active. Stop playback to test sound.":
    p?"Playing sound...":
    !po||f?"Settings applied; flash save unavailable.":
    s!=stored?"Settings will save automatically...":
    silent(s)?"Sound is muted or volume is zero.":"Ready. Settings saved automatically.";
  networkLabel(statusLabel,msg);
  updating=false;
}
#if LV_USE_SLIDER
static void sliderCb(lv_event_t *e){
  if(updating)return;
  setVolume(lv_slider_get_value((lv_obj_t*)lv_event_get_target(e)));updateControls();
}
static lv_obj_t *makeSlider(lv_obj_t *parent,int x,int y,int w){
  lv_obj_t *slider=lv_slider_create(parent);
  lv_obj_set_size(slider,w,22);lv_obj_set_pos(slider,x,y);
  lv_slider_set_range(slider,0,100);lv_slider_set_value(slider,volume(desired.load()),LV_ANIM_OFF);
  lv_obj_set_style_bg_color(slider,lv_color_hex(0x929C9C),0);
  lv_obj_set_style_bg_color(slider,lv_color_hex(0x477B79),LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(slider,lv_color_hex(0xF5F3E9),LV_PART_KNOB);
  crowPlatinum::sliderStyle(slider);
  lv_obj_add_event_cb(slider,sliderCb,LV_EVENT_VALUE_CHANGED,nullptr);
  return slider;
}
#else
static void stepCb(lv_event_t *e){
  setVolume((int)volume(desired.load())+(int)(intptr_t)lv_event_get_user_data(e));updateControls();
}
#endif
static void muteCb(lv_event_t*){
  setFlag(MUTED,!(desired.load()&MUTED));updateControls();
}
static void checkCb(lv_event_t *e){
  if(updating)return;
  setFlag((uint32_t)(uintptr_t)lv_event_get_user_data(e),
          lv_obj_has_state((lv_obj_t*)lv_event_get_target(e),LV_STATE_CHECKED));
  updateControls();
}
static void testCb(lv_event_t*){
  if(!enqueueTone(Tone::Test))networkLabel(statusLabel,"Cannot play: check mute, volume or audio status.");
}
static void request(lv_event_t*){requested=true;}
static void quickCb(lv_event_t*){quickRequested=true;}
static void anchorQuick(){
  if(!quickPanel||!retro::statusButtons[2])return;
  int x=lv_obj_get_x(retro::statusButtons[2])+36-280;
  if(x<0)x=0;
  if(x>1024-280)x=1024-280;
  if(lv_obj_get_x(quickPanel)!=x)lv_obj_set_pos(quickPanel,x,29);
}
static void openQuick(){
  if(quickPanel){closeQuick();return;}
  if(g_menu_dropdown){lv_obj_del(g_menu_dropdown);g_menu_dropdown=nullptr;}
  quickPanel=lv_obj_create(g_desktop);g_menu_dropdown=quickPanel;
  lv_obj_set_size(quickPanel,280,152);lv_obj_set_pos(quickPanel,0,29);
  lv_obj_set_style_bg_color(quickPanel,C_PLATINUM,0);lv_obj_set_style_bg_opa(quickPanel,LV_OPA_COVER,0);
  lv_obj_set_style_border_color(quickPanel,C_BLACK,0);lv_obj_set_style_border_width(quickPanel,1,0);
  lv_obj_set_style_radius(quickPanel,0,0);lv_obj_set_style_pad_all(quickPanel,5,0);
  lv_obj_clear_flag(quickPanel,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(quickPanel,quickDeleted,LV_EVENT_DELETE,nullptr);
  make_label(quickPanel,"Volume",10,7,&lv_font_montserrat_16,C_BLACK);
  quickLabel=make_label(quickPanel,"",212,7,&lv_font_montserrat_14,C_BLACK);
#if LV_USE_SLIDER
  quickSlider=makeSlider(quickPanel,14,42,238);
#else
  netButton(quickPanel,"- 5%",10,36,118,38,stepCb,(void*)(intptr_t)-5);
  netButton(quickPanel,"+ 5%",138,36,118,38,stepCb,(void*)(intptr_t)5);
#endif
  quickMute=netButton(quickPanel,"Mute",10,87,96,40,muteCb);
  netButton(quickPanel,"Sound settings...",114,87,146,40,request);
  anchorQuick();updateControls(true);
}
static lv_obj_t *check(lv_obj_t *parent,const char *label,int x,int y,uint32_t flag){
  lv_obj_t *obj=lv_checkbox_create(parent);lv_checkbox_set_text(obj,label);
  lv_obj_set_pos(obj,x,y);lv_obj_set_style_text_font(obj,&lv_font_montserrat_16,0);
  crowPlatinum::checkboxStyle(obj);
  lv_obj_add_event_cb(obj,checkCb,LV_EVENT_VALUE_CHANGED,(void*)(uintptr_t)flag);
  return obj;
}
static void openSettings(){
  closeQuick();
  if(g_menu_dropdown){lv_obj_del(g_menu_dropdown);g_menu_dropdown=nullptr;}
  if(win){set_active(win);updateControls(true);return;}
  win=make_window("Sound settings",252,104,520,338);
  lv_obj_add_event_cb(win,settingsDeleted,LV_EVENT_DELETE,nullptr);
  make_label(win,"Speaker volume",16,42,&lv_font_montserrat_16,C_BLACK);
  volumeLabel=make_label(win,"",410,39,&lv_font_montserrat_24,C_BLACK);
#if LV_USE_SLIDER
  volumeSlider=makeSlider(win,26,87,452);
#else
  netButton(win,"- 5%",16,79,226,40,stepCb,(void*)(intptr_t)-5);
  netButton(win,"+ 5%",250,79,226,40,stepCb,(void*)(intptr_t)5);
#endif
  muteButton=netButton(win,"Mute",16,135,170,40,muteCb);
  testButton=netButton(win,"Test sound",198,135,280,40,testCb);
  bootCheck=check(win,"Play sound at startup",16,190,STARTUP);
  messageCheck=check(win,"LoRa Comm incoming message sound",16,222,LORA_ALERT);
  statusLabel=make_label(win,"",16,270,&lv_font_montserrat_14,C_DARK);
  lv_obj_set_width(statusLabel,470);lv_label_set_long_mode(statusLabel,LV_LABEL_LONG_WRAP);
  updateControls(true);
}
static void createMenu(lv_obj_t *bar){
  retro::makeStatusIcon(glyph,bar,2,&crow_sound_art::speaker,quickCb);
  updateControls(true);
}
static void uiService(lv_timer_t*){
  observeMesh(mesh::ui.received,millis());
  if(quickRequested){quickRequested=false;openQuick();}
  if(requested){requested=false;openSettings();}
  if(quickPanel)anchorQuick();
  updateControls();
}
static void startUi(){lv_timer_create(uiService,150,nullptr);}
} // namespace crowSound
