#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>
#include <Preferences.h>
#include <time.h>
#include <sys/time.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include "MeshCodec.h"
#include "CrowMeshObserve.h"

namespace mesh {
static constexpr int SCK_PIN=8, MISO_PIN=7, MOSI_PIN=6, CS_PIN=10;
static constexpr int BUSY_PIN=9, IRQ_PIN=27, RST_PIN=28;
static constexpr uint32_t TX_INTERVAL = 5000;
static constexpr unsigned HISTORY_MAX = 16;
static constexpr uint32_t HISTORY_MAGIC = 0x4D534832;
static constexpr uint32_t OLD_HISTORY_MAGIC = 0x4D534831;
static constexpr char DEFAULT_NAME[] = "CrowPanel-Ollie";

enum class Kind : uint8_t { Send, Name, Clear, RadioSettings, AddChannel, RemoveChannel, RoutingSettings, DefaultChannel };
struct Command {
  Kind kind;
  uint32_t id;
  char text[MAX_TEXT_BYTES+1];
  uint8_t slot;
  uint8_t hashBytes; // RoutingSettings command
  uint32_t channelEpoch; // Bind Send/DefaultChannel to the exact channel configuration.
  bool emergencyConfirmed;
  RadioConfig config;
  char keyText[33];
};
enum class Direction : uint8_t { Incoming, Outgoing, Relayed };
struct Record {
  uint32_t timestamp;
  float rssi, snr;
  uint8_t hops;
  Direction direction;
  uint8_t hash[32];
  char text[252];
  char channel[CHANNEL_NAME_MAX+1];
};
// V3 history has no channel field. Preserve existing Public records.
struct LegacyRecord {
  uint32_t timestamp; float rssi,snr; uint8_t hops; Direction direction;
  uint8_t hash[32]; char text[252];
};
struct LegacyHistory { uint32_t magic,count; LegacyRecord records[HISTORY_MAX]; };
struct History {
  uint32_t magic;
  uint32_t count;
  Record records[HISTORY_MAX];
};
struct Snapshot {
  History history;
  uint32_t historyRev, received, resultId;
  uint32_t lastAttempt, cooldown=TX_INTERVAL;
  uint32_t channelRev;
  uint32_t channelEpoch[CHANNEL_MAX];
  uint32_t channelReceived[CHANNEL_MAX];
  uint8_t defaultSlot;
  RadioConfig config;
  RoutingConfig routing=defaultRouting();
  char channels[CHANNEL_MAX][CHANNEL_NAME_MAX+1];
  bool ready, attempted, sending, resultOk, storageOk;
  char name[MAX_NODE_BYTES+1];
  char status[128];
  float lastRssi, lastSnr;
  uint8_t lastHops, lastHashBytes;
  char lastRegion[REGION_MAX+16];
  bool gotPacket;
};

static QueueHandle_t commands = nullptr;
static SemaphoreHandle_t snapshotLock = nullptr;
static Snapshot worker{}, published{};
static Preferences storage;
static ChannelStore channelStore{};
static bool spiStarted=false, radioStarted=false;
static bool prefsOk=false, historyDirty=false;
static uint32_t dirtySince=0, lastTimestamp=0;
static SX1262 radio = new Module(CS_PIN, IRQ_PIN, RST_PIN, BUSY_PIN);
static volatile bool rxPending=false;

static void IRAM_ATTR onReceive() { rxPending = true; }

static void copyText(char *dst, size_t cap, const char *src) {
  if (cap) snprintf(dst, cap, "%s", src);
}

static void publish() {
  if (snapshotLock && xSemaphoreTake(snapshotLock, portMAX_DELAY) == pdTRUE) {
    published = worker;
    xSemaphoreGive(snapshotLock);
  }
}

static bool snapshot(Snapshot &out) {
  if (!snapshotLock || xSemaphoreTake(snapshotLock, 0) != pdTRUE) return false;
  out = published;
  xSemaphoreGive(snapshotLock);
  return true;
}

static void status(const char *s) {
  copyText(worker.status, sizeof(worker.status), s);
  Serial.println(s);
}
static void result(const Command &cmd, bool ok, const char *s) {
  worker.resultId = cmd.id;
  worker.resultOk = ok;
  worker.sending = false;
  status(s);
  publish();
}

static bool validName(const char *s) {
  size_t n = strlen(s);
  if (!n || n > MAX_NODE_BYTES) return false;
  for (size_t i=0; i<n; ++i)
    if ((uint8_t)s[i] < 32 || s[i] == ':' || s[i] == 127) return false;
  return true;
}
// Named emergency/SOS channels must never become the automatic destination.
static bool emergencyChannel(const char *name) {
  char lower[CHANNEL_NAME_MAX+1]={};
  for(unsigned i=0;name[i]&&i<CHANNEL_NAME_MAX;++i){
    char c=name[i];lower[i]=c>='A'&&c<='Z'?c+('a'-'A'):c;
  }
  const char *n=lower[0]=='#'?lower+1:lower;
  return strstr(n,"emergency")||!strcmp(n,"emergeny")||!strcmp(n,"sos");
}
static void resetChannelIdentity(unsigned slot){
  if(++worker.channelEpoch[slot]==0)++worker.channelEpoch[slot];
  worker.channelReceived[slot]=0;
}
static bool matchesChannel(const Command &cmd){
  return cmd.slot<CHANNEL_MAX&&channelStore.slots[cmd.slot].name[0]&&
    worker.channelEpoch[cmd.slot]==cmd.channelEpoch&&
    !strcmp(cmd.keyText,channelStore.slots[cmd.slot].name);
}
static constexpr uint8_t NO_CHANNEL=255;
static uint8_t publicSlot(){
  for(unsigned i=0;i<CHANNEL_MAX;++i)if(!strcmp(channelStore.slots[i].name,"Public"))return i;
  return NO_CHANNEL;
}
static bool saveDefault(unsigned slot){
  // An empty identity explicitly records "no default"; unlike a missing NVS
  // key it must not automatically select a newly restored Public channel.
  Channel preference{};
  if(slot<CHANNEL_MAX)preference=channelStore.slots[slot];
  return prefsOk&&storage.putBytes("defaultchan",&preference,sizeof(preference))==sizeof(preference);
}
static void exportChannels() {
  for(unsigned i=0;i<CHANNEL_MAX;++i)
    copyText(worker.channels[i],sizeof(worker.channels[i]),channelStore.slots[i].name);
  ++worker.channelRev;
}
static void defaultChannels() {
  channelStore={};
  channelStore.magic=CHANNEL_MAGIC;
  copyText(channelStore.slots[0].name,sizeof(channelStore.slots[0].name),"Public");
  memcpy(channelStore.slots[0].key,PUBLIC_KEY,16);
}
static bool validChannelStore(const ChannelStore &c) {
  if(c.magic!=CHANNEL_MAGIC)return false;
  // All five slots are removable. The old locked-Public store remains valid,
  // as does a deliberately empty store, without changing its on-flash format.
  for(unsigned i=0;i<CHANNEL_MAX;++i) {
    if(c.slots[i].name[sizeof(c.slots[i].name)-1]) return false;
    if(!c.slots[i].name[0]) continue;
    bool isPublic=!strcmp(c.slots[i].name,"Public");
    if(isPublic?memcmp(c.slots[i].key,PUBLIC_KEY,16)!=0:
      (!validChannelName(c.slots[i].name)||!memcmp(c.slots[i].key,PUBLIC_KEY,16)))return false;
    uint8_t nonzero=0; for(uint8_t b:c.slots[i].key) nonzero|=b;
    if(!nonzero) return false;
    if(c.slots[i].name[0]=='#') {
      uint8_t expected[16];
      if(!deriveHashtag(c.slots[i].name,expected) || memcmp(expected,c.slots[i].key,16)) return false;
    }
    for(unsigned j=0;j<i;++j) if(c.slots[j].name[0] &&
      (!strcmp(c.slots[j].name,c.slots[i].name) || !memcmp(c.slots[j].key,c.slots[i].key,16))) return false;
  }
  return true;
}
static bool validMessage(const char *s) {
  size_t n = strlen(s);
  if (!n || n > MAX_TEXT_BYTES) return false;
  bool visible=false;
  for (size_t i=0; i<n; ++i) {
    uint8_t c = s[i];
    if (c < 32 || c == 127) return false;
    if (c != ' ') visible=true;
  }
  return visible;
}
static bool clockReady() {
  time_t now = time(nullptr);
  return now >= 1700000000LL && (uint64_t)now <= UINT32_MAX;
}

static void dirty() {
  ++worker.historyRev;
  if (!historyDirty) dirtySince = millis();
  historyDirty = true;
}
static void append(const Record &r) {
  History &h=worker.history;
  if (h.count == HISTORY_MAX) {
    memmove(h.records, h.records+1, (HISTORY_MAX-1)*sizeof(Record));
    --h.count;
  }
  h.records[h.count++]=r;
  dirty();
}
static bool validHistory(const History &h) {
  if (h.magic != HISTORY_MAGIC || h.count > HISTORY_MAX) return false;
  for (uint32_t i=0; i<h.count; ++i) {
    const Record &r=h.records[i];
    if (r.text[sizeof(r.text)-1] != 0 || r.channel[sizeof(r.channel)-1] != 0 || r.hops>63 ||
        static_cast<uint8_t>(r.direction)>2) return false;
  }
  return true;
}
static void loadStorage() {
  worker.history.magic=HISTORY_MAGIC;
  worker.config=defaults();
  worker.routing=defaultRouting();
  defaultChannels();
  worker.defaultSlot=0;
  for(unsigned slot=0;slot<CHANNEL_MAX;++slot)resetChannelIdentity(slot);
  exportChannels();
  copyText(worker.name, sizeof(worker.name), DEFAULT_NAME);
  prefsOk=storage.begin("crow-mesh", false);
  worker.storageOk=prefsOk;
  if (!prefsOk) return;
  char name[MAX_NODE_BYTES+1]={};
  if (storage.getString("node", name, sizeof(name)) && validName(name))
    copyText(worker.name,sizeof(worker.name),name);
  RadioConfig saved{};
  if(storage.getBytesLength("radio")==sizeof(saved) &&
     storage.getBytes("radio",&saved,sizeof(saved))==sizeof(saved) && validRadio(saved)) {
    if(!txBand(saved)) saved.rxOnly=1;
    worker.config=saved;
  }
  ChannelStore savedChannels{};
  if(storage.getBytesLength("channels")==sizeof(savedChannels) &&
     storage.getBytes("channels",&savedChannels,sizeof(savedChannels))==sizeof(savedChannels) &&
     validChannelStore(savedChannels)) {
    channelStore=savedChannels;
    exportChannels();
  }
  // Prefer Public only if it is actually configured and no explicit preference
  // exists. Never automatically select an emergency or arbitrary shared channel.
  worker.defaultSlot=publicSlot();
  // Persist the configured channel identity, not a slot number that can be reused.
  Channel savedDefault{};
  if(storage.getBytesLength("defaultchan")==sizeof(savedDefault)&&
     storage.getBytes("defaultchan",&savedDefault,sizeof(savedDefault))==sizeof(savedDefault)&&
     !savedDefault.name[sizeof(savedDefault.name)-1]&&
     !emergencyChannel(savedDefault.name)){
    if(!savedDefault.name[0])worker.defaultSlot=NO_CHANNEL;
    for(unsigned slot=0;savedDefault.name[0]&&slot<CHANNEL_MAX;++slot){
      const Channel &ch=channelStore.slots[slot];
      if(ch.name[0]&&!strcmp(ch.name,savedDefault.name)&&!memcmp(ch.key,savedDefault.key,sizeof(ch.key))){
        worker.defaultSlot=slot;break;
      }
    }
  }
  RoutingConfig savedRouting{};
  if(storage.getBytesLength("routing")==sizeof(savedRouting)&&
     storage.getBytes("routing",&savedRouting,sizeof(savedRouting))==sizeof(savedRouting)&&validRouting(savedRouting)){
    worker.routing=savedRouting;
    for(unsigned i=0;i<CHANNEL_MAX;++i)if(!channelStore.slots[i].name[0]||
       strcmp(worker.routing.names[i],channelStore.slots[i].name)){
      worker.routing.regions[i][0]=0;worker.routing.names[i][0]=0;
    }
  }
  if (storage.getBytesLength("history")==sizeof(History)) {
    if (storage.getBytes("history",&worker.history,sizeof(History))!=sizeof(History) ||
        !validHistory(worker.history)) {
      worker.history={};
      worker.history.magic=HISTORY_MAGIC;
    }
  }
  else if(storage.getBytesLength("history")==sizeof(LegacyHistory)) {
    static LegacyHistory old{};
    if(storage.getBytes("history",&old,sizeof(old))==sizeof(old) &&
       old.magic==OLD_HISTORY_MAGIC && old.count<=HISTORY_MAX) {
      for(uint32_t i=0;i<old.count;++i) {
        const LegacyRecord &a=old.records[i];
        if(a.text[sizeof(a.text)-1] || a.hops>63 || (uint8_t)a.direction>2) continue;
        Record b{};
        b.timestamp=a.timestamp; b.rssi=a.rssi; b.snr=a.snr; b.hops=a.hops; b.direction=a.direction;
        memcpy(b.hash,a.hash,sizeof(b.hash));
        copyText(b.text,sizeof(b.text),a.text);
        copyText(b.channel,sizeof(b.channel),"Public");
        append(b);
      }
    }
  }
  for (uint32_t i=0; i<worker.history.count; ++i)
    if (worker.history.records[i].direction!=Direction::Incoming &&
        worker.history.records[i].timestamp>lastTimestamp)
      lastTimestamp=worker.history.records[i].timestamp;
  ++worker.historyRev;
}
static void flushHistory(bool force=false) {
  if (!historyDirty || (!force && (uint32_t)(millis()-dirtySince)<30000)) return;
  historyDirty=false; // Do not hammer flash if there is a write failure.
  worker.storageOk=prefsOk &&
    storage.putBytes("history",&worker.history,sizeof(History))==sizeof(History);
  if (!worker.storageOk) Serial.println("Mesh: history save failed; RAM history still available.");
  publish();
}

static bool resume() {
  rxPending=false;
  radio.setPacketReceivedAction(onReceive);
  int rc=radio.startReceive();
  worker.ready=rc==RADIOLIB_ERR_NONE;
  if (!worker.ready) {
    char buf[80];
    snprintf(buf,sizeof(buf),"Mesh RX restart failed (%d). Restart CrowPanel.",rc);
    status(buf);
  }
  return worker.ready;
}

static void receive() {
  if (!worker.ready || !rxPending) return;
  rxPending=false;
  uint8_t packet[256];
  size_t len=radio.getPacketLength();
  if (len && len<=sizeof(packet) && radio.readData(packet,len)==RADIOLIB_ERR_NONE) {
    const float rssi=radio.getRSSI(), snr=radio.getSNR();
    crowObserve::observe(packet,len,rssi,snr);
    Decoded d{};
    int channel=-1;
    for(unsigned i=0;i<CHANNEL_MAX;++i) {
      if(channelStore.slots[i].name[0] && decodeChannel(channelStore.slots[i].key,packet,len,d)) {
        channel=(int)i; break;
      }
    }
    if (channel>=0) {
      worker.gotPacket=true;
      worker.lastRssi=rssi;
      worker.lastSnr=snr;
      worker.lastHops=d.hops;worker.lastHashBytes=d.hashBytes;
      if(!d.scoped)copyText(worker.lastRegion,sizeof(worker.lastRegion),"unscoped");
      else {
        snprintf(worker.lastRegion,sizeof(worker.lastRegion),"scope %04X",(unsigned)d.scopeCode);
        const char*selected=routeRegion(worker.routing,(unsigned)channel,channelStore.slots[channel].name);
        if(*selected&&scopeMatches(selected,packet,len))copyText(worker.lastRegion,sizeof(worker.lastRegion),selected);
        else{
          static const char*localRegions[]={"yorkshire","eng-yh","northwest","eng-ne"};
          for(const auto*r:localRegions)if(scopeMatches(r,packet,len)){copyText(worker.lastRegion,sizeof(worker.lastRegion),r);break;}
        }
      }
      bool exists=false;
      for (uint32_t i=0;i<worker.history.count;++i) {
        Record &r=worker.history.records[i];
        if (memcmp(r.hash,d.hash,sizeof(r.hash))) continue;
        exists=true;
        // A returned copy from a repeater confirms forwarding, not recipient delivery.
        if ((r.direction==Direction::Outgoing || r.direction==Direction::Relayed) && d.hops>r.hops) {
          r.direction=Direction::Relayed; r.hops=d.hops; r.rssi=rssi; r.snr=snr;
          dirty();
          Serial.printf("Mesh: own message heard with %u hops | %u-byte path | %s (delivery not confirmed).\n",
                        d.hops,d.hashBytes,worker.lastRegion);
        }
        break;
      }
      if (!exists) {
        Record r{};
        r.timestamp=d.timestamp; r.rssi=rssi; r.snr=snr; r.hops=d.hops;
        r.direction=Direction::Incoming;
        memcpy(r.hash,d.hash,sizeof(r.hash));
        copyText(r.text,sizeof(r.text),d.text);
        copyText(r.channel,sizeof(r.channel),channelStore.slots[channel].name);
        append(r);
        ++worker.received;
        ++worker.channelReceived[channel];
        if(!strcmp(channelStore.slots[channel].name,"Public"))Serial.println(d.text);
        Serial.printf("Mesh [%s] RX | %u hops | %u-byte path | %s | %.1f dBm | %.1f dB\n",
                      channelStore.slots[channel].name,d.hops,d.hashBytes,worker.lastRegion,rssi,snr);
      }
    }
  }
  resume();
  publish();
}

static void send(const Command &cmd) {
  if (!worker.ready || !worker.config.enabled) { result(cmd,false,"LoRa disabled or not ready."); return; }
  if (!txAllowed(worker.config)) { result(cmd,false,"Receive-only profile. Transmission blocked."); return; }
  if(!matchesChannel(cmd)) {
    result(cmd,false,"Channel changed. Select it again; nothing sent."); return;
  }
  const Channel &ch=channelStore.slots[cmd.slot];
  if(emergencyChannel(ch.name)&&!cmd.emergencyConfirmed){
    result(cmd,false,"Emergency channel requires explicit confirmation. Nothing sent.");return;
  }
  if (!validMessage(cmd.text)) { result(cmd,false,"Enter 1-128 bytes of message text."); return; }
  if (!clockReady()) { result(cmd,false,"Set clock via Wi-Fi/NTP, or Serial: time <Unix seconds>."); return; }
  if (worker.attempted && (uint32_t)(millis()-worker.lastAttempt)<worker.cooldown) {
    result(cmd,false,"Wait for the transmission cooldown."); return;
  }
  uint32_t timestamp=(uint32_t)time(nullptr);
  if (timestamp<=lastTimestamp) { result(cmd,false,"Clock must be newer than last transmission."); return; }
  uint8_t frame[256]={};
  const char *scope=routeRegion(worker.routing,cmd.slot,ch.name);
  const uint8_t hashBytes=worker.routing.hashBytes;
  size_t len=makeChannelPacket(ch.key,worker.name,cmd.text,timestamp,frame,sizeof(frame),scope,hashBytes);
  Decoded d{};
  if (!len || !decodeChannel(ch.key,frame,len,d)) { result(cmd,false,"Channel packet encoding failed."); return; }
  // RadioLib reports expected airtime in microseconds. Retain the configured
  // minimum and 20x airtime quiet period, including after failed TX.
  uint64_t air=radio.getTimeOnAir(len);
  if(!air || air>60000000ULL) { result(cmd,false,"Invalid radio airtime; TX blocked."); return; }
  uint32_t quiet=(uint32_t)((air*20+999)/1000);
  if (rxPending) { result(cmd,false,"Receiving a packet. Try Send again."); return; }

  worker.sending=true;
  status("Checking channel...");
  publish();
  radio.clearPacketReceivedAction();
  rxPending=false;
  int rc=radio.standby();
  if (rc==RADIOLIB_ERR_NONE) rc=radio.scanChannel();
  if (rc!=RADIOLIB_CHANNEL_FREE) {
    const bool listening=resume();
    result(cmd,false,listening?"Channel busy or CAD failed. Nothing sent; try later.":
                                "Channel check failed and radio could not resume RX.");
    return;
  }
  worker.attempted=true;
  worker.cooldown=quiet>TX_INTERVAL?quiet:TX_INTERVAL;
  lastTimestamp=timestamp;
  status("Sending channel message...");
  publish();
  Serial.printf("Mesh TX [%s]: %u bytes | scope %s | code %04X | %u-byte path | power %u dBm\n",
                ch.name,(unsigned)len,regionDisplay(scope),(unsigned)d.scopeCode,hashBytes,worker.config.power);
  rc=radio.transmit(frame,len);
  worker.lastAttempt=millis();
  // Store the successful local TX before restoring RX, to recognize rapid echoes.
  if (rc==RADIOLIB_ERR_NONE) {
    Record r{};
    r.timestamp=timestamp; r.direction=Direction::Outgoing;
    memcpy(r.hash,d.hash,sizeof(r.hash));
    copyText(r.text,sizeof(r.text),d.text);
    copyText(r.channel,sizeof(r.channel),ch.name);
    append(r);
  }
  bool listening=resume();
  if (rc==RADIOLIB_ERR_NONE) {
    result(cmd,true,listening?"Transmitted. Delivery not confirmed.":
                              "Transmitted, but RX restart failed. Restart CrowPanel.");
  } else {
    char buf[100];
    snprintf(buf,sizeof(buf),"TX failed (%d). %s",rc,
             listening?"Draft retained; wait for cooldown.":"RX restart failed; restart CrowPanel.");
    result(cmd,false,buf);
  }
}

static bool stopRadio() {
  worker.ready=false;
  rxPending=false;
  if(!radioStarted) return true;
  radio.clearPacketReceivedAction();
  int rc=radio.standby();
  int sl=radio.sleep();
  if(sl==RADIOLIB_ERR_NONE) {
    radioStarted=false;
    return true;
  }
  Serial.printf("Mesh: radio sleep failed (%d), standby result %d\n",sl,rc);
  return false;
}
static bool configureRadio(const RadioConfig &c) {
  // Always stop old RX before reconfiguring; only this task owns the SPI radio.
  bool asleep=stopRadio();
  worker.gotPacket=false;
  if(!c.enabled) return asleep;
  if(!spiStarted) {
    SPI.begin(SCK_PIN,MISO_PIN,MOSI_PIN,CS_PIN);
    spiStarted=true;
  }
  int rc=radio.begin(c.freqKHz/1000.0f,c.bw10/10.0f,c.sf,c.cr,
                     RADIOLIB_SX126X_SYNC_WORD_PRIVATE,c.power,c.preamble,1.6);
  radioStarted=rc==RADIOLIB_ERR_NONE;
  if(rc==RADIOLIB_ERR_NONE) rc=radio.setCRC(1);
  if(rc==RADIOLIB_ERR_NONE && resume()) return true;
  Serial.printf("Mesh: radio configuration failed (%d)\n",rc);
  stopRadio();
  return false;
}
static void applyRadio(const Command &cmd) {
  RadioConfig c=cmd.config;
  if(!validRadio(c)) { result(cmd,false,"Invalid radio settings."); return; }
  if(!txBand(c)) c.rxOnly=1;
  RadioConfig old=worker.config;
  status("Applying LoRa settings...");
  publish();
  bool ok=configureRadio(c);
  if(!ok && c.enabled) {
    worker.config=old;
    bool restored=configureRadio(old);
    result(cmd,false,restored?"Radio settings rejected; previous profile restored.":
                              "Radio settings failed; radio offline. Try Restore defaults.");
    return;
  }
  // For disable, never restore an enabled radio on a sleep failure.
  // Software remains disabled even if the chip did not acknowledge sleep.
  worker.config=c;
  bool saved=prefsOk && storage.putBytes("radio",&worker.config,sizeof(worker.config))==sizeof(worker.config);
  if(!c.enabled && !ok) {
    result(cmd,true,saved?"LoRa disabled in software; chip sleep failed.":"LoRa software disabled; sleep and flash save failed.");
    return;
  }
  result(cmd,true,!saved?"Radio settings applied in RAM; flash save failed.":
    !c.enabled?"LoRa disabled and saved.":c.rxOnly?"LoRa receive-only settings saved.":"LoRa radio settings applied and saved.");
}
static bool saveRouting(){
  return prefsOk&&storage.putBytes("routing",&worker.routing,sizeof(worker.routing))==sizeof(worker.routing);
}
static void applyRouting(const Command&cmd){
  char scope[REGION_MAX+1]={};
  if(cmd.slot>=CHANNEL_MAX||!channelStore.slots[cmd.slot].name[0]||
     strcmp(cmd.keyText,channelStore.slots[cmd.slot].name)||cmd.hashBytes<1||cmd.hashBytes>3||
     !normalizeRegion(cmd.text,scope)){
    result(cmd,false,"Invalid scope or path size; select a configured channel.");return;
  }
  worker.routing.hashBytes=cmd.hashBytes;
  copyText(worker.routing.names[cmd.slot],sizeof(worker.routing.names[cmd.slot]),channelStore.slots[cmd.slot].name);
  copyText(worker.routing.regions[cmd.slot],sizeof(worker.routing.regions[cmd.slot]),scope);
  bool saved=saveRouting();
  char msg[128];snprintf(msg,sizeof(msg),"%s: %s | %u-byte path | %s",channelStore.slots[cmd.slot].name,
    regionDisplay(scope),cmd.hashBytes,saved?"Saved.":"RAM only; flash save failed.");
  result(cmd,true,msg);
}
static void clearRoutingSlot(unsigned slot){
  worker.routing.names[slot][0]=worker.routing.regions[slot][0]=0;
}
static void addChannel(const Command &cmd) {
  bool isPublic=!strcmp(cmd.text,"Public");
  if(!isPublic&&!validChannelName(cmd.text)){result(cmd,false,"Enter a unique channel name (1-24 bytes).");return;}
  Channel c{};
  copyText(c.name,sizeof(c.name),cmd.text);
  bool ok=false;
  if(isPublic){
    ok=!cmd.keyText[0];
    if(ok)memcpy(c.key,PUBLIC_KEY,16);
  }else{
    ok=c.name[0]=='#'?(!cmd.keyText[0]&&deriveHashtag(c.name,c.key)):parseKey(cmd.keyText,c.key);
    if(ok&&!memcmp(c.key,PUBLIC_KEY,16)){result(cmd,false,"Use Restore Public for the standard Public key.");return;}
  }
  if(!ok){result(cmd,false,"Public or hashtag: leave key blank. Shared channel: enter its key.");return;}
  int freeSlot=-1;
  for(unsigned i=0;i<CHANNEL_MAX;++i) {
    const Channel &a=channelStore.slots[i];
    if(!a.name[0]) { if(freeSlot<0) freeSlot=i; continue; }
    if(!strcmp(a.name,c.name) || !memcmp(a.key,c.key,16)) {
      result(cmd,false,"That channel name or key is already configured."); return;
    }
  }
  if(freeSlot<0){result(cmd,false,"All channel slots are full. Remove a channel first.");return;}
  channelStore.slots[freeSlot]=c;
  resetChannelIdentity((unsigned)freeSlot);
  clearRoutingSlot((unsigned)freeSlot);
  exportChannels();
  bool saved=prefsOk && storage.putBytes("channels",&channelStore,sizeof(channelStore))==sizeof(channelStore);
  if(!saveRouting())saved=false;
  result(cmd,true,saved?"Channel added and saved. Select it in Messenger.":"Channel added in RAM; flash save failed.");
}
static void removeChannel(const Command &cmd) {
  if(cmd.slot>=CHANNEL_MAX||!channelStore.slots[cmd.slot].name[0]||
     cmd.channelEpoch!=worker.channelEpoch[cmd.slot]||strcmp(cmd.text,channelStore.slots[cmd.slot].name)){
    result(cmd,false,"Channel changed. Choose a channel again.");return;
  }
  bool defaultRemoved=worker.defaultSlot==cmd.slot;
  channelStore.slots[cmd.slot]={};
  if(defaultRemoved)worker.defaultSlot=publicSlot();
  resetChannelIdentity(cmd.slot);
  clearRoutingSlot(cmd.slot);
  exportChannels();
  bool saved=prefsOk&&storage.putBytes("channels",&channelStore,sizeof(channelStore))==sizeof(channelStore);
  if(!saveRouting())saved=false;
  if(defaultRemoved&&!saveDefault(worker.defaultSlot))saved=false;
  if(!saved)result(cmd,true,"Channel removed in RAM; flash save failed.");
  else if(defaultRemoved)result(cmd,true,worker.defaultSlot==NO_CHANNEL?
    "Default removed; choose a new default. History retained.":"Default removed; Public is now default. History retained.");
  else result(cmd,true,"Channel removed. Local message history retained.");
}
static void applyDefaultChannel(const Command &cmd){
  if(!matchesChannel(cmd)||emergencyChannel(channelStore.slots[cmd.slot].name)){
    result(cmd,false,"Select a non-emergency configured channel.");return;
  }
  if(!saveDefault(cmd.slot)){
    result(cmd,false,"Default not saved. Previous default retained.");return;
  }
  worker.defaultSlot=cmd.slot;
  char b[88];snprintf(b,sizeof(b),"Default channel saved: %s",channelStore.slots[cmd.slot].name);
  result(cmd,true,b);
}
static void handle(const Command &cmd) {
  if (cmd.kind==Kind::Send) send(cmd);
  else if(cmd.kind==Kind::RadioSettings) applyRadio(cmd);
  else if(cmd.kind==Kind::RoutingSettings) applyRouting(cmd);
  else if(cmd.kind==Kind::AddChannel) addChannel(cmd);
  else if(cmd.kind==Kind::RemoveChannel) removeChannel(cmd);
  else if (cmd.kind==Kind::DefaultChannel) applyDefaultChannel(cmd);
  else if (cmd.kind==Kind::Name) {
    if (!validName(cmd.text)) { result(cmd,false,"Name: 1-24 bytes, no colon or control characters."); return; }
    copyText(worker.name,sizeof(worker.name),cmd.text);
    bool saved=prefsOk && storage.putString("node",worker.name)>0;
    result(cmd,true,saved?"Node name saved.":"Node name changed in RAM; flash save failed.");
  } else if (cmd.kind==Kind::Clear) {
    worker.history={};
    worker.history.magic=HISTORY_MAGIC;
    dirty();
    flushHistory(true);
    result(cmd,true,worker.storageOk?"Local history cleared.":"RAM history cleared; flash clear failed.");
  }
}

static void serialService() {
  static char line[160];
  static size_t n=0;
  static bool overflow=false;
  // Bound work per tick, including when serial is continuously fed.
  for (int i=0;i<160 && Serial.available();++i) {
    char c=(char)Serial.read();
    if(c=='\r') continue;
    if(c=='\n') {
      line[n]=0;
      if (overflow) Serial.println("Mesh: command too long.");
      else if (!strncmp(line,"time ",5)) {
        char *end=nullptr;
        const char *v=line+5;
        unsigned long long epoch=strtoull(v,&end,10);
        if (*v<'0'||*v>'9'||!end||*end||epoch<1700000000ULL||epoch>UINT32_MAX)
          Serial.println("Use a numeric Unix timestamp. Linux: date +%s");
        else {
          struct timeval tv{};
          tv.tv_sec=(time_t)epoch;
          if (settimeofday(&tv,nullptr)==0) {
            Serial.println("Mesh: clock set. Use the touchscreen Send button.");
          } else Serial.println("Mesh: could not set clock.");
        }
      } else if (n) Serial.println("Mesh commands: time <Unix seconds> | send from touchscreen.");
      n=0; overflow=false;
    } else if (!overflow) {
      if (n<sizeof(line)-1) line[n++]=c;
      else overflow=true;
    }
  }
}
static void radioTask(void *) {
  loadStorage();
  if(configureRadio(worker.config)) {
    status(!worker.config.enabled?"LoRa disabled (saved setting).":
      worker.config.rxOnly?"SX1262 ready. Receive-only.":"SX1262 ready. Listening on configured channels.");
  } else status("SX1262 could not start. Check module and LoRa Settings.");
  publish();
  for (;;) {
    receive();
    Command cmd{};
    if (xQueueReceive(commands,&cmd,0)==pdPASS) { handle(cmd); memset(&cmd,0,sizeof(cmd)); }
    serialService();
    flushHistory();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
} // namespace mesh
