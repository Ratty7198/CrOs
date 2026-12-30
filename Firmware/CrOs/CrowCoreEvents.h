#pragma once
// Bounded, GUI-task-only diagnostic and notification history. No disk writes,
// network polling, credentials, message content, or per-event allocations.
#include <esp_heap_caps.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
namespace crowCoreEvents {
enum class Source:uint8_t {System,Disk,WiFi,LoRa,Mail,Bluetooth,Share,Apps};
struct Record {uint32_t at; Source source; bool warning,notice,unread; char text[72];};
static constexpr unsigned CAP=48;
static Record* records=nullptr;
static unsigned head=0,count=0;
static uint32_t revision=0;
static const char* sourceName(Source s){
  switch(s){case Source::System:return "System";case Source::Disk:return "Disk";case Source::WiFi:return "Wi-Fi";
    case Source::LoRa:return "LoRa";case Source::Mail:return "Mail";case Source::Bluetooth:return "Bluetooth";
    case Source::Share:return "Network Drive";default:return "Applications";}
}
static bool post(Source source,const char*text,bool warning=false,bool notify=false){
  if(!records){records=(Record*)heap_caps_malloc(CAP*sizeof(Record),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!records)return false;}
  // Never post untrusted text such as usernames, filenames, passwords or message bodies.
  Record&r=records[head];r={};r.at=millis()/1000;r.source=source;r.warning=warning;r.notice=r.unread=notify;
  snprintf(r.text,sizeof(r.text),"%s",text);head=(head+1)%CAP;if(count<CAP)++count;++revision;return true;
}
static Record* recent(unsigned n){return records&&n<count?&records[(head+CAP-1-n)%CAP]:nullptr;}
static unsigned unreadCount(){unsigned n=0;for(unsigned i=0;i<count;++i)if(recent(i)->unread)++n;return n;}
static void markRead(){for(unsigned i=0;i<count;++i)recent(i)->unread=false;++revision;}
static void dismissNotices(){for(unsigned i=0;i<count;++i){recent(i)->notice=false;recent(i)->unread=false;}++revision;}
static void clearLog(){if(records){heap_caps_free(records);records=nullptr;}head=count=0;++revision;}
}
