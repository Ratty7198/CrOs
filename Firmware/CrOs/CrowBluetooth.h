#pragma once
// BLE HID central via Arduino's hosted NimBLE backend. No C6 pin or firmware changes.
// Lazily start the host; remember an authenticated/encrypted bonded HID peer and reconnect after boot.
#include "CrowHidReport.h"
#include <Preferences.h>
#include <sdkconfig.h>
#ifndef CROW_BT_HID
#define CROW_BT_HID 1
#endif
#if CROW_BT_HID && defined(CONFIG_ESP_HOSTED_ENABLE_BT_NIMBLE) && defined(CONFIG_NIMBLE_ENABLED) && __has_include(<BLEDevice.h>)
#define CROW_BT_AVAILABLE 1
#include <BLEDevice.h>
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_sm.h"
#include "host/ble_store.h"
#include "os/os_mbuf.h"
#include <esp_random.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#else
#define CROW_BT_AVAILABLE 0
#endif
namespace crowBluetooth {
enum Phase {Off,Starting,Scanning,Results,Connecting,Pairing,Discovering,Connected,Disconnecting,Failed,Unavailable};
static std::atomic<int> phase{CROW_BT_AVAILABLE?Off:Unavailable},err{0},passkey{-1},request{-1};
static std::atomic<unsigned> count{0};
static std::atomic<bool> mouseReady{false},keyboardReady{false},authenticated{false};
static char names[8][80]={};
// UI reads only atomics. The worker owns flash writes and GAP operations.
static std::atomic<bool> remembered{false},autoReconnect{true},paused{false},autoAttempt{false};
static std::atomic<bool> preferenceDirty{false};
static std::atomic<int> saveState{0}; // 1 saved, -1 write error, -2 peer did not bond, -3 forgotten with unpair error
static std::atomic<uint32_t> autoAt{0};
static constexpr int ERR_NO_BOND=-52;
static constexpr uint32_t BOOT_RECONNECT_MS=9000,RETRY_MS=30000;
static bool autoAllowed(){return remembered.load()&&autoReconnect.load()&&!paused.load();}
static bool due(uint32_t now,uint32_t when){return (int32_t)(now-when)>=0;}
static bool idleForAuto(){int p=phase.load();return p==Off||p==Failed;}
static bool wantsAuto(uint32_t now){return autoAllowed()&&idleForAuto()&&due(now,autoAt.load());}
static bool queueAction(int a){int empty=-1;return request.compare_exchange_strong(empty,a);}
static void setAutoReconnect(bool enabled){
 if(!CROW_BT_AVAILABLE)return;
 autoReconnect.store(enabled);preferenceDirty.store(true);
 if(enabled){paused.store(false);autoAt.store(millis()+500);}
}


static const char *status(){
 switch(phase.load()){
 case Off:return remembered.load()?(autoAllowed()?"Saved device: waiting to reconnect.":"Saved device: tap Reconnect."):"Bluetooth off. Scan to start.";
 case Starting:return "Starting hosted Bluetooth...";
 case Scanning:return autoAttempt.load()?"Looking for your remembered device...":"Scanning for BLE keyboards and mice...";
 case Results:return count.load()?"Choose a device to pair.":"No HID devices found. Put it in BLE pairing mode.";
 case Connecting:return autoAttempt.load()?"Reconnecting to saved device...":"Connecting...";
 case Pairing:return "Pairing and encrypting link...";
 case Discovering:return "Discovering HID input reports...";
 case Connected:return "Connected. Tap a text field to type.";
 case Disconnecting:return "Disconnecting...";
 case Failed:return err.load()==ERR_NO_BOND?"Saved bond missing. Scan / Pair again.":autoAllowed()?"Device unavailable. Retrying automatically.":"Bluetooth operation failed. See Serial Monitor.";
 default:return "Hosted NimBLE not enabled in this Arduino build.";
 }
}
static bool busy(){int p=phase.load();return p==Starting||p==Scanning||p==Connecting||p==Pairing||p==Discovering||p==Disconnecting;}
static void scan(){if(CROW_BT_AVAILABLE&&!busy()&&phase.load()!=Connected&&queueAction(100))paused.store(true);}
static void pair(unsigned i){if(phase.load()==Results&&i<count.load())queueAction((int)i);}
static void disconnect(){
 int p=phase.load();if(CROW_BT_AVAILABLE&&(p==Connected||p==Pairing||p==Failed||p==Discovering||p==Connecting||p==Scanning||p==Starting)){
   if(queueAction(101))paused.store(true);
 }
}
static void reconnect(){
 if(CROW_BT_AVAILABLE&&remembered.load()&&!busy()&&phase.load()!=Connected&&queueAction(102))paused.store(false);
}
static void forget(){
 // Disconnect first so the user cannot accidentally delete an active bond.
 if(CROW_BT_AVAILABLE&&remembered.load()&&!busy()&&phase.load()!=Connected&&queueAction(103))paused.store(true);
}
#if CROW_BT_AVAILABLE
static ble_addr_t addresses[8];
static bool keyboardHint[8]={};
static QueueHandle_t reports=nullptr;
static std::atomic<int> connection{-1};
static std::atomic<uint32_t> deadline{0};
static bool initialized=false,attempted=false;
static uint8_t ownType=0;
static bool taskStarted=false;
static Preferences btPrefs;
static bool prefsReady=false;
static constexpr uint32_t PEER_MAGIC=0x42544832; // BTH2
struct RememberedPeer{
 uint32_t magic=0;
 uint8_t type=0,addr[6]={},keyboard=0;
};
static RememberedPeer savedPeer;
static QueueHandle_t rememberedQueue=nullptr;
static ble_addr_t wanted{},foundAddr{};
static std::atomic<bool> targetScan{false},foundTarget{false},scanFinished{false};
static bool validPeer(const RememberedPeer &p){
 if(p.magic!=PEER_MAGIC||p.type>1||p.keyboard>1)return false;
 bool nonzero=false;for(uint8_t b:p.addr)nonzero|=b!=0;return nonzero;
}
static ble_addr_t peerAddress(const RememberedPeer &p){
 ble_addr_t a{};a.type=p.type;memcpy(a.val,p.addr,6);return a;
}
static bool sameIdentity(const ble_addr_t &a,const ble_addr_t &b){
 return (a.type&1)==(b.type&1)&&memcmp(a.val,b.val,6)==0;
}
static void init(){
 prefsReady=btPrefs.begin("crow-bt",false);
 RememberedPeer p{};
 if(prefsReady){
   autoReconnect.store(btPrefs.getUChar("auto",1)!=0);
   if(btPrefs.getBytesLength("peer")==sizeof(p)&&btPrefs.getBytes("peer",&p,sizeof(p))==sizeof(p)&&validPeer(p)){
     savedPeer=p;remembered.store(true);
   }
 }
 autoAt.store(millis()+BOOT_RECONNECT_MS);
 Serial.printf("[BT HID] Remembered peer=%d auto=%d\n",(int)remembered.load(),(int)autoReconnect.load());
#if !defined(CONFIG_BT_NIMBLE_NVS_PERSIST) || !CONFIG_BT_NIMBLE_NVS_PERSIST
 Serial.println("[BT HID] Warning: this SDK does not declare persistent native bond storage.");
#endif
}
static bool storePeer(const RememberedPeer &p){
 if(!prefsReady||btPrefs.putBytes("peer",&p,sizeof(p))!=sizeof(p)){saveState.store(-1);return false;}
 savedPeer=p;remembered.store(validPeer(p));saveState.store(1);
 return true;
}
// Called on the NimBLE host task, only after successful HID subscription.
// Capture peer identity, never key material, and let the worker write NVS.
static void rememberConnected(uint16_t h){
 if(autoAttempt.load())return; // established bond already in flash
 ble_gap_conn_desc desc{};
 if(ble_gap_conn_find(h,&desc)||!desc.sec_state.encrypted||!desc.sec_state.bonded){saveState.store(-2);return;}
 RememberedPeer p{};p.magic=PEER_MAGIC;p.type=desc.peer_id_addr.type&1;
 memcpy(p.addr,desc.peer_id_addr.val,6);p.keyboard=keyboardReady.load()?1:0;
 if(!validPeer(p)||!rememberedQueue||xQueueOverwrite(rememberedQueue,&p)!=pdPASS)saveState.store(-1);
}
static bool nativeBondPresent(){
 ble_store_key_sec key{};key.peer_addr=peerAddress(savedPeer);
 ble_store_value_sec value{};
 int rc=ble_store_read_peer_sec(&key,&value);
 bool ok=rc==0&&value.ltk_present;
 // The bond stays in NimBLE's own NVS store; do not copy or log keys.
 memset(&value,0,sizeof(value));
 return ok;
}
struct Chr {uint16_t def=0,val=0,uuid=0,cccd=0,ref=0;uint8_t prop=0,id=0,type=0;bool active=false;crowHid::Shape shape{};};
static Chr chars[32];static unsigned nc=0,cur=0;
static uint16_t serviceEnd=0,serviceStart=0,mapHandle=0,modeHandle=0;
static uint8_t mapData[768];static size_t mapLen=0;
static crowHid::Map hidMap;
static bool usingBoot=false;
static void fail(int code){
 err.store(code);passkey.store(-1);mouseReady.store(false);keyboardReady.store(false);
 authenticated.store(false);deadline.store(0);targetScan.store(false);phase.store(Failed);
 if(code==ERR_NO_BOND||code==-38)paused.store(true);
 autoAt.store(millis()+RETRY_MS);
 Serial.printf("[BT HID] Failed (%d)\n",code);
 int h=connection.load();if(h>=0)ble_gap_terminate(h,BLE_ERR_REM_USER_CONN_TERM);
}
static uint16_t shortUuid(const ble_uuid_t*u){return u&&u->type==BLE_UUID_TYPE_16?BLE_UUID16(u)->value:0;}
static void resetDiscovery(){
 nc=cur=0;serviceEnd=serviceStart=mapHandle=modeHandle=0;mapLen=0;usingBoot=false;hidMap=crowHid::Map{};
 for(auto &c:chars)c=Chr{};
}
static int gapEvent(ble_gap_event*,void*);
static void subscribeNext(uint16_t);
static void descriptorsNext(uint16_t);
static void referencesNext(uint16_t);
static int subscriptionCb(uint16_t h,const ble_gatt_error*e,ble_gatt_attr*,void*){
 if(connection.load()!=h||phase.load()!=Discovering)return 0;
 if(e->status==0){auto &c=chars[cur];c.active=true;if(c.shape.keyboard())keyboardReady.store(true);if(c.shape.mouse())mouseReady.store(true);}
 else Serial.printf("[BT HID] CCCD failed %d\n",e->status);
 ++cur;subscribeNext(h);return 0;
}
static void subscribeNext(uint16_t h){
 while(cur<nc){
   auto &c=chars[cur];
   if(c.cccd&&(c.prop&BLE_GATT_CHR_PROP_NOTIFY)){
     crowHid::Shape *s=nullptr;crowHid::Shape boot{};
     if(!usingBoot&&c.uuid==0x2A4D&&c.type==1)s=hidMap.find(c.id);
     if(usingBoot&&c.uuid==0x2A22){boot=crowHid::bootKeyboard();s=&boot;}
     if(usingBoot&&c.uuid==0x2A33){boot=crowHid::bootMouse();s=&boot;}
     if(s&&(s->keyboard()||s->mouse())){
       c.shape=*s;uint8_t b[2]={1,0};
       int rc=ble_gattc_write_flat(h,c.cccd,b,2,subscriptionCb,nullptr);
       if(!rc)return;
     }
   }
   ++cur;
 }
 if(keyboardReady.load()||mouseReady.load()){
   rememberConnected(h);
   phase.store(Connected);deadline.store(0);autoAttempt.store(false);
   Serial.printf("[BT HID] Ready: keyboard=%d mouse=%d\n",(int)keyboardReady.load(),(int)mouseReady.load());
 }else fail(-31);
}
static void finishRefs(uint16_t h){
 bool have=false;
 for(unsigned i=0;i<nc;i++){
   auto &c=chars[i];auto*s=c.type==1?hidMap.find(c.id):nullptr;
   if(c.uuid==0x2A4D&&c.cccd&&(c.prop&BLE_GATT_CHR_PROP_NOTIFY)&&s&&(s->keyboard()||s->mouse()))have=true;
 }
 cur=0;
 if(have){subscribeNext(h);return;}
 // If report mode is unsupported, fall back to the standard boot protocol.
 bool boot=false;for(unsigned i=0;i<nc;i++)if(chars[i].cccd&&(chars[i].uuid==0x2A22||chars[i].uuid==0x2A33))boot=true;
 if(!boot||!modeHandle){fail(-30);return;}
 usingBoot=true;uint8_t v=0;
 // HOGP Protocol Mode is normally Write Without Response.
 int rc=ble_gattc_write_no_rsp_flat(h,modeHandle,&v,1);
 if(rc){fail(rc);return;}cur=0;subscribeNext(h);
}
static int refCb(uint16_t h,const ble_gatt_error*e,ble_gatt_attr*a,void*){
 if(connection.load()!=h||phase.load()!=Discovering)return 0;
 if(e->status==0&&a&&a->om&&OS_MBUF_PKTLEN(a->om)>=2){
   uint8_t b[2];if(!os_mbuf_copydata(a->om,0,2,b)){chars[cur].id=b[0];chars[cur].type=b[1];}
 }
 ++cur;referencesNext(h);return 0;
}
static void referencesNext(uint16_t h){
 while(cur<nc){
   if(chars[cur].uuid==0x2A4D&&chars[cur].ref){
     int rc=ble_gattc_read(h,chars[cur].ref,refCb,nullptr);if(!rc)return;
   }++cur;
 }
 finishRefs(h);
}
static int dscCb(uint16_t h,const ble_gatt_error*e,uint16_t,const ble_gatt_dsc*d,void*){
 if(connection.load()!=h||phase.load()!=Discovering)return 0;
 if(e->status==0&&d){
   uint16_t u=shortUuid(&d->uuid.u);
   if(u==0x2902)chars[cur].cccd=d->handle;
   if(u==0x2908)chars[cur].ref=d->handle;
   return 0;
 }
 if(e->status!=BLE_HS_EDONE){fail(e->status);return 0;}
 ++cur;descriptorsNext(h);return 0;
}
static void descriptorsNext(uint16_t h){
 while(cur<nc){
   auto &c=chars[cur];uint16_t end=(cur+1<nc)?chars[cur+1].def-1:serviceEnd;
   if((c.uuid==0x2A22||c.uuid==0x2A33||c.uuid==0x2A4D)&&c.val<end){
     int rc=ble_gattc_disc_all_dscs(h,c.val,end,dscCb,nullptr);if(!rc)return;
   }++cur;
 }
 cur=0;referencesNext(h);
}
static int mapCb(uint16_t h,const ble_gatt_error*e,ble_gatt_attr*a,void*){
 if(connection.load()!=h||phase.load()!=Discovering)return 0;
 if(e->status==0&&a&&a->om){
   size_t n=OS_MBUF_PKTLEN(a->om);
   if(a->offset+n>sizeof(mapData)){fail(-32);return 0;}
   if(os_mbuf_copydata(a->om,0,n,mapData+a->offset)){fail(-33);return 0;}
   if(mapLen<a->offset+n)mapLen=a->offset+n;
   return 0;
 }
 if(e->status==BLE_HS_EDONE&&!crowHid::parse(hidMap,mapData,mapLen))hidMap=crowHid::Map{};
 else if(e->status!=BLE_HS_EDONE)hidMap=crowHid::Map{};
 cur=0;descriptorsNext(h);return 0;
}
static int chrCb(uint16_t h,const ble_gatt_error*e,const ble_gatt_chr*c,void*){
 if(connection.load()!=h||phase.load()!=Discovering)return 0;
 if(e->status==0&&c){
   if(nc>=32){fail(-34);return 0;}
   auto &r=chars[nc++];r.def=c->def_handle;r.val=c->val_handle;r.uuid=shortUuid(&c->uuid.u);r.prop=c->properties;
   if(r.uuid==0x2A4B)mapHandle=r.val;
   if(r.uuid==0x2A4E)modeHandle=r.val;
   return 0;
 }
 if(e->status!=BLE_HS_EDONE){fail(e->status);return 0;}
 cur=0;if(mapHandle&&!ble_gattc_read_long(h,mapHandle,0,mapCb,nullptr))return 0;
 descriptorsNext(h);return 0;
}
static int svcCb(uint16_t h,const ble_gatt_error*e,const ble_gatt_svc*s,void*){
 if(connection.load()!=h||phase.load()!=Discovering)return 0;
 if(e->status==0&&s){if(!serviceStart){serviceStart=s->start_handle;serviceEnd=s->end_handle;}return 0;}
 if(e->status!=BLE_HS_EDONE||!serviceStart){fail(e->status==BLE_HS_EDONE?-35:e->status);return 0;}
 int rc=ble_gattc_disc_all_chrs(h,serviceStart,serviceEnd,chrCb,nullptr);if(rc)fail(rc);return 0;
}
static void discover(uint16_t h){
 passkey.store(-1);resetDiscovery();phase.store(Discovering);deadline.store(millis()+25000);
 ble_uuid16_t uuid=BLE_UUID16_INIT(0x1812);
 int rc=ble_gattc_disc_svc_by_uuid(h,&uuid.u,svcCb,nullptr);if(rc)fail(rc);
}
static void advertisement(const ble_gap_disc_desc &d){
 bool hid=false,kbd=false;char name[48]={};
 for(unsigned p=0;p<d.length_data;){
   unsigned n=d.data[p++];if(!n||p+n>d.length_data)break;
   uint8_t t=d.data[p++];--n;const uint8_t *v=d.data+p;
   if(t==2||t==3)for(unsigned i=0;i+1<n;i+=2)if(v[i]==0x12&&v[i+1]==0x18)hid=true;
   if(t==0x19&&n>=2){unsigned a=v[0]|v[1]<<8;if((a&0xFFC0)==0x03C0)hid=true;if(a==0x03C1)kbd=true;}
   if(t==8||t==9){unsigned l=n<sizeof(name)-1?n:sizeof(name)-1;for(unsigned i=0;i<l;i++)name[i]=(v[i]>=32&&v[i]<127)?v[i]:'?';name[l]=0;}
   p+=n;
 }
 // Recognisable names also allow discovery if the HID UUID is not advertised.
 char lower[48];for(unsigned j=0;j<sizeof(lower);j++)lower[j]=(name[j]>='A'&&name[j]<='Z')?name[j]+32:name[j];
 if(strstr(lower,"keyboard")){hid=true;kbd=true;}
 if(strstr(lower,"mouse")||strstr(lower,"trackpad"))hid=true;
 // Merge scan responses with a previously seen HID advertisement.
 unsigned n=count.load(),i=0;for(;i<n;i++)if(addresses[i].type==d.addr.type&&!memcmp(addresses[i].val,d.addr.val,6))break;
 if(i==n){
   if(!hid||n>=8)return;
   addresses[i]=d.addr;keyboardHint[i]=kbd;
 }
 if(kbd)keyboardHint[i]=true;
 if(i<n&&!name[0])return;
 snprintf(names[i],sizeof(names[i]),"%s  %02X:%02X:%02X:%02X:%02X:%02X",name[0]?name:"BLE HID",
   d.addr.val[5],d.addr.val[4],d.addr.val[3],d.addr.val[2],d.addr.val[1],d.addr.val[0]);
 if(i==n)count.store(n+1);
}
static int gapEvent(ble_gap_event*e,void*){
 switch(e->type){
 case BLE_GAP_EVENT_DISC:
   if(phase.load()==Scanning){
     if(targetScan.load()){
       if(!foundTarget.load()&&sameIdentity(e->disc.addr,wanted)){foundAddr=e->disc.addr;foundTarget.store(true);}
     }else advertisement(e->disc);
   }break;
 case BLE_GAP_EVENT_DISC_COMPLETE:
   if(phase.load()==Scanning){
     deadline.store(0);
     if(targetScan.load())scanFinished.store(true);
     else{phase.store(Results);Serial.printf("[BT HID] Found %u HID devices\n",count.load());}
   }break;
 case BLE_GAP_EVENT_CONNECT:
   if(phase.load()!=Connecting){
     // Late completion after user cancel: never activate an unintended link.
     if(!e->connect.status)ble_gap_terminate(e->connect.conn_handle,BLE_ERR_REM_USER_CONN_TERM);
     break;
   }
   if(e->connect.status){fail(e->connect.status);break;}
   connection.store(e->connect.conn_handle);phase.store(Pairing);deadline.store(millis()+60000);
   {int rc=ble_gap_security_initiate(e->connect.conn_handle);if(rc&&rc!=BLE_HS_EALREADY)fail(rc);}break;
 case BLE_GAP_EVENT_PASSKEY_ACTION:
   // Auto reconnect must use the existing bond, not accept fresh pairing.
   if(autoAttempt.load()){fail(ERR_NO_BOND);break;}
   if(e->passkey.params.action==BLE_SM_IOACT_DISP){
     ble_sm_io io{};io.action=BLE_SM_IOACT_DISP;io.passkey=esp_random()%1000000;
     passkey.store(io.passkey);int rc=ble_sm_inject_io(e->passkey.conn_handle,&io);if(rc)fail(rc);
   }else fail(-36);
   break;
 case BLE_GAP_EVENT_ENC_CHANGE:
   if(phase.load()==Pairing){
     ble_gap_conn_desc d{};
     if(!ble_gap_conn_find(e->enc_change.conn_handle,&d)&&d.sec_state.encrypted){
       if(autoAttempt.load()&&(!d.sec_state.bonded||!sameIdentity(d.peer_id_addr,wanted))){fail(ERR_NO_BOND);break;}
       authenticated.store(d.sec_state.authenticated);discover(e->enc_change.conn_handle);
     }
     else fail(autoAttempt.load()?ERR_NO_BOND:(e->enc_change.status?e->enc_change.status:-37));
   }break;
 case BLE_GAP_EVENT_DISCONNECT:
   if(connection.load()<0||connection.load()!=e->disconnect.conn.conn_handle)break;
   {int old=phase.load();
   connection.store(-1);authenticated.store(false);passkey.store(-1);keyboardReady.store(false);mouseReady.store(false);deadline.store(0);
   if(old!=Failed){phase.store(Off);autoAt.store(millis()+(old==Connected?2500:RETRY_MS));}
   autoAttempt.store(false);}

   Serial.println("[BT HID] Disconnected");break;
 case BLE_GAP_EVENT_NOTIFY_RX:
   if(phase.load()==Connected&&connection.load()==e->notify_rx.conn_handle&&reports){
     size_t n=OS_MBUF_PKTLEN(e->notify_rx.om);uint8_t data[128];if(!n||n>sizeof(data)||os_mbuf_copydata(e->notify_rx.om,0,n,data))break;
     for(unsigned i=0;i<nc;i++)if(chars[i].active&&chars[i].val==e->notify_rx.attr_handle){
       crowHid::Input in;if(crowHid::decode(chars[i].shape,data,n,in))xQueueSend(reports,&in,0);break;
     }
   }break;
 default:break;
 }
 return 0;
}
static bool ensureInitialized(){
 if(initialized)return true;
 if(attempted){fail(-38);return false;}
 attempted=true;phase.store(Starting);Serial.println("[BT HID] Starting hosted NimBLE (no C6 reset requested)");
 BLEDevice::init("CrowPanel");
 initialized=ble_hs_synced()&&(ble_hs_id_infer_auto(0,&ownType)==0);
 if(!initialized){fail(-38);return false;}
 ble_hs_cfg.sm_io_cap=BLE_HS_IO_DISPLAY_ONLY;ble_hs_cfg.sm_bonding=1;ble_hs_cfg.sm_sc=1;
 ble_hs_cfg.sm_mitm=0;
 ble_hs_cfg.sm_our_key_dist=BLE_SM_PAIR_KEY_DIST_ENC|BLE_SM_PAIR_KEY_DIST_ID;
 ble_hs_cfg.sm_their_key_dist=BLE_SM_PAIR_KEY_DIST_ENC|BLE_SM_PAIR_KEY_DIST_ID;
 return true;
}
static void beginScan(bool targeted){
 count.store(0);memset(names,0,sizeof(names));err.store(0);passkey.store(-1);
 autoAttempt.store(targeted);foundTarget.store(false);scanFinished.store(false);targetScan.store(targeted);
 phase.store(Scanning);ble_gap_disc_params p{};p.passive=0;p.filter_duplicates=0;
 p.itvl=0x50;p.window=0x30;deadline.store(millis()+8500);
 int rc=ble_gap_disc(ownType,6000,&p,gapEvent,nullptr);if(rc)fail(rc);
}
static void beginConnection(const ble_addr_t &address,bool keyboard,bool automatic){
 mouseReady.store(false);keyboardReady.store(false);passkey.store(-1);err.store(0);authenticated.store(false);
 autoAttempt.store(automatic);ble_hs_cfg.sm_mitm=keyboard?1:0;
 xQueueReset(reports);phase.store(Connecting);deadline.store(millis()+16000);
 int rc=ble_gap_connect(ownType,&address,12000,nullptr,gapEvent,nullptr);if(rc)fail(rc);
}
static void beginSaved(){
 if(connection.load()>=0||!remembered.load()||!validPeer(savedPeer))return;
 if(!ensureInitialized())return;
 wanted=peerAddress(savedPeer);
 if(!nativeBondPresent()){fail(ERR_NO_BOND);return;}
 // Try a short identity-matched scan first for privacy-enabled devices.
 // Never select a peer based on its advertised name alone.
 beginScan(true);
}
static void finishTargetScan(){
 bool found=foundTarget.load();
 ble_addr_t peer=found?foundAddr:wanted;
 bool wasFinished=scanFinished.load();
 targetScan.store(false);
 // Set Connecting before cancellation to ignore any completion callback.
 phase.store(Connecting);deadline.store(0);
 if(!wasFinished){
   int rc=ble_gap_disc_cancel();
   if(rc&&rc!=BLE_HS_EALREADY){fail(rc);return;}
 }
 beginConnection(peer,savedPeer.keyboard!=0,true);
}
static void cancelConnection(){
 int old=phase.load();phase.store(Disconnecting);autoAttempt.store(false);targetScan.store(false);
 passkey.store(-1);mouseReady.store(false);keyboardReady.store(false);deadline.store(0);
 int h=connection.load();
 if(h>=0){
   int rc=ble_gap_terminate(h,BLE_ERR_REM_USER_CONN_TERM);
   if(rc)fail(rc);else deadline.store(millis()+5000);
 }else{
   if(old==Scanning)ble_gap_disc_cancel();else if(old==Connecting)ble_gap_conn_cancel();
   phase.store(Off);
 }
}
static void forgetSaved(){
 if(!remembered.load()||connection.load()>=0)return;
 int rc=0;
 if(ensureInitialized()){
   auto peer=peerAddress(savedPeer);rc=ble_gap_unpair(&peer);
 }else rc=-38;
 RememberedPeer empty{};
 if(storePeer(empty)){
   if(rc){saveState.store(-3);Serial.printf("[BT HID] Profile cleared; native unpair result %d\n",rc);}
   else Serial.println("[BT HID] Saved device and bond forgotten.");
 }
 phase.store(Off);autoAttempt.store(false);
}
// Single worker owns all preferences, requests, retry deadlines and radio calls.
// Pass now in tests so we can exercise the state machine without a live task.
static void workerStep(){
 RememberedPeer p{};
 if(rememberedQueue&&xQueueReceive(rememberedQueue,&p,0)==pdTRUE&&validPeer(p)){
   if(storePeer(p)){paused.store(false);Serial.println("[BT HID] Bonded device remembered for next boot.");}
 }
 if(preferenceDirty.exchange(false)){
   if(!prefsReady||btPrefs.putUChar("auto",autoReconnect.load()?1:0)!=1)saveState.store(-1);
 }
 int a=request.exchange(-1);
 if(a==100&&phase.load()!=Connected&&!busy()){
   paused.store(true);
   if(connection.load()>=0){fail(-39);return;}
   if(ensureInitialized())beginScan(false);
 }else if(a>=0&&a<8&&phase.load()==Results&&(unsigned)a<count.load()){
   paused.store(true);beginConnection(addresses[a],keyboardHint[a],false);
 }else if(a==101){
   paused.store(true);cancelConnection();
 }else if(a==102&&!busy()&&phase.load()!=Connected){
   paused.store(false);beginSaved();
 }else if(a==103&&!busy()&&phase.load()!=Connected){
   paused.store(true);forgetSaved();
 }
 if(phase.load()==Scanning&&targetScan.load()&&(foundTarget.load()||scanFinished.load()))finishTargetScan();
 uint32_t d=deadline.load();
 if(d&&due(millis(),d)){
   int state=phase.load();deadline.store(0);
   if(state==Scanning){
     if(targetScan.load())finishTargetScan();
     else{ble_gap_disc_cancel();phase.store(Results);}
   }else if(state==Connecting){
     phase.store(Failed);ble_gap_conn_cancel();fail(-40);
   }else if(state==Pairing||state==Discovering||state==Disconnecting)fail(-40);
 }
 if(request.load()==-1&&connection.load()<0&&wantsAuto(millis()))beginSaved();
}
static void worker(void*){
 for(;;){workerStep();vTaskDelay(pdMS_TO_TICKS(30));}
}
static void service(){
 if(!taskStarted&&(request.load()>=0||preferenceDirty.load()||wantsAuto(millis()))){
   if(!reports)reports=xQueueCreate(32,sizeof(crowHid::Input));
   if(!rememberedQueue)rememberedQueue=xQueueCreate(1,sizeof(RememberedPeer));
   if(!reports||!rememberedQueue||xTaskCreate(worker,"crow-bt",8192,nullptr,2,nullptr)!=pdPASS){
     request.store(-1);paused.store(true);preferenceDirty.store(false);fail(-41);return;
   }
   taskStarted=true;
 }
}
#else
static void init(){}
static void service(){}
#endif
// LVGL-thread keyboard text delivery. No LVGL calls from BLE callbacks.
static bool caps=false;static uint8_t lastKeys[16]={};static bool hadKeyboard=false;
static void keyInput(const crowHid::Input &in){
 if(crowNativeDoom::keyboardReport(in.keys,in.mods)){memcpy(lastKeys,in.keys,sizeof(lastKeys));return;}
 bool shift=in.mods&0x22,ctrl=in.mods&0x11,alt=in.mods&0x44,gui=in.mods&0x88;
 for(auto k:in.keys){
   if(!k)continue;bool old=false;for(auto p:lastKeys)if(p==k)old=true;if(old)continue;
   if(k==57){caps=!caps;continue;}if(k==43){crowInput::tab(shift);continue;}
   auto*f=crowInput::target();if(!f)continue;
   if(ctrl&&k==6&&g_active_window==crowApps::term::win){crowApps::term::interrupt(nullptr);continue;}
   if(ctrl||alt||gui)continue;
   switch(k){
   case 40:case 88:if(lv_textarea_get_one_line(f))lv_obj_send_event(f,LV_EVENT_READY,nullptr);else lv_textarea_add_text(f,"\n");break;
   case 42:lv_textarea_delete_char(f);break;
   case 76:lv_textarea_delete_char_forward(f);break;
   case 79:lv_textarea_cursor_right(f);break;case 80:lv_textarea_cursor_left(f);break;
   case 81:lv_textarea_cursor_down(f);break;case 82:lv_textarea_cursor_up(f);break;
   case 74:lv_textarea_set_cursor_pos(f,0);break;case 77:lv_textarea_set_cursor_pos(f,LV_TEXTAREA_CURSOR_LAST);break;
   default:{char b[5];crowHid::keyText(k,shift,caps,crowInput::ukLayout,b);if(b[0])lv_textarea_add_text(f,b);break;}
   }
 }
 memcpy(lastKeys,in.keys,sizeof(lastKeys));
}
#if CROW_BT_AVAILABLE
// Original classic-style cursor: 19x27, sharp upper-left hotspot, no background.
// Pixels use the same ARGB8888 image format as the rest of CrowPanel's artwork.
// Static, aligned, variable-backed image; no SD or decoder dependency.
static constexpr uint32_t cT=0x00000000, cW=0xFFFFFFFF, cB=0xFF000000;
alignas(16) static const uint32_t arrowPixels[19*27]={
    cW,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,
    cW,cB,cW,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,
    cW,cB,cB,cW,cW,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,
    cW,cB,cB,cB,cW,cW,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,
    cW,cB,cB,cB,cB,cW,cW,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,
    cW,cB,cB,cB,cB,cB,cW,cW,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,
    cW,cB,cB,cB,cB,cB,cB,cW,cW,cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,
    cW,cB,cB,cB,cB,cB,cB,cB,cW,cW,cT,cT,cT,cT,cT,cT,cT,cT,cT,
    cW,cB,cB,cB,cB,cB,cB,cB,cB,cW,cW,cT,cT,cT,cT,cT,cT,cT,cT,
    cW,cB,cB,cB,cB,cB,cB,cB,cB,cB,cW,cW,cT,cT,cT,cT,cT,cT,cT,
    cW,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cW,cW,cT,cT,cT,cT,cT,cT,
    cW,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cW,cW,cT,cT,cT,cT,cT,
    cW,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cW,cW,cT,cT,cT,cT,
    cW,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cW,cW,cT,cT,cT,
    cW,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cW,cW,cT,cT,
    cW,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cW,cW,cT,
    cW,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cW,cT,
    cW,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cW,cW,cW,cW,cW,cW,cT,
    cW,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cB,cW,cW,cT,cT,cT,cT,cT,
    cW,cB,cB,cB,cB,cB,cW,cB,cB,cB,cB,cB,cB,cW,cT,cT,cT,cT,cT,
    cW,cB,cB,cB,cB,cW,cW,cB,cB,cB,cB,cB,cB,cW,cW,cT,cT,cT,cT,
    cW,cB,cB,cB,cW,cW,cW,cW,cB,cB,cB,cB,cB,cB,cW,cT,cT,cT,cT,
    cW,cB,cB,cW,cW,cT,cT,cW,cW,cB,cB,cB,cB,cB,cW,cW,cT,cT,cT,
    cW,cB,cW,cW,cT,cT,cT,cT,cW,cW,cB,cB,cB,cB,cB,cW,cT,cT,cT,
    cW,cW,cW,cT,cT,cT,cT,cT,cT,cW,cB,cB,cB,cW,cW,cW,cT,cT,cT,
    cT,cT,cT,cT,cT,cT,cT,cT,cT,cW,cW,cB,cW,cW,cT,cT,cT,cT,cT,
    cT,cT,cT,cT,cT,cT,cT,cT,cT,cT,cW,cW,cW,cT,cT,cT,cT,cT,cT,
};
static const lv_image_dsc_t arrowImage=retro_art::imageDescriptor(
    reinterpret_cast<const uint8_t*>(arrowPixels),19,27,19*4,
    LV_COLOR_FORMAT_ARGB8888,sizeof(arrowPixels));
static lv_indev_t* pointer=nullptr;static lv_obj_t *cursor=nullptr;
static int mx=512,my=300;static bool down=false;
struct MouseState{int x,y;bool down;};
static MouseState motion[32];static unsigned head=0,tail=0;
static void readPointer(lv_indev_t*,lv_indev_data_t*d){
 if(head!=tail){auto &m=motion[head];mx=m.x;my=m.y;down=m.down;head=(head+1)%32;}
 d->point.x=mx;d->point.y=my;d->state=down?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;
 d->continue_reading=head!=tail;
}
static void queueMouse(const crowHid::Input &in){
 int x=mx,y=my;if(head!=tail){auto&m=motion[(tail+31)%32];x=m.x;y=m.y;}
 MouseState m={constrain(x+in.dx,0,1023),constrain(y+in.dy,0,599),(bool)(in.button&1)};
 unsigned next=(tail+1)%32;
 if(next==head){head=(head+1)%32;}motion[tail]=m;tail=next;
}
static void uiTick(lv_timer_t*){
 bool ready=phase.load()==Connected;
 if(mouseReady.load()&&ready){
   if(!pointer){
     pointer=lv_indev_create();lv_indev_set_type(pointer,LV_INDEV_TYPE_POINTER);
     lv_indev_set_read_cb(pointer,readPointer);
     cursor=retro::image(lv_layer_top(),&arrowImage);
     lv_obj_set_size(cursor,19,27);
     lv_obj_set_style_bg_opa(cursor,LV_OPA_TRANSP,0);
     lv_obj_set_style_border_width(cursor,0,0);
     lv_obj_set_style_pad_all(cursor,0,0);
     lv_obj_set_style_shadow_width(cursor,0,0);
     lv_obj_clear_flag(cursor,LV_OBJ_FLAG_CLICKABLE);
     lv_obj_clear_flag(cursor,LV_OBJ_FLAG_SCROLLABLE);
     lv_indev_set_cursor(pointer,cursor);
     crowNativeDoom::registerFastCursor(cursor,&arrowImage);
   }
   lv_obj_clear_flag(cursor,LV_OBJ_FLAG_HIDDEN);
 }else if(pointer){head=tail=0;down=false;lv_obj_add_flag(cursor,LV_OBJ_FLAG_HIDDEN);}
 if(!ready||!keyboardReady.load()){crowNativeDoom::keyboardClear();if(hadKeyboard){memset(lastKeys,0,sizeof(lastKeys));caps=false;}hadKeyboard=false;}
 else hadKeyboard=true;
 if(reports){crowHid::Input in;for(unsigned i=0;i<32&&xQueueReceive(reports,&in,0)==pdTRUE;i++){
   if(!ready)continue;if(in.type==1&&keyboardReady.load())keyInput(in);else if(in.type==2&&mouseReady.load())queueMouse(in);
 }}
}
static void startUi(){lv_timer_create(uiTick,15,nullptr);}
#else
static void startUi(){}
#endif
}
