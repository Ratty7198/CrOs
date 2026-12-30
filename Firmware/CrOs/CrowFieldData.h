#pragma once
// One short-lived SD worker. Workspaces in PSRAM, storage lease held until handles close.
#include "CrowFieldCalc.h"
#include <esp_heap_caps.h>
#include <atomic>
#include <dirent.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <strings.h>
#include <ctype.h>
#ifndef CROW_FIELD_RECORDER
  #if defined(CONFIG_IDF_TARGET_ESP32P4) && __has_include(<driver/i2s_pdm.h>)
    #define CROW_FIELD_RECORDER 1
  #else
    #define CROW_FIELD_RECORDER 0
  #endif
#endif
#if CROW_FIELD_RECORDER
#include <driver/i2s_pdm.h>
#include <soc/soc_caps.h>
#ifndef CROW_MIC_CLK
#define CROW_MIC_CLK 24
#endif
#ifndef CROW_MIC_DIN
#define CROW_MIC_DIN 26
#endif
#endif

namespace crowFieldData {
using crowFieldCalc::Sheet;
static constexpr unsigned FIND_CAP=48, CONTACT_CAP=24, MAX_COLS=6, FIELD=128;
static constexpr uint32_t RATE=16000, MAX_SAMPLES=RATE*60;
struct Contact {char name[40],email[80],mesh[64],note[96];};
struct Book {unsigned count;Contact item[CONTACT_CAP];};
struct Match {char path[storage::PATH];bool folder;};
struct Data {
  Book contacts,bookStage;
  Sheet sheet,sheetStage;
  Match matches[FIND_CAP];unsigned matchCount,visited;
  bool limited,scanError,ok;
  char query[80],path[storage::PATH],message[200],lastWave[storage::PATH];
};
static Data *data=nullptr;
enum class Job:uint8_t {Find,ReadBook,WriteBook,ReadSheet,WriteSheet,Record};
enum class Phase:uint8_t {Idle,Working,Done};
static Job job=Job::Find;
static std::atomic<Phase> phase{Phase::Idle};
static std::atomic<bool> stop{false};
static std::atomic<uint32_t> samples{0},peak{0};
static bool bookDirty=false,sheetDirty=false,bookLoaded=false;
static uint32_t findRevision=0;
static bool ensure(){
  if(data)return true;
  data=static_cast<Data*>(heap_caps_malloc(sizeof(Data),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if(!data)return false;memset(data,0,sizeof(*data));return true;
}
static void msg(const char*s){storage::copy(data->message,sizeof(data->message),s);}
static bool contains(const char *hay,const char *needle){
  size_t n=strlen(needle);if(!n)return false;
  for(;*hay;++hay)if(!strncasecmp(hay,needle,n))return true;
  return false;
}
static void walk(const char *relative,unsigned depth){
  if(stop.load()||data->matchCount>=FIND_CAP||data->visited>=4096){data->limited=true;return;}
  char full[storage::PATH+16];if(!storage::fullPath(full,sizeof(full),relative)){data->scanError=true;return;}
  DIR *dir=opendir(full);if(!dir){data->scanError=true;return;}
  while(!stop.load()&&data->matchCount<FIND_CAP&&data->visited<4096){
    errno=0;dirent*e=readdir(dir);if(!e){if(errno)data->scanError=true;break;}
    if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
    ++data->visited;
    if(e->d_name[0]=='.')continue;
    char child[storage::PATH],actual[storage::PATH+16];
    if(!storage::childPath(child,sizeof(child),relative,e->d_name)||!storage::fullPath(actual,sizeof(actual),child)){data->limited=true;continue;}
    struct stat st{};if(stat(actual,&st)!=0){data->scanError=true;continue;}
    bool folder=S_ISDIR(st.st_mode);
    if((folder||S_ISREG(st.st_mode))&&contains(e->d_name,data->query)){
      auto &m=data->matches[data->matchCount++];storage::copy(m.path,sizeof(m.path),child);m.folder=folder;
    }
    if(folder){if(depth<4)walk(child,depth+1);else data->limited=true;}
    if((data->visited&31u)==0)vTaskDelay(1);
  }
  if(data->matchCount>=FIND_CAP||data->visited>=4096||stop.load())data->limited=true;
  closedir(dir);
}
static bool find(){
  data->matchCount=data->visited=0;data->limited=data->scanError=false;
  walk("/",0);
  snprintf(data->message,sizeof(data->message),"%u matches, %u entries scanned%s%s%s.",data->matchCount,data->visited,stop.load()?" (stopped)":data->limited?" (limit reached)":"",data->scanError?" - some entries unavailable":"","");
  return !data->scanError||data->matchCount;
}
// CSV reader: quote doubling, comma and CRLF/LF, strict bounded fields/columns.
enum class Csv:uint8_t {Row,End,Error};
static Csv csvRow(FILE*f,char row[MAX_COLS][FIELD],unsigned &cols){
  memset(row,0,MAX_COLS*FIELD);cols=0;unsigned pos=0;bool quoted=false,afterQuote=false,any=false;
  for(;;){
    int c=fgetc(f);
    if(c==EOF){if(ferror(f)||quoted)return Csv::Error;if(!any)return Csv::End;cols++;return Csv::Row;}
    any=true;
    if(quoted){
      if(c=='"'){int q=fgetc(f);if(q=='"')c='"';else{quoted=false;afterQuote=true;if(q!=EOF)ungetc(q,f);else if(ferror(f))return Csv::Error;continue;}}
      else if(c=='\r'||c=='\n')c=' ';
    }else{
      if(c==','||c=='\n'||c=='\r'){
        if(++cols>MAX_COLS)return Csv::Error;
        if(c==','){if(cols>=MAX_COLS)return Csv::Error;pos=0;afterQuote=false;continue;}
        if(c=='\r'){int q=fgetc(f);if(q!=EOF&&q!='\n')ungetc(q,f);else if(ferror(f))return Csv::Error;}
        return Csv::Row;
      }
      if(afterQuote)return Csv::Error;
      if(c=='"'){if(pos)return Csv::Error;quoted=true;continue;}
    }
    if(c<32||c==127||pos>=FIELD-1||cols>=MAX_COLS)return Csv::Error;
    row[cols][pos++]=char(c);
  }
}
static bool csvField(FILE*f,const char*s){
  if(fputc('"',f)==EOF)return false;
  for(;*s;++s){if(*s=='"'&&fputc('"',f)==EOF)return false;if(fputc((unsigned char)*s,f)==EOF)return false;}
  return fputc('"',f)!=EOF;
}
static bool csvWriteRow(FILE*f,const char*const*fields,unsigned n){
  for(unsigned i=0;i<n;++i){if(i&&fputc(',',f)==EOF)return false;if(!csvField(f,fields[i]))return false;}
  return fputc('\n',f)!=EOF;
}
static bool validField(const char*s,size_t cap){size_t n=strnlen(s,cap);if(n>=cap)return false;for(size_t i=0;i<n;++i)if((uint8_t)s[i]<32||(uint8_t)s[i]==127)return false;return true;}
static bool assignContact(Contact &c,const char*name,const char*email,const char*mesh,const char*note){
  if(!name[0]||!validField(name,sizeof(c.name))||!validField(email,sizeof(c.email))||!validField(mesh,sizeof(c.mesh))||!validField(note,sizeof(c.note)))return false;
  storage::copy(c.name,sizeof(c.name),name);storage::copy(c.email,sizeof(c.email),email);storage::copy(c.mesh,sizeof(c.mesh),mesh);storage::copy(c.note,sizeof(c.note),note);return true;
}
static bool readBook(){
  char path[storage::PATH+16];if(!storage::fullPath(path,sizeof(path),"/CroS-contacts.csv"))return false;
  FILE*f=fopen(path,"rb");if(!f){msg(errno==ENOENT?"No saved contacts yet. Add a contact and Save.":"Could not open contacts.");return false;}
  memset(&data->bookStage,0,sizeof(Book));char row[MAX_COLS][FIELD];unsigned cols=0;
  bool ok=csvRow(f,row,cols)==Csv::Row&&cols==4&&!strcmp(row[0],"Name")&&!strcmp(row[1],"Email")&&!strcmp(row[2],"Mesh")&&!strcmp(row[3],"Notes");
  while(ok){
    Csv state=csvRow(f,row,cols);if(state==Csv::End)break;
    if(state!=Csv::Row||cols!=4||data->bookStage.count==CONTACT_CAP){ok=false;break;}
    ok=assignContact(data->bookStage.item[data->bookStage.count],row[0],row[1],row[2],row[3]);
    if(ok)++data->bookStage.count;
  }
  if(fclose(f)!=0)ok=false;
  if(ok){data->contacts=data->bookStage;msg("Contacts loaded.");}else msg("Invalid contacts CSV or too many rows. Current contacts retained.");
  return ok;
}
static bool validSheetPath(const char *p){
  if(!storage::safeRelative(p)||!strcmp(p,"/"))return false;
  const char*ext=strrchr(p,'.');return ext&&!strcasecmp(ext,".csv")&&strcasecmp(p,"/CroS-contacts.csv")!=0;
}
static bool readSheet(){
  char path[storage::PATH+16];if(!validSheetPath(data->path)||!storage::fullPath(path,sizeof(path),data->path)){msg("Use a valid .csv path on Ext Disk.");return false;}
  FILE*f=fopen(path,"rb");if(!f){msg("Could not open that CSV. Current sheet retained.");return false;}
  memset(&data->sheetStage,0,sizeof(Sheet));char row[MAX_COLS][FIELD];unsigned cols=0,r=0;bool ok=true;
  for(;;){
    auto state=csvRow(f,row,cols);if(state==Csv::End)break;
    if(state!=Csv::Row||r>=crowFieldCalc::ROWS||cols>crowFieldCalc::COLS){ok=false;break;}
    for(unsigned c=0;c<cols;++c){
      if(!validField(row[c],crowFieldCalc::CELL)){ok=false;break;}
      storage::copy(data->sheetStage.cells[r][c],crowFieldCalc::CELL,row[c]);
    }
    if(!ok)break;++r;
  }
  if(fclose(f)!=0)ok=false;
  if(ok){data->sheet=data->sheetStage;msg("CSV loaded.");}else msg("CSV exceeds 12 rows, 6 columns or cell limits, or is malformed. Sheet unchanged.");
  return ok;
}
static bool unused(const char*p){struct stat st{};return stat(p,&st)!=0&&errno==ENOENT;}
static bool syncClose(FILE*f){bool ok=fflush(f)==0;if(fsync(fileno(f))!=0)ok=false;if(fclose(f)!=0)ok=false;return ok;}
static bool exportFile(bool contacts){
  const char*relative=contacts?"/CroS-contacts.csv":data->path;
  char dest[storage::PATH+16],tmp[storage::PATH+24],bak[storage::PATH+24];
  if((!contacts&&!validSheetPath(relative))||!storage::fullPath(dest,sizeof(dest),relative)){msg("Invalid CSV filename.");return false;}
  snprintf(tmp,sizeof(tmp),"%s.tmp",dest);snprintf(bak,sizeof(bak),"%s.bak",dest);
  // Do not overwrite recovery artifacts or a directory.
  if(!unused(tmp)||!unused(bak)){msg("A .tmp or .bak file exists. Check it in Ext Disk before saving.");return false;}
  struct stat st{};bool exists=stat(dest,&st)==0;if(exists&&!S_ISREG(st.st_mode)){msg("Destination is not a file.");return false;}
  if(!exists&&errno!=ENOENT){msg("Unable to check destination.");return false;}
  int fd=open(tmp,O_WRONLY|O_CREAT|O_EXCL,0666);if(fd<0){msg("Cannot create temporary CSV.");return false;}
  FILE*f=fdopen(fd,"wb");if(!f){close(fd);unlink(tmp);msg("Cannot open temporary CSV.");return false;}
  bool ok=true;
  if(contacts){
    const char*head[]={"Name","Email","Mesh","Notes"};ok=csvWriteRow(f,head,4);
    for(unsigned i=0;ok&&i<data->contacts.count;++i){auto &c=data->contacts.item[i];const char*fields[]={c.name,c.email,c.mesh,c.note};ok=csvWriteRow(f,fields,4);}
  }else{
    for(unsigned r=0;ok&&r<crowFieldCalc::ROWS;++r){const char*fields[MAX_COLS];for(unsigned c=0;c<crowFieldCalc::COLS;++c)fields[c]=data->sheet.cells[r][c];ok=csvWriteRow(f,fields,crowFieldCalc::COLS);}
  }
  if(!syncClose(f))ok=false;
  if(!ok){unlink(tmp);msg("CSV write failed; old file retained.");return false;}
  if(exists&&rename(dest,bak)!=0){unlink(tmp);msg("Cannot back up old CSV.");return false;}
  if(rename(tmp,dest)!=0){
    bool restored=!exists||rename(bak,dest)==0;if(restored)unlink(tmp);
    msg(restored?"Save failed; previous file retained.":"Save failed; recover the .bak or .tmp in Ext Disk.");return false;
  }
  if(exists&&unlink(bak)!=0)msg("Saved, but previous .bak could not be removed.");
  else msg(contacts?"Contacts saved to /CroS-contacts.csv.":"Spreadsheet CSV saved.");
  return true;
}
static void put16(uint8_t*p,uint16_t v){p[0]=v;p[1]=v>>8;}
static void put32(uint8_t*p,uint32_t v){put16(p,v);put16(p+2,v>>16);}
static void waveHeader(uint8_t*h,uint32_t n){
  memset(h,0,44);memcpy(h,"RIFF",4);put32(h+4,36+n);memcpy(h+8,"WAVEfmt ",8);put32(h+16,16);
  put16(h+20,1);put16(h+22,1);put32(h+24,RATE);put32(h+28,RATE*2);put16(h+32,2);put16(h+34,16);memcpy(h+36,"data",4);put32(h+40,n);
}
#if CROW_FIELD_RECORDER
static bool record(){
  samples.store(0);peak.store(0);
  char rel[48],dest[storage::PATH+16],tmp[storage::PATH+24];
  int fd=-1;
  for(unsigned i=1;i<=9999&&!stop.load();++i){
    snprintf(rel,sizeof(rel),"/Recording%04u.wav",i);
    if(!storage::fullPath(dest,sizeof(dest),rel))break;
    snprintf(tmp,sizeof(tmp),"%s.part",dest);
    if(!unused(dest))continue;
    fd=open(tmp,O_WRONLY|O_CREAT|O_EXCL,0666);
    if(fd>=0)break;if(errno!=EEXIST)break;
    if(i%64==0)vTaskDelay(1);
  }
  if(fd<0){msg("Cannot create recording file (or stopped before start).");return false;}
  FILE*f=fdopen(fd,"wb");if(!f){close(fd);unlink(tmp);msg("Cannot open recording file.");return false;}
  i2s_chan_handle_t rx=nullptr;
  i2s_chan_config_t channel=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0,I2S_ROLE_MASTER);
  channel.dma_desc_num=4;channel.dma_frame_num=320;
  esp_err_t rc=i2s_new_channel(&channel,nullptr,&rx);
  bool enabled=false,ok=rc==ESP_OK;
  i2s_pdm_rx_config_t cfg{};
  i2s_pdm_rx_clk_config_t clock=I2S_PDM_RX_CLK_DEFAULT_CONFIG(RATE);
  i2s_pdm_rx_slot_config_t slot=I2S_PDM_RX_SLOT_PCM_FMT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_MONO);
  cfg.clk_cfg=clock;cfg.slot_cfg=slot;
  cfg.gpio_cfg.clk=(gpio_num_t)CROW_MIC_CLK;
#if defined(SOC_I2S_PDM_MAX_RX_LINES) && SOC_I2S_PDM_MAX_RX_LINES>1
  for(auto &pin:cfg.gpio_cfg.dins)pin=I2S_GPIO_UNUSED;
#endif
  cfg.gpio_cfg.din=(gpio_num_t)CROW_MIC_DIN;
  if(ok){rc=i2s_channel_init_pdm_rx_mode(rx,&cfg);ok=rc==ESP_OK;}
  if(ok){rc=i2s_channel_enable(rx);ok=enabled=rc==ESP_OK;}
  uint8_t wav[44];waveHeader(wav,0);
  if(ok)ok=fwrite(wav,1,sizeof(wav),f)==sizeof(wav);
  if(!ok)snprintf(data->message,sizeof(data->message),"Microphone setup/file error (%s). No recording saved.",esp_err_to_name(rc));
  int16_t pcm[512];unsigned misses=0;
  while(ok&&!stop.load()&&samples.load()<MAX_SAMPLES){
    size_t got=0;uint32_t rem=MAX_SAMPLES-samples.load();size_t want=rem>512?sizeof(pcm):rem*2;
    rc=i2s_channel_read(rx,pcm,want,&got,200);
    if(rc!=ESP_OK||got==0||got>want||(got&1)){if(++misses>=5){ok=false;msg("Microphone read failed.");}continue;}
    misses=0;uint32_t high=0;
    for(size_t i=0;i<got/2;++i){int32_t v=pcm[i];uint32_t a=v<0?-v:v;if(a>high)high=a;}
    if(fwrite(pcm,1,got,f)!=got){ok=false;msg("Card write failed.");break;}
    samples.fetch_add(got/2);peak.store(high);
  }
  if(enabled)i2s_channel_disable(rx);
  if(rx)i2s_del_channel(rx);
  uint32_t n=samples.load()*2;
  if(ok&&n){waveHeader(wav,n);ok=fseek(f,0,SEEK_SET)==0&&fwrite(wav,1,sizeof(wav),f)==sizeof(wav);}
  if(!syncClose(f))ok=false;
  if(ok&&n&&unused(dest)&&rename(tmp,dest)==0){
    storage::copy(data->lastWave,sizeof(data->lastWave),rel);
    snprintf(data->message,sizeof(data->message),"Saved %s (%.1f s).",rel,double(n)/2/RATE);
    return true;
  }
  if(ok&&n){msg("Could not finish recording; complete .part may be recoverable.");}else{unlink(tmp);if(!data->message[0])msg("No recording saved.");}
  return false;
}
#else
static bool record(){msg("PDM microphone driver not available in this build.");return false;}
#endif
static void process(){
  data->ok=false;data->message[0]=0;
  switch(job){
    case Job::Find:data->ok=find();break;
    case Job::ReadBook:data->ok=readBook();break;
    case Job::WriteBook:data->ok=exportFile(true);break;
    case Job::ReadSheet:data->ok=readSheet();break;
    case Job::WriteSheet:data->ok=exportFile(false);break;
    case Job::Record:data->ok=record();break;
  }
  if(!data->message[0])msg("Operation failed; check Ext Disk.");
}
static void task(void*){
  process();
  if(job==Job::Record)crowSound::recordingActive.store(false);
  storage::appLease.store(false);
  phase.store(Phase::Done);
  vTaskDelete(nullptr);
}
static bool available(){return phase.load()==Phase::Idle&&storage::ui.mounted&&!storage::ui.lockedOut&&!storage::blocked();}
static bool submit(Job j){
  if(!data||!available())return false;
  if(j==Job::Record){
    if(!CROW_FIELD_RECORDER||crowSound::playing.load()||crowSound::radioActive.load()||crowSound::doomActive.load())return false;
    crowSound::recordingActive.store(true);samples.store(0);peak.store(0);
  }
  job=j;stop.store(false);storage::appLease.store(true);phase.store(Phase::Working);
  // Find may recursively walk at most 5 directory levels. Only allocate this
  // internal task stack for a job, not at boot.
  unsigned stack=j==Job::Find?10240:8192;
  if(xTaskCreate(task,"cros-field",stack,nullptr,1,nullptr)!=pdPASS){
    phase.store(Phase::Idle);storage::appLease.store(false);
    if(j==Job::Record)crowSound::recordingActive.store(false);
    return false;
  }
  return true;
}
} // namespace crowFieldData
