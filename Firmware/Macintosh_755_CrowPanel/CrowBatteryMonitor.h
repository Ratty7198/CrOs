#pragma once
#include <stdint.h>
// CrowPanel STC8 battery record: registers 0x00..0x0B at 7-bit address 0x2F.
// 0x04..0x07 = little-endian battery mV, 0x08 = estimate %, 0x09 = charger state.
// Hardware register facts cross-checked against sapochat/tiny STC8 adapter (V1.1)
// and Elecrow's STC8 documentation; V1.2/V1.3 real-panel validation is required.
namespace crowBatteryMonitor {
enum class Charge:uint8_t {Unknown,NotCharging,Charging};
enum class Result:uint8_t {Waiting,Unavailable,Invalid,Ready};
struct Sample {
  Result result=Result::Waiting;
  uint16_t mv=0;
  uint8_t percent=0;
  Charge charge=Charge::Unknown;
};
static constexpr uint8_t ADDRESS=0x2F,RECORD_SIZE=12;
static Sample decode(const uint8_t *r) {
  Sample s;
  s.result=Result::Invalid;
  const uint32_t voltage=uint32_t(r[4])|(uint32_t(r[5])<<8)|(uint32_t(r[6])<<16)|(uint32_t(r[7])<<24);
  // Reject all-zero/FF/implausible packets; voltage is only an estimate.
  // This does NOT establish presence of a battery (USB may energise the node).
  if(voltage<2500||voltage>4500||r[8]>100)return s;
  s.result=Result::Ready;
  s.mv=uint16_t(voltage);s.percent=r[8];
  if(r[9]<4)s.charge=r[9]==1?Charge::Charging:Charge::NotCharging;
  return s;
}
static bool same(const Sample&a,const Sample&b){
  return a.result==b.result&&a.mv==b.mv&&a.percent==b.percent&&a.charge==b.charge;
}
enum class Warning:uint8_t {None,Low,Critical};
// Require two consecutive low readings and do not repeat while in the same
// discharge episode. Charging/unknown samples do not trigger low alerts.
struct WarningTracker {
  bool low=false,critical=false;
  unsigned lowReads=0,criticalReads=0;
  Warning update(const Sample&s) {
    if(s.result!=Result::Ready||s.charge!=Charge::NotCharging){
      lowReads=criticalReads=0;
      if(s.result==Result::Ready&&s.charge==Charge::Charging&&s.percent>=20)low=critical=false;
      return Warning::None;
    }
    if(s.percent>=20)low=critical=false;
    else if(s.percent>=15)critical=false;
    lowReads=s.percent<15?(lowReads<2?lowReads+1:2):0;
    criticalReads=s.percent<=10?(criticalReads<2?criticalReads+1:2):0;
    if(criticalReads>=2&&!critical){critical=low=true;return Warning::Critical;}
    if(lowReads>=2&&!low){low=true;return Warning::Low;}
    return Warning::None;
  }
};
}
