#pragma once
#include <nvs.h>
#include <mbedtls/gcm.h>
#include <mbedtls/md.h>
#include <mbedtls/pkcs5.h>
#include <esp_random.h>
#include <stddef.h>

// Explicit allowlist of CroS NVS keys. This is not a flash/partition image.
// The schema/order is fixed by the CROSBAK1 format. No secrets go to disk
// outside authenticated AES-256-GCM ciphertext; never log the passphrase.
namespace crowBackup {
enum class Kind:uint8_t{Byte,Blob,String};
struct Key{const char*ns,*name;Kind kind;uint16_t max;};
static constexpr Key keys[]={
  {"crow-ui","wall52",Kind::Byte,1},{"crow-ui","texture52",Kind::Byte,1},
  {"crow-bright","level",Kind::Byte,1},{"crow-input","osk",Kind::Byte,1},{"crow-input","uk",Kind::Byte,1},
  {"cros-access","flags",Kind::Byte,1},{"cros-access","saver",Kind::Byte,1},{"cros-access","saver-v2",Kind::Blob,2},
  {"cros-startup","flags",Kind::Byte,1},{"cros-share","startup",Kind::Byte,1},
  {"crow-sound","v1",Kind::Blob,4},{"cros-packages","enabled",Kind::Blob,4},
  {"crow-wifi","profile",Kind::Blob,98},
  {"crow-mail","profile",Kind::Blob,456},
  {"crow-mesh","node",Kind::String,256},{"crow-mesh","radio",Kind::Blob,512},{"crow-mesh","channels",Kind::Blob,4096},
  {"crow-mesh","defaultchan",Kind::Blob,512},{"crow-mesh","routing",Kind::Blob,4096},
  {"crow-bt","auto",Kind::Byte,1},{"crow-bt","peer",Kind::Blob,512},
  {"cros-weather","city",Kind::Blob,72},{"crow-calendar","events",Kind::Blob,3332},
  {"crow-radio","p0",Kind::String,512},{"crow-radio","p1",Kind::String,512},{"crow-radio","p2",Kind::String,512}
};
static constexpr unsigned KEY_COUNT=sizeof(keys)/sizeof(keys[0]),SLOTS=8,ITERATIONS=150000;
static constexpr size_t LIMIT=16384;
struct Header{char magic[8];uint8_t salt[16],nonce[12];uint32_t length;uint8_t tag[16];};
static_assert(sizeof(Header)==56&&offsetof(Header,tag)==40,"Backup header layout");
struct Bytes{uint8_t*p=nullptr;size_t n=0;};
static std::atomic<unsigned> slotMask{0};
static void wipe(void*p,size_t n){volatile uint8_t*q=(volatile uint8_t*)p;while(n--)*q++=0;}
static Bytes allocate(){return {(uint8_t*)heap_caps_malloc(LIMIT,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT),0};}
static void freeBytes(Bytes&b){if(b.p){wipe(b.p,LIMIT);heap_caps_free(b.p);}b={};}
static bool validLength(const Key&k,size_t len){return len<=k.max&&(k.kind!=Kind::Byte||len<=1);}
static bool readKey(const Key&k,uint8_t*out,size_t&len){
  len=0;nvs_handle_t h{};esp_err_t err=nvs_open(k.ns,NVS_READONLY,&h);
  if(err==ESP_ERR_NVS_NOT_FOUND)return true;if(err!=ESP_OK)return false;
  size_t cap=k.max;err=k.kind==Kind::Byte?nvs_get_u8(h,k.name,out):
    k.kind==Kind::Blob?nvs_get_blob(h,k.name,out,&cap):nvs_get_str(h,k.name,(char*)out,&cap);
  nvs_close(h);
  if(err==ESP_ERR_NVS_NOT_FOUND)return true;if(err!=ESP_OK)return false;
  len=k.kind==Kind::Byte?1:cap;return validLength(k,len);
}
static bool writeKey(const Key&k,const uint8_t*p,size_t n){
  nvs_handle_t h{};esp_err_t e=nvs_open(k.ns,NVS_READWRITE,&h);if(e!=ESP_OK)return false;
  if(!n){e=nvs_erase_key(h,k.name);if(e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;}
  else if(k.kind==Kind::Byte)e=nvs_set_u8(h,k.name,*p);
  else if(k.kind==Kind::Blob)e=nvs_set_blob(h,k.name,p,n);
  else e=nvs_set_str(h,k.name,(const char*)p);
  if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);return e==ESP_OK;
}
static bool snapshot(Bytes&b){
  if(!b.p)return false;b.n=0;
  for(const auto&k:keys){
    if(b.n+2+k.max>LIMIT)return false;size_t n;
    if(!readKey(k,b.p+b.n+2,n))return false;
    b.p[b.n]=(uint8_t)n;b.p[b.n+1]=(uint8_t)(n>>8);b.n+=2+n;
  }return true;
}
static bool parse(const Bytes&b,unsigned*offsets,unsigned*lens){
  size_t pos=0;
  for(unsigned i=0;i<KEY_COUNT;++i){
    if(pos+2>b.n)return false;size_t n=b.p[pos]|((unsigned)b.p[pos+1]<<8);pos+=2;
    if(n>b.n-pos||!validLength(keys[i],n))return false;
    if(n&&keys[i].kind==Kind::String&&(b.p[pos+n-1]!=0||memchr(b.p+pos,0,n-1)))return false;
    offsets[i]=pos;lens[i]=n;pos+=n;
  }return pos==b.n;
}
static bool restore(const Bytes&next,bool&rolledBack){
  unsigned np[KEY_COUNT],nl[KEY_COUNT],op[KEY_COUNT],ol[KEY_COUNT];rolledBack=true;
  if(!parse(next,np,nl))return false;
  Bytes before=allocate();if(!snapshot(before)||!parse(before,op,ol)){freeBytes(before);return false;}
  bool ok=true;unsigned i=0;
  for(;i<KEY_COUNT;++i){
    if(nl[i]==ol[i]&&(!nl[i]||!memcmp(next.p+np[i],before.p+op[i],nl[i])))continue;
    if(!writeKey(keys[i],next.p+np[i],nl[i])){ok=false;break;}
  }
  if(!ok)for(unsigned j=0;j<=i&&j<KEY_COUNT;++j){
    if(nl[j]==ol[j]&&(!nl[j]||!memcmp(next.p+np[j],before.p+op[j],nl[j])))continue;
    if(!writeKey(keys[j],before.p+op[j],ol[j]))rolledBack=false;
  }
  freeBytes(before);return ok;
}
static bool passwordOK(const char*p){size_t n=strlen(p);return n>=12&&n<=64;}
static bool derive(const Header&h,const char*password,uint8_t key[32]){
  return mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256,(const unsigned char*)password,strlen(password),h.salt,sizeof(h.salt),ITERATIONS,32,key)==0;
}
static void randomBytes(uint8_t*p,size_t n){while(n){uint32_t r=esp_random();for(unsigned i=0;i<4&&n;++i,--n){*p++=(uint8_t)r;r>>=8;}}}
static bool encrypt(Header&h,const char*pw,const Bytes&plain,Bytes&cipher){
  if(!passwordOK(pw)||!plain.p||!cipher.p||!plain.n||plain.n>LIMIT)return false;
  memcpy(h.magic,"CROSBAK1",8);h.length=plain.n;randomBytes(h.salt,sizeof(h.salt));randomBytes(h.nonce,sizeof(h.nonce));
  uint8_t key[32]{};mbedtls_gcm_context ctx;mbedtls_gcm_init(&ctx);
  bool ok=derive(h,pw,key)&&mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256)==0&&
    mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,plain.n,h.nonce,sizeof(h.nonce),(const uint8_t*)&h,offsetof(Header,tag),plain.p,cipher.p,sizeof(h.tag),h.tag)==0;
  mbedtls_gcm_free(&ctx);wipe(key,sizeof(key));if(ok)cipher.n=plain.n;return ok;
}
static bool decrypt(const Header&h,const char*pw,const Bytes&cipher,Bytes&plain){
  if(!passwordOK(pw)||memcmp(h.magic,"CROSBAK1",8)||h.length!=cipher.n||!cipher.n||cipher.n>LIMIT||!cipher.p||!plain.p)return false;
  uint8_t key[32]{};mbedtls_gcm_context ctx;mbedtls_gcm_init(&ctx);
  bool ok=derive(h,pw,key)&&mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256)==0&&
    mbedtls_gcm_auth_decrypt(&ctx,cipher.n,h.nonce,sizeof(h.nonce),(const uint8_t*)&h,offsetof(Header,tag),h.tag,sizeof(h.tag),cipher.p,plain.p)==0;
  mbedtls_gcm_free(&ctx);wipe(key,sizeof(key));if(ok)plain.n=cipher.n;else wipe(plain.p,LIMIT);return ok;
}
static bool paths(unsigned slot,char*out,size_t cap){
  if(slot<1||slot>SLOTS)return false;
  int n=snprintf(out,cap,"%s/CroS/Backups/Backup%02u.csb",storage::MOUNT,slot);return n>0&&size_t(n)<cap;
}
static bool dirs(){
  char b[storage::PATH+128];
  for(const char*s:{"/CroS","/CroS/Backups"}){
    snprintf(b,sizeof(b),"%s%s",storage::MOUNT,s);struct stat st{};
    if(stat(b,&st)){if(errno!=ENOENT||mkdir(b,0700))return false;}
    else if(!S_ISDIR(st.st_mode))return false;
  }return true;
}
static void scan(){
  unsigned m=0;char p[storage::PATH+128];struct stat st{};
  if(storage::worker.mounted)for(unsigned i=1;i<=SLOTS;++i)if(paths(i,p,sizeof(p))&&stat(p,&st)==0&&S_ISREG(st.st_mode))m|=1u<<(i-1);
  slotMask.store(m);
}
static bool saveFile(unsigned slot,const Header&h,const Bytes&b){
  char p[storage::PATH+128],temp[storage::PATH+128];
  if(!dirs()||!paths(slot,p,sizeof(p))||!storage::unusedPath(p))return false;
  snprintf(temp,sizeof(temp),"%s/CroS/Backups/.cros-%08lx.part",storage::MOUNT,(unsigned long)esp_random());
  // Use internal aligned DMA bounce memory for SD I/O; payload stays in PSRAM.
  auto*raw=(uint8_t*)heap_caps_malloc(4096+63,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
  if(!raw)return false;auto*buf=(uint8_t*)(((uintptr_t)raw+63)&~uintptr_t(63));
  int fd=::open(temp,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0){heap_caps_free(raw);return false;}
  memcpy(buf,&h,sizeof(h));bool ok=crowUtility::writeBytes(fd,(const char*)buf,sizeof(h));
  for(size_t pos=0;ok&&pos<b.n;){size_t n=b.n-pos;if(n>4096)n=4096;memcpy(buf,b.p+pos,n);ok=crowUtility::writeBytes(fd,(const char*)buf,n);pos+=n;}
  if(fsync(fd))ok=false;if(::close(fd))ok=false;heap_caps_free(raw);
  if(ok&&storage::unusedPath(p)&&rename(temp,p)==0)return true;
  unlink(temp);return false;
}
static bool loadFile(unsigned slot,Header&h,Bytes&b){
  char p[storage::PATH+128];struct stat st{};
  if(!b.p||!paths(slot,p,sizeof(p))||stat(p,&st)||!S_ISREG(st.st_mode)||st.st_size<(off_t)sizeof(h)||st.st_size>(off_t)(sizeof(h)+LIMIT))return false;
  auto*raw=(uint8_t*)heap_caps_malloc(4096+63,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
  if(!raw)return false;auto*buf=(uint8_t*)(((uintptr_t)raw+63)&~uintptr_t(63));
  FILE*f=fopen(p,"rb");if(!f){heap_caps_free(raw);return false;}
  bool ok=fread(buf,1,sizeof(h),f)==sizeof(h);if(ok)memcpy(&h,buf,sizeof(h));
  ok=ok&&!memcmp(h.magic,"CROSBAK1",8)&&h.length>0&&h.length<=LIMIT&&st.st_size==(off_t)(sizeof(h)+h.length);
  for(size_t pos=0;ok&&pos<h.length;){size_t n=h.length-pos;if(n>4096)n=4096;ok=fread(buf,1,n,f)==n;if(ok)memcpy(b.p+pos,buf,n);pos+=n;}
  ok=ok&&fgetc(f)==EOF&&!ferror(f);fclose(f);heap_caps_free(raw);if(ok)b.n=h.length;return ok;
}
static bool job(const storage::Command&q){
  if(!storage::worker.mounted){storage::result(false,"Mount EXT Disk first.");slotMask=0;return false;}
  scan();if(q.name[0]=='L'){storage::result(true,"Backup slots loaded.");return true;}
  if(!passwordOK(q.text)||q.offset<1||q.offset>SLOTS){storage::result(false,"Invalid slot or passphrase (12–64 characters).");return false;}
  Bytes plain=allocate(),cipher=allocate();Header h{};bool ok=false;const char*msg;
  if(!plain.p||!cipher.p)msg="Not enough PSRAM for backup.";
  else if(q.name[0]=='S'){
    if(slotMask.load()&(1u<<(q.offset-1)))msg="Slot already used. Select an empty slot.";
    else if(!snapshot(plain))msg="Could not read saved preferences; no backup created.";
    else if(!encrypt(h,q.text,plain,cipher))msg="Encryption failed; no backup created.";
    else if(!saveFile(q.offset,h,cipher))msg="Could not save backup; existing files retained.";
    else {ok=true;msg="Encrypted backup saved to EXT Disk.";}
  }else if(q.name[0]=='R'){
    if(!loadFile(q.offset,h,cipher)||!decrypt(h,q.text,cipher,plain))msg="Invalid backup or wrong passphrase. Nothing restored.";
    else {bool rolled=true;ok=restore(plain,rolled);msg=ok?"Settings restored. Restarting...":rolled?"Restore failed. Previous settings retained.":"Restore failed; rollback incomplete. Keep backup and retry.";}
  }else msg="Unknown backup operation.";
  freeBytes(plain);freeBytes(cipher);wipe(&h,sizeof(h));scan();storage::result(ok,msg);return ok;
}

// UI: one slot at a time, separate confirmation for restoration, no cleartext
// persisted. All filesystem and NVS work uses the shared storage queue.
static lv_obj_t *win=nullptr,*status=nullptr,*slotBtn=nullptr,*pass=nullptr,*again=nullptr,*createBtn=nullptr,*restoreBtn=nullptr,*refreshBtn=nullptr,*confirmWin=nullptr;
static crowUtilityUI::Keys keyboard;
static unsigned slot=1,seen=0;
static bool pending=false,restoring=false,refreshNeeded=false,wasMounted=false;
static lv_obj_t* button(lv_obj_t*p,const char*s,int x,int y,int w,int h,lv_event_cb_t cb,void*d=nullptr){return netButton(p,s,x,y,w,h,cb,d);}
static void say(const char*s){if(status)networkLabel(status,s);}
static bool occupied(){return slotMask.load()&(1u<<(slot-1));}
static bool ready(){return storage::ui.mounted&&!storage::blocked()&&!crowUtility::busy()&&!pending;}
static void render(){
  if(!win)return;char b[64];snprintf(b,sizeof(b),"Slot %u of %u  |  %s",slot,SLOTS,!storage::ui.mounted?"No EXT Disk":occupied()?"Saved":"Empty");
  crowUtilityUI::setButton(slotBtn,b);netDisable(slotBtn,pending);netDisable(createBtn,!ready()||occupied());netDisable(restoreBtn,!ready()||!occupied());netDisable(refreshBtn,!ready());
  netDisable(pass,pending);netDisable(again,pending);keyboard.update();
}
static bool queue(char mode,const char*pw=nullptr){
  char name[]={mode,0};if(!ready()||!storage::enqueue(storage::Action::Backup,nullptr,slot,pw,name)){say("Mount EXT Disk and wait for other disk operations.");return false;}
  pending=true;restoring=mode=='R';refreshNeeded=false;
  keyboard.display(false);lv_textarea_set_text(pass,"");lv_textarea_set_text(again,"");
  say(mode=='L'?"Reading backup slots...":mode=='S'?"Encrypting and saving...":"Verifying and restoring...");render();return true;
}
static void cycle(lv_event_t*){if(!pending){slot=slot%SLOTS+1;render();}}
static void create(lv_event_t*){
  const char*p=lv_textarea_get_text(pass);if(!passwordOK(p)){say("Use a strong passphrase of 12–64 characters.");return;}
  if(strcmp(p,lv_textarea_get_text(again))){say("Passphrases do not match.");return;}queue('S',p);
}
static bool restoreSafe(){
  if(!ready()||uiBusy||crowUtility::busy()||crowSuiteNet::busy()||crowDesktopTools::gameActive()||crowCsp::busy()||mesh::pendingId)return false;
  for(auto&i:crowWindows::items)if(i.win&&i.win!=win&&i.win!=confirmWin&&i.win!=crowSystemFolder::window)return false;
  return true;
}
static void confirmDeleted(lv_event_t*e){if(lv_event_get_target(e)==confirmWin)confirmWin=nullptr;}
static void restoreNow(lv_event_t*){
  if(!restoreSafe()){say("Close other apps and wait for pending jobs.");if(confirmWin)lv_obj_del(confirmWin);return;}
  if(confirmWin)lv_obj_del(confirmWin);
  if(queue('R',lv_textarea_get_text(pass))){
    storage::restartPending=true;crowDesktopTools::forceOverlay();
    if(crowDesktopTools::restartOverlay)networkLabel(lv_obj_get_child(crowDesktopTools::restartOverlay,0),"Restoring saved settings...\nDo not switch off.");
  }
}
static void askRestore(lv_event_t*){
  if(!restoreSafe()){say("Close other apps before restoring settings.");return;}
  if(!passwordOK(lv_textarea_get_text(pass))){say("Enter the original backup passphrase.");return;}
  keyboard.display(false);
  if(confirmWin){set_active(confirmWin);return;}
  confirmWin=make_window("Restore System Backup",202,130,620,238);lv_obj_add_event_cb(confirmWin,confirmDeleted,LV_EVENT_DELETE,nullptr);
  crowCoreUI::label(confirmWin,"Restore saved system settings, accounts and channel keys?",14,42,580);
  crowCoreUI::label(confirmWin,"Current saved settings will be replaced. CroS will restart.",14,88,580);
  button(confirmWin,"Cancel",14,173,275,40,[](lv_event_t*){if(confirmWin)lv_obj_del(confirmWin);});
  button(confirmWin,"Restore & Restart",299,173,283,40,restoreNow);
}
static void closeCb(lv_event_t*){if(pending){say("Wait for the backup operation to finish.");return;}if(win)lv_obj_del(win);}
static void deleted(lv_event_t*e){if(lv_event_get_target(e)==win){if(confirmWin)lv_obj_del(confirmWin);win=status=slotBtn=pass=again=createBtn=restoreBtn=refreshBtn=nullptr;keyboard={};}}
static void open(){
  if(win){set_active(win);return;}
  win=make_window_with_close("System Backup",100,24,824,500,closeCb);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  crowCoreUI::label(win,"Encrypted system preferences, accounts and LoRa keys on EXT Disk.",16,40,774);
  slotBtn=button(win,"Backup slot",16,76,450,42,cycle);
  refreshBtn=button(win,"Refresh",476,76,160,42,[](lv_event_t*){queue('L');});
  crowCoreUI::label(win,"Backup passphrase (12–64 characters)",16,128,774);
  pass=crowSuite::field(win,"Passphrase",16,152,774,43,64,true);
  again=crowSuite::field(win,"Repeat passphrase for new backup",16,204,774,43,64,true);
  createBtn=button(win,"Create Backup",16,257,380,44,create);
  restoreBtn=button(win,"Restore Backup...",410,257,380,44,askRestore);
  crowCoreUI::label(win,"/CroS/Backups  •  Choose an unused slot for each backup.\nKeep your passphrase safe. Files, installed CSP packages and chat history are not included.",16,314,774);
  keyboard.setup(win,16,270,774,186,680,84);keyboard.bind(pass);keyboard.bind(again);
  status=crowCoreUI::label(win,"Mount EXT Disk to use System Backup.",16,446,774);
  refreshNeeded=true;seen=storage::backupRevision;render();
}
static void tick(lv_timer_t*){
  if(seen!=storage::backupRevision){seen=storage::backupRevision;bool r=restoring;pending=restoring=false;say(storage::backupMessage);
    if(r){
      if(storage::backupOK){esp_restart();return;}
      storage::restartPending=false;if(crowDesktopTools::restartOverlay){lv_obj_del(crowDesktopTools::restartOverlay);crowDesktopTools::restartOverlay=nullptr;}
    }
  }
  if(wasMounted!=storage::ui.mounted){wasMounted=storage::ui.mounted;refreshNeeded=true;if(!wasMounted)slotMask=0;}
  if(win&&refreshNeeded&&ready())queue('L');
  render();
}
static void begin(){storage::backupJob=job;lv_timer_create(tick,300,nullptr);}
}
