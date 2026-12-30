#pragma once
// Original light System Classic palette with a touch-sized two-column player.
namespace crowPlayer {
static constexpr unsigned ROWS=7;
static lv_obj_t *window=nullptr,*trackTitle=nullptr,*formatLabel=nullptr,*timeLabel=nullptr,*progressLabel=nullptr,
 *statusLabel=nullptr,*progressFill=nullptr,*meterLeft=nullptr,*meterRight=nullptr,*volumeText=nullptr,*volumeSlider=nullptr,
 *playButton=nullptr,*stopButton=nullptr,*prevButton=nullptr,*nextButton=nullptr,*muteButton=nullptr,
 *scanButton=nullptr,*shuffleButton=nullptr,*repeatButton=nullptr,*pageLabel=nullptr,*pageBack=nullptr,*pageNext=nullptr;
static lv_obj_t *rows[ROWS]={};
static unsigned page=0,lastCount=UINT32_MAX,lastPage=UINT32_MAX;
static int lastCurrent=-2;
static unsigned shownProgress=UINT32_MAX,shownL=UINT32_MAX,shownR=UINT32_MAX;
static bool shownBusy=false,showRequestError=false;
static void resetUI(){
  window=trackTitle=formatLabel=timeLabel=progressLabel=statusLabel=progressFill=meterLeft=meterRight=volumeText=volumeSlider=nullptr;
  playButton=stopButton=prevButton=nextButton=muteButton=scanButton=shuffleButton=repeatButton=pageLabel=pageBack=pageNext=nullptr;
  for(auto &row:rows)row=nullptr;
}
static void deleted(lv_event_t *e){if(lv_event_get_target(e)==window)resetUI();}
static lv_obj_t *panel(lv_obj_t *parent,int x,int y,int w,int h,unsigned color,bool border=true){
  lv_obj_t *p=lv_obj_create(parent);lv_obj_set_pos(p,x,y);lv_obj_set_size(p,w,h);
  lv_obj_set_style_bg_color(p,lv_color_hex(color),0);lv_obj_set_style_bg_opa(p,LV_OPA_COVER,0);
  lv_obj_set_style_border_width(p,border?1:0,0);lv_obj_set_style_border_color(p,C_DARK,0);
  lv_obj_set_style_pad_all(p,0,0);lv_obj_set_style_radius(p,2,0);
  lv_obj_clear_flag(p,LV_OBJ_FLAG_SCROLLABLE);lv_obj_clear_flag(p,LV_OBJ_FLAG_CLICKABLE);return p;
}
static lv_obj_t *label(lv_obj_t *parent,const char *s,int x,int y,int w,const lv_font_t *font,lv_color_t color){
  lv_obj_t *p=make_label(parent,s,x,y,font,color);
  lv_obj_set_width(p,w);lv_label_set_long_mode(p,LV_LABEL_LONG_DOT);return p;
}
static void send(Action a,int index=-1){showRequestError=!issue(a,index);}
static void playCb(lv_event_t*){
  Mode m=mode.load();
  if(m==Mode::Playing)send(Action::Pause);
  else if(m==Mode::Paused)send(Action::Resume);
  else if(count.load())send(Action::Start,current.load()<0?0:current.load());
}
static void stopCb(lv_event_t*){send(Action::Stop);}
static void prevCb(lv_event_t*){send(Action::Previous);}
static void nextCb(lv_event_t*){send(Action::Next);}
static void scanCb(lv_event_t*){page=0;send(Action::Scan);}
static void shuffleCb(lv_event_t*){shuffle.store(!shuffle.load());}
static void repeatCb(lv_event_t*){repeat.store(!repeat.load());}
static void rowCb(lv_event_t *e){
  unsigned i=page*ROWS+(unsigned)(uintptr_t)lv_event_get_user_data(e);
  if(i<count.load())send(Action::Start,(int)i);
}
static void pageCb(lv_event_t *e){
  int next=(int)page+(int)(intptr_t)lv_event_get_user_data(e);
  if(next>=0&&(unsigned)next*ROWS<count.load())page=(unsigned)next;
}
static void setBar(lv_obj_t *fill,unsigned value,unsigned width,unsigned &old){
  value=value>100?100:value;
  if(value==old)return;old=value;
  if(!value)lv_obj_add_flag(fill,LV_OBJ_FLAG_HIDDEN);
  else{lv_obj_set_width(fill,(int)((width*value+99)/100));lv_obj_clear_flag(fill,LV_OBJ_FLAG_HIDDEN);}
}
static void setButtonText(lv_obj_t *b,const char *s){if(b)networkLabel(lv_obj_get_child(b,0),s);}
static void timeText(char *buf,size_t n,uint32_t ms){unsigned sec=ms/1000;snprintf(buf,n,"%02u:%02u",sec/60,sec%60);}
static const char *message(){
  if(crowSound::radioActive.load())return "Stop Radio before using Player.";
  if(storage::appLease.load())return "Another app is using the SD card.";
  if(!storage::ui.mounted)return "Mount your FAT32 SD card in SD Card first.";
  if(!queue)return "Audio task unavailable. Restart CrowPanel.";
  if(mode.load()==Mode::Scanning)return "Scanning SD card for music...";
  if(storage::busy)return "Waiting for SD Card operation...";
  if(showRequestError)return "Operation unavailable. Wait or stop the player, then try again.";
  if(mode.load()==Mode::Loading||pending.load())return "Working...";
  if(mode.load()==Mode::Playing)return "Playing from SD card. Close the window to keep listening.";
  if(mode.load()==Mode::Paused)return "Paused. Tap Play to resume, or Stop to unlock SD Card.";
  switch(notice.load()){
    case Notice::Scanned:return "Choose a track to play.";
    case Notice::Limit:return "Scan reached its folder/file limit. Showing discovered tracks.";
    case Notice::Empty:return CROWPLAYER_MP3?"No MP3 or WAV files found.":"No WAV files found. Install ESP8266Audio for MP3.";
    case Notice::Unsupported:return "Unsupported or damaged audio file. Try standard PCM WAV or MP3.";
    case Notice::FileError:return "Some files could not be read. Check SD card.";
    case Notice::AudioError:return "Audio output failed. Check Serial Monitor; restart to retry.";
    case Notice::Stopped:return "Stopped. SD card is available.";
    case Notice::Finished:return "Playlist finished.";
    default:return CROWPLAYER_MP3?"Tap Scan SD to find MP3 and WAV files.":"WAV mode. Install ESP8266Audio to enable MP3.";
  }
}
static void render(){
  if(!window)return;
  Mode m=mode.load();bool waiting=pending.load()||m==Mode::Scanning||m==Mode::Loading;
  unsigned n=m==Mode::Scanning?0:count.load();int cur=m==Mode::Scanning?-1:current.load();
  bool active=m==Mode::Playing||m==Mode::Paused;
  if(page*ROWS>=n)page=0;
  char txt[310];
  if(n!=lastCount||cur!=lastCurrent||page!=lastPage||waiting!=shownBusy){
    if(cur>=0&&(unsigned)cur<n&&tracks){
      networkLabel(trackTitle,baseName(tracks[cur].path));
    }else networkLabel(trackTitle,"No track selected");
    for(unsigned i=0;i<ROWS;++i){
      unsigned at=page*ROWS+i;
      if(at>=n||!tracks){lv_obj_add_flag(rows[i],LV_OBJ_FLAG_HIDDEN);continue;}
      lv_obj_clear_flag(rows[i],LV_OBJ_FLAG_HIDDEN);
      snprintf(txt,sizeof(txt),"%s%03u  %s",(int)at==cur?"> ":"  ",at+1,baseName(tracks[at].path));
      setButtonText(rows[i],txt);
      lv_obj_set_style_bg_color(rows[i],lv_color_hex((int)at==cur?0xD4D4D4:i%2?0xFFFFFF:0xF2F2F2),0);
    }
    snprintf(txt,sizeof(txt),"%u tracks  |  %u/%u",n,page+1,n?(n+ROWS-1)/ROWS:1);
    networkLabel(pageLabel,txt);
    lastCount=n;lastCurrent=cur;lastPage=page;shownBusy=waiting;
  }
  unsigned rate=sampleRate.load(),channels=channelCount.load();
  if(cur>=0&&(unsigned)cur<n&&tracks){
    if(rate)snprintf(txt,sizeof(txt),"%s  |  %.1f kHz  |  %s",isMP3(tracks[cur].path)?"MP3":"PCM WAV",rate/1000.0,channels==1?"Mono":"Stereo");
    else snprintf(txt,sizeof(txt),"%s",isMP3(tracks[cur].path)?"MP3":"PCM WAV");
    networkLabel(formatLabel,txt);
  } else networkLabel(formatLabel,CROWPLAYER_MP3?"MP3 / WAV | SD card":"PCM WAV | SD card");
  char a[24],b[24];timeText(a,sizeof(a),elapsed.load());
  if(duration.load()){timeText(b,sizeof(b),duration.load());snprintf(txt,sizeof(txt),"%s / %s",a,b);}
  else snprintf(txt,sizeof(txt),"%s",a);
  networkLabel(timeLabel,txt);
  unsigned p=progress.load();
  snprintf(txt,sizeof(txt),"%u%% %s",p,(cur>=0&&(unsigned)cur<n&&tracks&&isMP3(tracks[cur].path))?"file read":"complete");
  networkLabel(progressLabel,txt);
  setBar(progressFill,p,310,shownProgress);
  // Quantized visual levels update only when a displayed segment changes.
  setBar(meterLeft,(levelL.load()+4)/8*8,282,shownL);
  setBar(meterRight,(levelR.load()+4)/8*8,282,shownR);
  uint32_t sound=crowSound::desired.load();unsigned volume=crowSound::volume(sound);
  snprintf(txt,sizeof(txt),"%u%%",volume);networkLabel(volumeText,txt);
#if LV_USE_SLIDER
  if(volumeSlider&&lv_slider_get_value(volumeSlider)!=(int)volume)lv_slider_set_value(volumeSlider,volume,LV_ANIM_OFF);
#endif
  setButtonText(muteButton,(sound&crowSound::MUTED)?"Unmute":"Mute");
  setButtonText(playButton,m==Mode::Playing?"Pause":"Play");
  setButtonText(shuffleButton,shuffle.load()?"Shuffle: On":"Shuffle: Off");
  setButtonText(repeatButton,repeat.load()?"Repeat 1: On":"Repeat 1: Off");
  bool blocked=waiting||crowSound::radioActive.load()||storage::appLease.load()||storage::busy||storage::prompt!=storage::Prompt::None||!storage::ui.mounted||!queue;
  bool audioReady=crowSound::driver.load()==crowSound::Driver::Ready;
  netDisable(scanButton,blocked||active);
  netDisable(playButton,blocked||!audioReady||!n);
  netDisable(stopButton,blocked||!active);
  netDisable(prevButton,blocked||!audioReady||!n);netDisable(nextButton,blocked||!audioReady||!n);
  netDisable(pageBack,waiting||!page);netDisable(pageNext,waiting||(page+1)*ROWS>=n);
  for(unsigned i=0;i<ROWS;++i)netDisable(rows[i],blocked||!audioReady||page*ROWS+i>=n);
  networkLabel(statusLabel,message());
}
static void open(){
  checkRevision();
  if(window){set_active(window);render();return;}
  window=make_window("Player",12,12,838,526);
  lv_obj_add_event_cb(window,deleted,LV_EVENT_DELETE,nullptr);
  lastCount=lastPage=shownProgress=shownL=shownR=UINT32_MAX;lastCurrent=-2;showRequestError=false;
  // Left: contrasting album-less display, real level meters, touch controls.
  lv_obj_t *display=panel(window,10,40,338,236,0x202020);
  const lv_color_t pale=lv_color_hex(0xFFFFFF);
  label(display,"Now playing",12,12,310,&lv_font_montserrat_14,pale);
  trackTitle=label(display,"",12,36,310,&lv_font_montserrat_16,pale);
  formatLabel=label(display,"",12,63,310,&lv_font_montserrat_14,pale);
  timeLabel=label(display,"00:00",12,92,310,&lv_font_montserrat_24,pale);
  progressLabel=label(display,"",12,126,310,&lv_font_montserrat_14,pale);
  lv_obj_t *bar=panel(display,12,150,310,10,0x616161,false);
  progressFill=panel(bar,0,0,1,10,0xFFFFFF,false);
  label(display,"L",12,174,22,&lv_font_montserrat_14,pale);
  label(display,"R",12,204,22,&lv_font_montserrat_14,pale);
  lv_obj_t *left=panel(display,37,176,282,12,0x616161,false);
  lv_obj_t *right=panel(display,37,206,282,12,0x616161,false);
  meterLeft=panel(left,0,0,1,12,0xFFFFFF,false);
  meterRight=panel(right,0,0,1,12,0xFFFFFF,false);
  prevButton=netButton(window,"Prev",10,290,76,56,prevCb);
  playButton=netButton(window,"Play",92,290,90,56,playCb);
  stopButton=netButton(window,"Stop",188,290,76,56,stopCb);
  nextButton=netButton(window,"Next",270,290,78,56,nextCb);
  label(window,"Volume",12,365,200,&lv_font_montserrat_16,C_BLACK);
  volumeText=label(window,"",270,365,78,&lv_font_montserrat_16,C_BLACK);
#if LV_USE_SLIDER
  volumeSlider=crowSound::makeSlider(window,22,402,304);
#else
  netButton(window,"- 5%",12,395,160,40,crowSound::stepCb,(void*)(intptr_t)-5);
  netButton(window,"+ 5%",184,395,160,40,crowSound::stepCb,(void*)(intptr_t)5);
#endif
  muteButton=netButton(window,"Mute",10,445,338,42,crowSound::muteCb);
  // Right: seven roomy paginated playlist rows, no unbounded widget creation.
  label(window,"SD playlist",366,40,210,&lv_font_montserrat_16,C_BLACK);
  pageLabel=label(window,"",582,40,228,&lv_font_montserrat_14,C_DARK);
  for(unsigned i=0;i<ROWS;++i){
    rows[i]=netButton(window,"",366,68+i*45,446,42,rowCb,(void*)(uintptr_t)i);
    lv_obj_t *l=lv_obj_get_child(rows[i],0);lv_obj_set_width(l,424);
    lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_LEFT,0);
    lv_obj_align(l,LV_ALIGN_LEFT_MID,5,0);
  }
  pageBack=netButton(window,"Previous page",366,388,217,38,pageCb,(void*)(intptr_t)-1);
  pageNext=netButton(window,"Next page",590,388,222,38,pageCb,(void*)(intptr_t)1);
  scanButton=netButton(window,"Scan SD",366,445,122,42,scanCb);
  shuffleButton=netButton(window,"Shuffle: Off",494,445,150,42,shuffleCb);
  repeatButton=netButton(window,"Repeat 1: Off",650,445,162,42,repeatCb);
  statusLabel=label(window,"",10,493,802,&lv_font_montserrat_14,C_DARK);
  if(!count.load()&&!running()&&storage::ui.mounted&&!storage::busy&&!storage::appLease.load()&&!crowSound::radioActive.load())issue(Action::Scan);
  render();
}
static void uiService(lv_timer_t*){
  checkRevision();
  if(!pending.load()&&showRequestError&&(mode.load()==Mode::Playing||mode.load()==Mode::Paused))showRequestError=false;
  render();
}
static void startUi(){lv_timer_create(uiService,150,nullptr);}
} // namespace crowPlayer
