#pragma once
// Passive SX1262 observations. Never changes radio configuration or transmits.
// MeshCore advert application fields are treated as unverified local observations.
#include <Arduino.h>
#include <atomic>
#include <esp_heap_caps.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
namespace crowObserve {
static constexpr unsigned NODE_CAP=24, PACKET_CAP=32;
struct Node {
  uint8_t key[32];
  char name[33];
  int32_t lat,lon;
  uint32_t advertTime,heard;
  float rssi,snr;
  uint8_t type,hops,width;
  bool located;
};
struct Packet {uint32_t heard;float rssi,snr;uint16_t len;uint8_t type,route,hops,width;bool valid;};
struct Data {
  uint32_t sequence,total,adverts,invalid;
  unsigned nodes,packets,head;
  Node node[NODE_CAP];
  Packet packet[PACKET_CAP];
};
static std::atomic<Data*> data{nullptr};
static std::atomic_flag guard=ATOMIC_FLAG_INIT;
static bool start(){
  if(data.load())return true;
  auto*p=static_cast<Data*>(heap_caps_malloc(sizeof(Data),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if(!p)return false;
  memset(p,0,sizeof(*p));
  Data *expected=nullptr;
  if(!data.compare_exchange_strong(expected,p)){heap_caps_free(p);}
  return true;
}
static uint32_t le32(const uint8_t*p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
static bool header(const uint8_t*p,size_t n,Packet &q,size_t &payload){
  if(!p||n<2||n>256||(p[0]>>6)!=0)return false;
  q.type=(p[0]>>2)&15;q.route=p[0]&3;
  size_t pos=(q.route==0||q.route==3)?5:1;
  if(pos>=n)return false;
  uint8_t path=p[pos++];q.width=(path>>6)+1;q.hops=path&63;
  size_t bytes=size_t(q.width)*q.hops;
  if(q.width>3||bytes>64||bytes>n-pos)return false;
  payload=pos+bytes;return payload<n;
}
static bool advertisement(const uint8_t*p,size_t n,Node &a){
  // 32-byte key, 4-byte timestamp, 64-byte signature, 1..32-byte app data.
  if(n<101||n>132)return false;
  memcpy(a.key,p,32);a.advertTime=le32(p+32);
  bool nonzero=false;for(uint8_t k:a.key)nonzero|=k!=0;
  if(!nonzero||!a.advertTime)return false;
  size_t i=101;uint8_t flags=p[100];a.type=flags&15;
  if(flags&0x10){
    if(n-i<8)return false;
    a.lat=static_cast<int32_t>(le32(p+i));a.lon=static_cast<int32_t>(le32(p+i+4));i+=8;
    if(a.lat<-90000000||a.lat>90000000||a.lon<-180000000||a.lon>180000000)return false;
    a.located=true;
  }
  if(flags&0x20){if(n-i<2)return false;i+=2;}
  if(flags&0x40){if(n-i<2)return false;i+=2;}
  if(flags&0x80){
    if(i==n)return false;
    unsigned j=0;while(i<n&&j<sizeof(a.name)-1){
      uint8_t c=p[i++];if(c<32||c==127)return false;
      a.name[j++]=c<128?char(c):'?'; // bounded ASCII rendering; no invalid UTF-8
    }
    a.name[j]=0;
  }else if(i!=n)return false;
  if(!a.name[0])snprintf(a.name,sizeof(a.name),"Node %02X%02X%02X",a.key[0],a.key[1],a.key[2]);
  return true;
}
static void observe(const uint8_t*p,size_t n,float rssi,float snr){
  auto*d=data.load();if(!d||guard.test_and_set(std::memory_order_acquire))return;
  Packet q{};q.heard=millis();q.rssi=rssi;q.snr=snr;q.len=uint16_t(n);
  size_t payload=0;q.valid=header(p,n,q,payload);
  ++d->total;++d->sequence;if(!q.valid)++d->invalid;
  d->packet[d->head]=q;d->head=(d->head+1)%PACKET_CAP;if(d->packets<PACKET_CAP)++d->packets;
  if(q.valid&&q.type==4){
    Node a{};
    if(advertisement(p+payload,n-payload,a)){
      ++d->adverts;unsigned slot=NODE_CAP;
      for(unsigned i=0;i<d->nodes;++i)if(!memcmp(d->node[i].key,a.key,32)){slot=i;break;}
      if(slot==NODE_CAP){
        if(d->nodes<NODE_CAP)slot=d->nodes++;
        else{slot=0;for(unsigned i=1;i<NODE_CAP;++i)if(uint32_t(q.heard-d->node[i].heard)>uint32_t(q.heard-d->node[slot].heard))slot=i;}
      }
      if(!d->node[slot].advertTime||a.advertTime>=d->node[slot].advertTime||memcmp(d->node[slot].key,a.key,32)){
        a.heard=q.heard;a.rssi=rssi;a.snr=snr;a.hops=q.hops;a.width=q.width;d->node[slot]=a;
      }
    }
  }
  guard.clear(std::memory_order_release);
}
static bool snapshot(Data &out){
  auto*d=data.load();if(!d||guard.test_and_set(std::memory_order_acquire))return false;
  out=*d;guard.clear(std::memory_order_release);return true;
}
static const char *packetType(unsigned t){
  static const char*const names[]={"Request","Response","Text","ACK","Advert","Group text","Group data","Anon req","Path","Trace","Multipart","Control"};
  return t<sizeof(names)/sizeof(names[0])?names[t]:"Other";
}
} // namespace crowObserve
