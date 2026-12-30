#pragma once
#include "CrowLibraryArt.h"
// Included after CrowSuite and CrowLuaRuntime. GUI only; never calls Lua API.
namespace crowLuaUI {
using namespace crowLua;
static lv_obj_t *win=nullptr,*description=nullptr,*message=nullptr,*fields[ROWS]{},*outputs[ROWS]{},*buttons[BUTTONS]{},*keys=nullptr,*keyBtn=nullptr,*target=nullptr;
static Meta meta{};static bool keyboardShown=false,documentMode=false,browserMode=false,checklistMode=false,browserHomeShown=true;
static lv_obj_t *homePanel=nullptr,*browsePanel=nullptr,*groupButtons[GROUPS]{},*entryButtons[ENTRIES]{};
static lv_obj_t *groupIcons[GROUPS]{},*groupCounts[GROUPS]{};
static const lv_image_dsc_t *groupSources[GROUPS]{};
static lv_obj_t *searchBtn=nullptr,*allBtn=nullptr,*reloadBtn=nullptr,*contentsBtn=nullptr,*listPrev=nullptr,*listNext=nullptr,*pagePrev=nullptr,*pageNext=nullptr,*favouriteBtn=nullptr;
static lv_obj_t *browseHeading=nullptr,*browseRange=nullptr,*articleHeading=nullptr,*articlePage=nullptr;
static bool browserDocumentValid=false;static uint32_t browserDocumentHash=0;
static void dispatchBrowser(BrowseEvent event,unsigned index);
static void browserKeyReady(lv_event_t*){dispatchBrowser(BrowseEvent::Search,0);}
static lv_obj_t *documentPanel=nullptr,*documentText=nullptr;
static lv_obj_t *checkPanel=nullptr,*checkRows[CHECK_ROWS]{},*checkToggles[CHECK_ROWS]{},*checkDetails[CHECK_ROWS]{},*checkPriority[CHECK_ROWS]{};
static lv_obj_t *checkPrevious=nullptr,*checkNext=nullptr,*checkRange=nullptr;
static void show(lv_obj_t*p,bool yes){if(!p)return;if(yes)lv_obj_remove_flag(p,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(p,LV_OBJ_FLAG_HIDDEN);}
static void say(const char*s){if(message)networkLabel(message,s);}
static void browserVisibility(){
  if(!browserMode)return;
  show(homePanel,!keyboardShown&&browserHomeShown);show(browsePanel,!keyboardShown&&!browserHomeShown);
  for(auto*b:{allBtn,reloadBtn})show(b,!keyboardShown&&browserHomeShown);
  for(auto*b:{contentsBtn,pagePrev,pageNext,favouriteBtn})show(b,!keyboardShown&&!browserHomeShown);
}
static void controls(bool disabled){
  for(auto*b:buttons)netDisable(b,disabled);for(auto*f:fields)netDisable(f,disabled);netDisable(keyBtn,disabled);
  if(checklistMode){
    auto*m=disabled?nullptr:model();const CheckModel*c=m?&m->check:nullptr;
    for(unsigned i=0;i<CHECK_ROWS;++i){
      netDisable(checkRows[i],!c||i>=c->count);netDisable(checkToggles[i],!c||!c->checkable||i>=c->count);
    }
    netDisable(checkPrevious,!c||!c->previous);netDisable(checkNext,!c||!c->next);
  }
  if(!browserMode)return;
  for(auto*b:{searchBtn,allBtn,reloadBtn,contentsBtn})netDisable(b,disabled);
  auto*m=disabled?nullptr:model();const BrowseModel*b=m?&m->browse:nullptr;
  for(unsigned i=0;i<GROUPS;++i)netDisable(groupButtons[i],!b||i>=b->groupCount);
  for(unsigned i=0;i<ENTRIES;++i)netDisable(entryButtons[i],!b||i>=b->itemCount);
  netDisable(listPrev,!b||!b->listPrevious);netDisable(listNext,!b||!b->listNext);
  netDisable(pagePrev,!b||!b->pagePrevious);netDisable(pageNext,!b||!b->pageNext);
  netDisable(favouriteBtn,!b||!b->hasArticle);
}
static void updateBrowser(const Model&m){
  const auto&b=m.browse;browserHomeShown=b.home;
  if(b.home){
    browserDocumentValid=false;
    unsigned rows=(b.groupCount+3)/4;if(!rows)rows=1;
    unsigned height=(344-(rows-1)*8)/rows;
    for(unsigned i=0;i<GROUPS;++i){
      auto*button=groupButtons[i];show(button,i<b.groupCount);if(i>=b.groupCount)continue;
      lv_obj_set_pos(button,8+(i%4)*225,7+(i/4)*(height+8));lv_obj_set_size(button,217,height);
      auto*l=lv_obj_get_child(button,0);networkLabel(l,b.group[i].title);
      char count[24];snprintf(count,sizeof(count),"%u %s",b.group[i].count,b.group[i].count==1?"article":"articles");
      networkLabel(groupCounts[i],count);
      const auto*art=crowLibraryArt::forCategory(b.group[i].title);
      if(groupSources[i]!=art){retro::setImage(groupIcons[i],art);groupSources[i]=art;}
      lv_obj_align(groupIcons[i],LV_ALIGN_LEFT_MID,10,0);
      lv_obj_align(l,LV_ALIGN_LEFT_MID,68,-11);
      lv_obj_align(groupCounts[i],LV_ALIGN_LEFT_MID,68,12);
    }
  }else{
    networkLabel(browseHeading,b.heading);networkLabel(browseRange,b.range);
    for(unsigned i=0;i<ENTRIES;++i){
      auto*button=entryButtons[i];show(button,i<b.itemCount);if(i>=b.itemCount)continue;
      networkLabel(lv_obj_get_child(button,0),b.item[i]);
      lv_obj_set_style_bg_color(button,lv_color_hex(b.selected==i+1?0xB6B6B6:0xFFFFFF),0);
    }
    networkLabel(articleHeading,b.hasArticle?b.article:"");
    networkLabel(articlePage,b.page);
    networkLabel(lv_obj_get_child(favouriteBtn,0),b.favourite?"Remove favourite":"Add favourite");
    uint32_t hash=crowCspFormat::fingerprint(m.document,strlen(m.document))^
      (crowCspFormat::fingerprint(b.article,strlen(b.article))*33u)^crowCspFormat::fingerprint(b.page,strlen(b.page));
    if(!browserDocumentValid||browserDocumentHash!=hash){
      crowSuite::setReader(documentPanel,documentText,m.document);browserDocumentHash=hash;browserDocumentValid=true;
    }
  }
  browserVisibility();
}
static void updateChecklist(const CheckModel&c){
  for(unsigned i=0;i<CHECK_ROWS;++i){
    bool visible=i<c.count;
    auto*r=checkRows[i];auto*t=checkToggles[i];
    show(r,visible);show(t,visible&&c.checkable);
    if(!visible)continue;
    lv_obj_set_pos(r,c.checkable?58:5,4+i*51);lv_obj_set_width(r,c.checkable?846:899);
    auto*l=lv_obj_get_child(r,0);networkLabel(l,c.item[i].title);
    lv_obj_set_width(l,c.checkable?780:833);
    show(checkPriority[i],c.item[i].priority);lv_obj_align(checkPriority[i],LV_ALIGN_RIGHT_MID,-10,0);
    networkLabel(checkDetails[i],c.item[i].detail);lv_obj_set_width(checkDetails[i],c.checkable?780:833);
    lv_obj_set_style_bg_color(r,lv_color_hex(c.selected==i+1?0xC6C6C6:0xF9F9F9),0);
    lv_obj_set_style_bg_color(t,lv_color_hex(c.item[i].checked?0x222222:0xFFFFFF),0);
    auto*mark=lv_obj_get_child(t,0);networkLabel(mark,c.item[i].checked?"X":"");
    lv_obj_set_style_text_color(mark,lv_color_white(),0);
  }
  networkLabel(checkRange,c.range);show(checkPanel,!keyboardShown);
}
static void update(const Model&m){
  networkLabel(description,m.text);
  for(unsigned i=0;i<m.rows;++i){if(fields[i])lv_textarea_set_text(fields[i],m.row[i].value);if(outputs[i])networkLabel(outputs[i],m.row[i].value);}
  if(!browserMode)for(unsigned i=0;i<m.buttons;++i)if(buttons[i])networkLabel(lv_obj_get_child(buttons[i],0),m.button[i].label);
  if(browserMode)updateBrowser(m);
  else if(checklistMode)updateChecklist(m.check);
  else if(documentMode&&documentPanel&&documentText)crowSuite::setReader(documentPanel,documentText,m.document);
  say(m.status);
}
static void keyboard(bool yes){
#if LV_USE_KEYBOARD
  if(yes&&crowInput::enabled&&target&&win){
    if(!keys){
      keys=crowSuite::keyboard(win,target,10,browserMode?88:(documentMode||checklistMode)?165:278,browserMode?916:(documentMode||checklistMode)?910:666,browserMode?356:(documentMode||checklistMode)?244:172);
      if(documentMode||browserMode||checklistMode)crowSuite::web::webKeyboardStyle(keys);
      if(browserMode)lv_obj_add_event_cb(keys,browserKeyReady,LV_EVENT_READY,nullptr);
      for(auto*f:fields)if(f&&f!=target)crowSuite::bind(keys,f);
    }
    if(documentMode)show(documentPanel,false);if(checklistMode)show(checkPanel,false);
    lv_keyboard_set_textarea(keys,target);lv_obj_move_foreground(keys);crowInput::clearFlag(keys,LV_OBJ_FLAG_HIDDEN);keyboardShown=true;
  }else{if(keys)crowInput::addFlag(keys,LV_OBJ_FLAG_HIDDEN);if(documentMode)show(documentPanel,true);if(checklistMode)show(checkPanel,true);keyboardShown=false;}
  if(browserMode)browserVisibility();
  if(keyBtn)networkLabel(lv_obj_get_child(keyBtn,0),keyboardShown?"Hide keys":"Keyboard");
#else
  (void)yes;
#endif
}
static void focus(lv_event_t*e){target=(lv_obj_t*)lv_event_get_target(e);if(keyboardShown||((documentMode||checklistMode||(browserMode&&homePanel))&&crowInput::enabled))keyboard(true);}
static void toggle(lv_event_t*){if(!crowInput::enabled){say("Enable on-screen keyboard in System or use Bluetooth.");return;}keyboard(!keyboardShown);}
static void click(lv_event_t*e){
  if(!win||phase.load()!=Phase::Ready||faulted())return;
  char values[ROWS][VALUE_LEN+1]{};
  for(unsigned i=0;i<ROWS;++i)if(fields[i]){
    const char*t=lv_textarea_get_text(fields[i]);size_t n=strlen(t);
    if(!valid(t,n,VALUE_LEN)){say("Input too long or invalid (maximum 96 bytes). Try shorter text.");return;}memcpy(values[i],t,n+1);
  }
  unsigned b=(unsigned)(uintptr_t)lv_event_get_user_data(e);
  if(!submit(b,values)){say(meta.readAssets?"Ext Disk busy or unavailable. Try again.":"App is busy. Try again.");return;}
  keyboard(false);controls(true);say("Running...");
}
static void dispatchBrowser(BrowseEvent event,unsigned index){
  if(!win||!browserMode||phase.load()!=Phase::Ready||faulted()||!fields[0])return;
  char values[ROWS][VALUE_LEN+1]{};
  const char*t=lv_textarea_get_text(fields[0]);size_t n=strlen(t);
  if(!valid(t,n,VALUE_LEN)){say("Search too long. Try shorter text.");return;}
  memcpy(values[0],t,n+1);
  if(!submitBrowser(event,index,values)){say(meta.readAssets?"Ext Disk busy or unavailable. Try again.":"App is busy. Try again.");return;}
  keyboard(false);controls(true);say("Working...");
}
static void checkClick(lv_event_t*e){
  if(!win||!checklistMode||phase.load()!=Phase::Ready||faulted())return;
  char values[ROWS][VALUE_LEN+1]{};
  for(unsigned i=0;i<ROWS;++i)if(fields[i]){
    const char*t=lv_textarea_get_text(fields[i]);size_t n=strlen(t);
    if(!valid(t,n,VALUE_LEN)){say("Input too long or invalid (maximum 96 bytes).");return;}memcpy(values[i],t,n+1);
  }
  unsigned token=(unsigned)(uintptr_t)lv_event_get_user_data(e);
  if(!submitChecklist((CheckEvent)((token>>8)-1),token&255,values)){say("App or Ext Disk busy. Try again.");return;}
  keyboard(false);controls(true);say("Working...");
}
static lv_obj_t* checkButton(lv_obj_t*p,const char*label,int x,int y,int w,int h,CheckEvent event,unsigned index=0){
  return netButton(p,label,x,y,w,h,checkClick,(void*)(uintptr_t)((((unsigned)event+1)<<8)|index));
}
static void browserClick(lv_event_t*e){
  unsigned token=(unsigned)(uintptr_t)lv_event_get_user_data(e);
  dispatchBrowser((BrowseEvent)((token>>8)-1),token&255);
}
static lv_obj_t* browserButton(lv_obj_t*p,const char*label,int x,int y,int w,int h,BrowseEvent event,unsigned index=0){
  void*token=(void*)(uintptr_t)((((unsigned)event+1)<<8)|index);
  return netButton(p,label,x,y,w,h,browserClick,token);
}
static void deleted(lv_event_t*e){
  if(lv_event_get_target(e)!=win)return;
  if(g_active_window==win)g_active_window=nullptr;
#if LV_USE_KEYBOARD
  if(keys)lv_keyboard_set_textarea(keys,nullptr);
#endif
  win=description=message=keys=keyBtn=target=documentPanel=documentText=nullptr;keyboardShown=false;documentMode=false;browserMode=false;checklistMode=false;browserHomeShown=true;browserDocumentValid=false;meta={};
  homePanel=browsePanel=searchBtn=allBtn=reloadBtn=contentsBtn=listPrev=listNext=pagePrev=pageNext=favouriteBtn=nullptr;
  browseHeading=browseRange=articleHeading=articlePage=nullptr;
  for(auto&x:groupButtons)x=nullptr;for(auto&x:entryButtons)x=nullptr;
  for(auto&x:groupIcons)x=nullptr;for(auto&x:groupCounts)x=nullptr;for(auto&x:groupSources)x=nullptr;
  checkPanel=checkPrevious=checkNext=checkRange=nullptr;
  for(auto&x:checkRows)x=nullptr;for(auto&x:checkToggles)x=nullptr;for(auto&x:checkDetails)x=nullptr;for(auto&x:checkPriority)x=nullptr;
  for(auto&x:fields)x=nullptr;for(auto&x:outputs)x=nullptr;for(auto&x:buttons)x=nullptr;
  requestClose();
}
static bool open(){
  if(win){set_active(win);return false;}
  const Model*m=model();if(!m)return false;meta=m->meta;documentMode=m->documentMode;browserMode=m->browse.active;checklistMode=m->check.active;
  if(browserMode){
    win=make_window(meta.name,42,4,940,540);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
    fields[0]=crowSuite::field(win,m->row[0].label,10,38,584,42,VALUE_LEN);target=fields[0];
    lv_obj_set_style_text_font(fields[0],&lv_font_montserrat_16,0);
    lv_obj_add_event_cb(fields[0],focus,LV_EVENT_FOCUSED,nullptr);lv_obj_add_event_cb(fields[0],focus,LV_EVENT_PRESSED,nullptr);
    searchBtn=browserButton(win,"Search",604,38,130,42,BrowseEvent::Search);
#if LV_USE_KEYBOARD
    keyBtn=netButton(win,"Keyboard",744,38,182,42,toggle);
#endif
    homePanel=crowApps::box(win,10,88,916,358,0xFFFFFF);
    for(unsigned i=0;i<GROUPS;++i){
      groupButtons[i]=browserButton(homePanel,"",8,7,217,77,BrowseEvent::Group,i);
      auto*button=groupButtons[i];lv_obj_set_style_pad_all(button,0,0);
      auto*l=lv_obj_get_child(button,0);lv_obj_set_size(l,140,22);
      lv_obj_set_style_text_font(l,&lv_font_montserrat_16,0);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_LEFT,0);
      lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);lv_obj_clear_flag(l,LV_OBJ_FLAG_CLICKABLE);
      groupSources[i]=&crowLibraryArt::other;groupIcons[i]=retro::image(button,groupSources[i]);
      lv_obj_set_size(groupIcons[i],crowLibraryArt::ICON_SIZE,crowLibraryArt::ICON_SIZE);
      groupCounts[i]=crowSuite::label(button,"",68,0,140,&lv_font_montserrat_12);
      lv_obj_set_size(groupCounts[i],140,18);lv_label_set_long_mode(groupCounts[i],LV_LABEL_LONG_DOT);
      lv_obj_set_style_text_align(groupCounts[i],LV_TEXT_ALIGN_LEFT,0);
      lv_obj_set_style_text_color(groupCounts[i],lv_color_hex(0x444444),0);lv_obj_clear_flag(groupCounts[i],LV_OBJ_FLAG_CLICKABLE);
    }
    browsePanel=crowApps::box(win,10,88,916,358,0xFFFFFF);
    // Plain black outline, generous touch rows, and a larger right-hand reader.
    auto*list=crowApps::box(browsePanel,5,5,305,347,0xFFFFFF);
    browseHeading=crowSuite::label(list,"",8,5,288,&lv_font_montserrat_16);lv_label_set_long_mode(browseHeading,LV_LABEL_LONG_DOT);
    for(unsigned i=0;i<ENTRIES;++i){
      entryButtons[i]=browserButton(list,"",5,32+i*38,293,36,BrowseEvent::Item,i);
      auto*l=lv_obj_get_child(entryButtons[i],0);lv_obj_set_width(l,281);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);
    }
    listPrev=browserButton(list,"Earlier",5,306,90,36,BrowseEvent::ListPrevious);
    browseRange=crowSuite::label(list,"",99,315,107,&lv_font_montserrat_12);lv_obj_set_style_text_align(browseRange,LV_TEXT_ALIGN_CENTER,0);
    listNext=browserButton(list,"Later",209,306,89,36,BrowseEvent::ListNext);
    articleHeading=crowSuite::label(browsePanel,"",320,8,585,&lv_font_montserrat_16);lv_obj_set_size(articleHeading,585,42);lv_label_set_long_mode(articleHeading,LV_LABEL_LONG_WRAP);
    articlePage=crowSuite::label(browsePanel,"",320,51,585,&lv_font_montserrat_12);lv_label_set_long_mode(articlePage,LV_LABEL_LONG_DOT);
    documentPanel=crowSuite::reader(browsePanel,documentText,316,73,594,279);
    lv_obj_set_style_text_font(documentText,&lv_font_montserrat_16,0);
    allBtn=browserButton(win,"All articles",10,455,158,42,BrowseEvent::All);
    reloadBtn=browserButton(win,"Reload",178,455,138,42,BrowseEvent::Reload);
    contentsBtn=browserButton(win,"Contents",10,455,150,42,BrowseEvent::Home);
    pagePrev=browserButton(win,"Previous page",324,455,162,42,BrowseEvent::PagePrevious);
    pageNext=browserButton(win,"Next page",496,455,162,42,BrowseEvent::PageNext);
    favouriteBtn=browserButton(win,"Add favourite",668,455,258,42,BrowseEvent::Favourite);
    description=crowSuite::label(win,m->text,10,510,282,&lv_font_montserrat_12);lv_label_set_long_mode(description,LV_LABEL_LONG_DOT);
    message=crowSuite::label(win,"",300,510,626,&lv_font_montserrat_12);lv_label_set_long_mode(message,LV_LABEL_LONG_DOT);
    update(*m);controls(false);return true;
  }
  if(documentMode||checklistMode){
    win=make_window(meta.name,42,4,940,540);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
    description=crowSuite::label(win,m->text,10,40,730,&lv_font_montserrat_14);
    lv_obj_set_size(description,730,27);lv_label_set_long_mode(description,LV_LABEL_LONG_DOT);
    for(unsigned i=0;i<m->rows;++i){
      const auto&r=m->row[i];int y=72+i*42;
      crowSuite::label(win,r.label,10,y+8,145);
      if(r.input){fields[i]=crowSuite::field(win,"",160,y,758,38,VALUE_LEN);
        lv_obj_set_style_text_font(fields[i],&lv_font_montserrat_16,0);
        lv_obj_add_event_cb(fields[i],focus,LV_EVENT_FOCUSED,nullptr);lv_obj_add_event_cb(fields[i],focus,LV_EVENT_PRESSED,nullptr);if(!target)target=fields[i];
      }else{outputs[i]=crowSuite::label(win,"",160,y+8,758,&lv_font_montserrat_16);lv_label_set_long_mode(outputs[i],LV_LABEL_LONG_DOT);}
    }
#if LV_USE_KEYBOARD
    if(target)keyBtn=netButton(win,"Keyboard",760,34,158,35,toggle);
#endif
    if(checklistMode){
      checkPanel=crowApps::box(win,10,158,910,252,0xFFFFFF);
      for(unsigned i=0;i<CHECK_ROWS;++i){
        auto*r=checkRows[i]=checkButton(checkPanel,"",58,4+i*51,846,47,CheckEvent::Select,i);
        lv_obj_set_style_pad_all(r,0,0);auto*l=lv_obj_get_child(r,0);
        lv_obj_set_size(l,820,22);lv_obj_set_style_text_font(l,&lv_font_montserrat_16,0);
        lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_LEFT,0);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);
        lv_obj_align(l,LV_ALIGN_TOP_LEFT,9,2);lv_obj_clear_flag(l,LV_OBJ_FLAG_CLICKABLE);
        checkDetails[i]=crowSuite::label(r,"",9,25,820,&lv_font_montserrat_12);
        lv_label_set_long_mode(checkDetails[i],LV_LABEL_LONG_DOT);lv_obj_clear_flag(checkDetails[i],LV_OBJ_FLAG_CLICKABLE);
        checkPriority[i]=crowSuite::label(r,"!",0,0,20,&lv_font_montserrat_16);lv_obj_clear_flag(checkPriority[i],LV_OBJ_FLAG_CLICKABLE);
        auto*t=checkToggles[i]=checkButton(checkPanel,"",5,4+i*51,47,47,CheckEvent::Toggle,i);
        lv_obj_set_style_radius(t,24,0);lv_obj_set_style_border_width(t,2,0);
        lv_obj_set_style_border_color(t,C_BLACK,0);
        lv_obj_set_style_text_font(lv_obj_get_child(t,0),&lv_font_montserrat_16,0);
      }
      checkPrevious=checkButton(checkPanel,"Previous",5,209,142,37,CheckEvent::Previous);
      checkRange=crowSuite::label(checkPanel,"",154,218,602,&lv_font_montserrat_14);
      lv_obj_set_style_text_align(checkRange,LV_TEXT_ALIGN_CENTER,0);
      checkNext=checkButton(checkPanel,"Next",762,209,142,37,CheckEvent::Next);
    }else{
      documentPanel=crowSuite::reader(win,documentText,10,158,910,252);
      lv_obj_set_style_text_font(documentText,&lv_font_montserrat_16,0);
    }
    for(unsigned i=0;i<m->buttons;++i)buttons[i]=netButton(win,m->button[i].label,10+i*152,420,144,40,click,(void*)(uintptr_t)i);
    message=crowSuite::label(win,"",10,473,910);lv_obj_set_size(message,910,45);lv_label_set_long_mode(message,LV_LABEL_LONG_WRAP);
    update(*m);if(checklistMode)controls(false);return true;
  }
  win=make_window(meta.name,164,28,710,490);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  description=crowSuite::label(win,m->text,10,45,548);lv_obj_set_size(description,548,48);lv_label_set_long_mode(description,LV_LABEL_LONG_DOT);
  char b[80];snprintf(b,sizeof(b),"Version %s | Lua 5.4",meta.version);crowSuite::label(win,b,10,98,650,&lv_font_montserrat_12);
  for(unsigned i=0;i<m->rows;++i){const auto&r=m->row[i];int y=127+i*40;
    auto*l=crowSuite::label(win,r.label,10,y+8,270);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);
    if(r.input){fields[i]=crowSuite::field(win,"",292,y,380,36,VALUE_LEN);
      lv_obj_add_event_cb(fields[i],focus,LV_EVENT_FOCUSED,nullptr);lv_obj_add_event_cb(fields[i],focus,LV_EVENT_PRESSED,nullptr);if(!target)target=fields[i];}
    else{outputs[i]=crowSuite::label(win,"",292,y+8,380,&lv_font_montserrat_16);lv_label_set_long_mode(outputs[i],LV_LABEL_LONG_DOT);}
  }
#if LV_USE_KEYBOARD
  if(target)keyBtn=netButton(win,"Keyboard",565,38,110,34,toggle);
#endif
  for(unsigned i=0;i<m->buttons;++i){buttons[i]=netButton(win,m->button[i].label,10+(i%3)*223,298+(i/3)*45,215,39,click,(void*)(uintptr_t)i);
    auto*l=lv_obj_get_child(buttons[i],0);lv_obj_set_width(l,205);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);}
  message=crowSuite::label(win,"",10,404,665);lv_obj_set_size(message,665,57);lv_label_set_long_mode(message,LV_LABEL_LONG_DOT);
  update(*m);return true;
}
static void tick(){
  if(!win)return;
  if(phase.load()==Phase::Done){if(auto*m=model()){update(*m);bool failed=faulted();acknowledge();controls(failed);if(failed){keyboard(false);char b[STATUS_LEN+40];snprintf(b,sizeof(b),"App stopped: %s",m->status);say(b);}}}
  if(keyboardShown&&!crowInput::enabled)keyboard(false);
}
}
