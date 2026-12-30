#pragma once
// Included within namespace storage after the original callbacks. One page of
// eight entries; no additional filesystem scans, task stacks or cached paths.
static constexpr unsigned TREE_ROWS=PAGE+2;
static constexpr int PANE_W=734,PANE_H=274;
static lv_obj_t *fileIcons[PAGE]{},*fileNames[PAGE]{},*treeRows[TREE_ROWS]{};
static lv_obj_t *filePanel=nullptr,*fileGridButton=nullptr,*fileListButton=nullptr,*openTextButton=nullptr,*pageInfo=nullptr;
static int treeTargets[TREE_ROWS]{};
static const lv_image_dsc_t *shownIcons[PAGE]{};
static bool fileGrid=true,multiSelect=false;
static int lastFileTap=-1;
static unsigned selectionMask=0;
static lv_obj_t *multiButton=nullptr,*copyButton=nullptr,*cutButton=nullptr,*pasteButton=nullptr,*clearButton=nullptr,*propertiesButton=nullptr,*withButton=nullptr;
static void detailsCb(lv_event_t*e){if(fileDetails&&!blocked())fileDetails((uintptr_t)lv_event_get_user_data(e)!=0);}
static unsigned fileMask(){return multiSelect?selectionMask:(selected>=0?1u<<selected:0);}
static void multiCb(lv_event_t*){if(blocked())return;multiSelect=!multiSelect;selectionMask=selected>=0?1u<<selected:0;lastFileTap=-1;dirty=true;}
static void clipCb(lv_event_t*e){
  bool cut=(uintptr_t)lv_event_get_user_data(e)!=0;
  if(clipboardSet(false,cut,ui.directory,ui.entries,ui.count,fileMask())){
    char msg[80];snprintf(msg,sizeof(msg),"%u item(s) %s. Open destination, then Paste.",clipCount,cut?"cut":"copied");
    copy(ui.message,sizeof(ui.message),msg);
  }else copy(ui.message,sizeof(ui.message),"Select files (folders: Cut only). Protected or open items cannot be moved.");
  dirty=true;
}
static void pasteCb(lv_event_t*){
  if(!clipboardPaste(false,ui.directory)){copy(ui.message,sizeof(ui.message),"Cannot paste here. Check clipboard and disk availability.");dirty=true;}
}
static void clearCb(lv_event_t*){clearClipboard();selectionMask=0;selected=-1;copy(ui.message,sizeof(ui.message),"Clipboard cleared.");}

static uint32_t lastTapAt=0;

static void resetFilesPanel(){
  for(auto&p:fileIcons)p=nullptr;for(auto&p:fileNames)p=nullptr;for(auto&p:treeRows)p=nullptr;for(auto&p:shownIcons)p=nullptr;
  filePanel=fileGridButton=fileListButton=openTextButton=pageInfo=nullptr;
  lastFileTap=-1;multiSelect=false;selectionMask=0;multiButton=copyButton=cutButton=pasteButton=clearButton=propertiesButton=withButton=nullptr;
}
static lv_obj_t *filePane(lv_obj_t*p,int x,int y,int w,int h){
  lv_obj_t *o=lv_obj_create(p);lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,h);
  lv_obj_set_style_pad_all(o,0,0);lv_obj_set_style_border_width(o,1,0);
  lv_obj_set_style_border_color(o,C_BLACK,0);lv_obj_set_style_bg_color(o,lv_color_white(),0);
  lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);lv_obj_set_style_shadow_width(o,0,0);
  lv_obj_set_style_radius(o,0,0);lv_obj_remove_flag(o,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(o,LV_OBJ_FLAG_CLICKABLE);return o;
}
static lv_obj_t *fileLabel(lv_obj_t*p,const char*s,int x,int y,int w){
  auto*l=make_label(p,s,x,y,&lv_font_montserrat_14,C_BLACK);
  lv_obj_set_width(l,w);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);
  lv_obj_remove_flag(l,LV_OBJ_FLAG_CLICKABLE);lv_obj_remove_flag(l,LV_OBJ_FLAG_SCROLLABLE);return l;
}
static void layoutFileRows(){
  for(unsigned i=0;i<PAGE;++i){
    if(!rows[i])continue;
    if(fileGrid){
      lv_obj_set_pos(rows[i],5+(i%4)*182,5+(i/4)*133);
      lv_obj_set_size(rows[i],176,127);
      lv_obj_set_size(fileNames[i],166,45);lv_obj_set_style_text_align(fileNames[i],LV_TEXT_ALIGN_CENTER,0);
      lv_obj_align(fileNames[i],LV_ALIGN_TOP_MID,0,82);
#if LV_USE_IMAGE
      lv_image_set_pivot(fileIcons[i],16,16);lv_image_set_scale(fileIcons[i],384);
#endif
      lv_obj_align(fileIcons[i],LV_ALIGN_TOP_MID,0,27);
    }else{
      lv_obj_set_pos(rows[i],5,4+i*33);lv_obj_set_size(rows[i],722,31);
      lv_obj_set_size(fileNames[i],666,22);lv_obj_set_style_text_align(fileNames[i],LV_TEXT_ALIGN_LEFT,0);
      lv_obj_align(fileNames[i],LV_ALIGN_LEFT_MID,46,0);
#if LV_USE_IMAGE
      lv_image_set_pivot(fileIcons[i],16,16);lv_image_set_scale(fileIcons[i],256);
#endif
      lv_obj_align(fileIcons[i],LV_ALIGN_LEFT_MID,5,0);
    }
  }
}
static void fileViewCb(lv_event_t*e){
  fileGrid=(uintptr_t)lv_event_get_user_data(e)!=0;
  lastFileTap=-1;layoutFileRows();dirty=true;
}
static void fileRowCb(lv_event_t*e){
  unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);
  if(blocked()||!ui.mounted||i>=ui.count)return;
  if(multiSelect){selectionMask^=1u<<i;selected=-1;lastFileTap=-1;dirty=true;return;}
  uint32_t now=millis();
  bool again=selected==(int)i&&lastFileTap==(int)i&&uint32_t(now-lastTapAt)<=550;
  if(again){lastFileTap=-1;openSelected(nullptr);return;}
  rowCb(e);lastFileTap=(int)i;lastTapAt=now;
}
static void fileTreeCb(lv_event_t*e){
  unsigned n=(unsigned)(uintptr_t)lv_event_get_user_data(e);
  if(n>=TREE_ROWS||blocked()||!ui.mounted)return;
  if(treeTargets[n]==-2){enqueue(Action::List,"/");return;}
  if(treeTargets[n]==-1){upCb(nullptr);return;}
  if(treeTargets[n]<0||(unsigned)treeTargets[n]>=ui.count)return;
  const Entry &entry=ui.entries[treeTargets[n]];
  char path[PATH];
  if(entry.directory&&childPath(path,sizeof(path),ui.directory,entry.name))enqueue(Action::List,path);
}
static void showTree(unsigned n,int target,const char*s,bool locked){
  treeTargets[n]=target;
  lv_obj_remove_flag(treeRows[n],LV_OBJ_FLAG_HIDDEN);
  networkLabel(lv_obj_get_child(treeRows[n],0),s);
  netDisable(treeRows[n],locked);
}
static void renderFilesPanel(const char*capacity,bool locked){
  networkLabel(cardInfo,capacity);
  char buf[PATH+96];
  snprintf(buf,sizeof(buf),"%s",ui.directory);networkLabel(pathLabel,buf);
  networkLabel(status,appLease.load()?"Another app is using Ext Disk. Please wait.":musicLease.load()?"Stop Player before using Ext Disk.":busy?"Working with Ext Disk...":ui.message);
  netDisable(mountButton,locked||ui.mounted||ui.lockedOut||!commands);
  netDisable(ejectButton,locked||!ui.mounted);
  netDisable(refreshButton,locked||!ui.mounted);
  netDisable(upButton,locked||!ui.mounted||!strcmp(ui.directory,"/"));
  netDisable(prevButton,locked||!ui.mounted||ui.offset==0);
  netDisable(nextButton,locked||!ui.mounted||!ui.more);
  netDisable(newButton,locked);
  netDisable(folderButton,locked||!ui.mounted);
  bool have=ui.mounted&&selected>=0&&(unsigned)selected<ui.count;
  netDisable(multiButton,locked||!ui.mounted);
  networkLabel(lv_obj_get_child(multiButton,0),multiSelect?"Single select":"Multi-select");
  netDisable(copyButton,locked||!fileMask());netDisable(cutButton,locked||!fileMask());
  netDisable(pasteButton,locked||!ui.mounted||!clipCount);netDisable(clearButton,locked||(!clipCount&&!fileMask()));
  char pasteLabel[48];snprintf(pasteLabel,sizeof(pasteLabel),"Paste (%u)",clipCount);networkLabel(lv_obj_get_child(pasteButton,0),pasteLabel);
  netDisable(openButton,locked||!have||multiSelect);
  netDisable(propertiesButton,locked||!have||multiSelect);
  netDisable(withButton,locked||!have||multiSelect||ui.entries[selected].directory);
  netDisable(renameButton,locked||!have||multiSelect);
  netDisable(removeButton,locked||!have||multiSelect);
  netDisable(openTextButton,locked||!have||multiSelect||ui.entries[selected].directory||!isText(ui.entries[selected].name));
  lv_obj_set_style_bg_color(fileGridButton,lv_color_hex(fileGrid?0xDDDDDD:0xFFFFFF),0);
  lv_obj_set_style_bg_color(fileListButton,lv_color_hex(fileGrid?0xFFFFFF:0xDDDDDD),0);

  unsigned tree=0,folders=0,files=0;
  showTree(tree++,-2,"Ext Disk",locked||!ui.mounted);
  if(ui.mounted&&strcmp(ui.directory,"/"))showTree(tree++,-1,"  ^ Parent folder",locked);
  for(unsigned i=0;i<PAGE;++i){
    auto*b=rows[i];if(!b)continue;
    if(!ui.mounted||i>=ui.count){lv_obj_add_flag(b,LV_OBJ_FLAG_HIDDEN);continue;}
    lv_obj_remove_flag(b,LV_OBJ_FLAG_HIDDEN);
    const Entry&e=ui.entries[i];
    char full[PATH];
    const char*name=childPath(full,sizeof(full),ui.directory,e.name)?full:e.name;
    crowFileArt::Kind kind=crowFileArt::kind(name,e.directory);
    auto*art=crowFileArt::icon(kind);if(shownIcons[i]!=art){retro::setImage(fileIcons[i],art);shownIcons[i]=art;}
    if(fileGrid)networkLabel(fileNames[i],e.name);
    else{
      if(e.directory)snprintf(buf,sizeof(buf),"%s   |   Folder",e.name);
      else snprintf(buf,sizeof(buf),"%s   |   %s   |   %llu B",e.name,crowFileArt::app(kind),(unsigned long long)e.size);
      networkLabel(fileNames[i],buf);
    }
    bool marked=multiSelect?(selectionMask&(1u<<i)):(int)i==selected;
    lv_obj_set_style_bg_color(b,lv_color_hex(marked?0xCCCCCC:0xFFFFFF),0);
    lv_obj_set_style_border_color(b,lv_color_hex(marked?0x161616:0xEEEEEE),0);
    netDisable(b,locked);
    if(e.directory){
      ++folders;
      if(tree<TREE_ROWS){snprintf(buf,sizeof(buf),"  + %s",e.name);showTree(tree++,(int)i,buf,locked);}
    }else ++files;
  }
  while(tree<TREE_ROWS){treeTargets[tree]=-3;lv_obj_add_flag(treeRows[tree++],LV_OBJ_FLAG_HIDDEN);}
  if(ui.mounted){
    snprintf(buf,sizeof(buf),"Page %u%s  |  %u folder(s), %u file(s)",ui.offset/PAGE+1,ui.more?" +":"",folders,files);
    if(have){
      const Entry&e=ui.entries[selected];char full[PATH];
      const char*name=childPath(full,sizeof(full),ui.directory,e.name)?full:e.name;
      snprintf(buf,sizeof(buf),"Page %u%s  |  %s",ui.offset/PAGE+1,ui.more?" +":"",crowFileArt::app(crowFileArt::kind(name,e.directory)));
    }
  }else snprintf(buf,sizeof(buf),"Mount a FAT32 card to browse files.");
  networkLabel(pageInfo,buf);
}
static void buildFilesPanel(){
  browser=make_window("File Manager",25,5,974,536);
  lv_obj_add_event_cb(browser,browserDeleted,LV_EVENT_DELETE,nullptr);
  // Compact toolbar with the current path and two genuine view modes.
  mountButton=netButton(browser,"Mount",8,34,82,36,mountCb);
  ejectButton=netButton(browser,"Eject",94,34,82,36,ejectCb);
  upButton=netButton(browser,"Up",180,34,60,36,upCb);
  refreshButton=netButton(browser,"Refresh",244,34,90,36,refreshCb);
  pathLabel=fileLabel(browser,"/",344,44,436);
  fileGridButton=netButton(browser,"Icons",788,34,78,36,fileViewCb,(void*)1);
  fileListButton=netButton(browser,"List",870,34,84,36,fileViewCb,(void*)0);

  openButton=netButton(browser,"Open",8,76,102,36,openSelected);
  openTextButton=netButton(browser,"Open as text",114,76,142,36,openTextSelected);
  folderButton=netButton(browser,"New folder",260,76,135,36,folderCb);
  newButton=netButton(browser,"New note",399,76,122,36,browserNewCb);
  renameButton=netButton(browser,"Rename",525,76,112,36,renameCb);
  removeButton=netButton(browser,"Trash...",641,76,116,36,removeCb);
  propertiesButton=netButton(browser,"Properties",761,76,98,36,detailsCb,(void*)0);
  withButton=netButton(browser,"Open With",863,76,91,36,detailsCb,(void*)1);

  multiButton=netButton(browser,"Multi-select",8,118,160,36,multiCb);
  copyButton=netButton(browser,"Copy",174,118,125,36,clipCb,(void*)0);
  cutButton=netButton(browser,"Cut",305,118,125,36,clipCb,(void*)1);
  pasteButton=netButton(browser,"Paste (0)",436,118,180,36,pasteCb);
  clearButton=netButton(browser,"Clear",622,118,125,36,clearCb);
  auto*side=filePane(browser,8,160,208,PANE_H);
  filePanel=filePane(browser,220,160,PANE_W,PANE_H);
  for(unsigned i=0;i<TREE_ROWS;++i){
    treeRows[i]=netButton(side,"",4,4+i*26,198,25,fileTreeCb,(void*)(uintptr_t)i);
    auto*l=lv_obj_get_child(treeRows[i],0);lv_obj_set_width(l,188);
    lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_LEFT,0);
    lv_obj_align(l,LV_ALIGN_LEFT_MID,3,0);
  }
  for(unsigned i=0;i<PAGE;++i){
    rows[i]=netButton(filePanel,"",0,0,1,1,fileRowCb,(void*)(uintptr_t)i);
    lv_obj_set_style_pad_all(rows[i],0,0);
    fileNames[i]=lv_obj_get_child(rows[i],0);
    lv_label_set_long_mode(fileNames[i],LV_LABEL_LONG_DOT);
    lv_obj_remove_flag(fileNames[i],LV_OBJ_FLAG_CLICKABLE);
    fileIcons[i]=retro::image(rows[i],&crowFileArt::unknown);
    lv_obj_set_size(fileIcons[i],32,32);
  }
  layoutFileRows();
  prevButton=netButton(browser,"Previous",8,441,109,34,prevCb);
  nextButton=netButton(browser,"Next",121,441,88,34,nextCb);
  pageInfo=fileLabel(browser,"",221,449,335);
  cardInfo=make_label(browser,"",575,450,&lv_font_montserrat_12,C_DARK);
  lv_obj_set_width(cardInfo,379);lv_label_set_long_mode(cardInfo,LV_LABEL_LONG_DOT);
  status=fileLabel(browser,"",8,485,946);
  lv_label_set_long_mode(status,LV_LABEL_LONG_WRAP);
}
