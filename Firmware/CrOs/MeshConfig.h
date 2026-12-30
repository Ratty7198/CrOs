#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>

namespace mesh {
static constexpr unsigned CHANNEL_MAX=5; // Public plus four additional channels.
static constexpr unsigned CHANNEL_NAME_MAX=24;
static constexpr uint32_t RADIO_MAGIC=0x4D524431;
static constexpr uint32_t CHANNEL_MAGIC=0x4D434831;

struct RadioConfig {
  uint32_t magic;
  uint32_t freqKHz; // center frequency, integer kHz
  uint16_t bw10; // kHz * 10
  uint8_t sf, cr, preamble, power;
  uint8_t enabled, rxOnly;
};
static RadioConfig defaults() {
  RadioConfig c{};
  c.magic=RADIO_MAGIC;
  c.freqKHz=869618; c.bw10=625; c.sf=8; c.cr=8;
  c.preamble=16; c.power=0; c.enabled=1; c.rxOnly=0;
  return c;
}
static bool validRadio(const RadioConfig &c) {
  return c.magic==RADIO_MAGIC && c.freqKHz>=863000 && c.freqKHz<=870000 &&
         (c.bw10==625 || c.bw10==1250 || c.bw10==2500) &&
         c.sf>=7 && c.sf<=12 && c.cr>=5 && c.cr<=8 &&
         c.preamble>=8 && c.preamble<=32 && c.power<=22 &&
         c.enabled<=1 && c.rxOnly<=1;
}
// Deliberately narrow TX policy for this UK build, not a certification of compliance.
// Other center frequencies can be used for receive only. No antenna gain assumed.
static bool txBand(const RadioConfig &c) {
  uint64_t center2=(uint64_t)c.freqKHz*2000;
  uint64_t bwHz=(uint64_t)c.bw10*100;
  return validRadio(c) && center2>=1738800000ULL+bwHz &&
         center2+bwHz<=1739300000ULL;
}
static bool txAllowed(const RadioConfig &c) {
  return c.enabled && !c.rxOnly && txBand(c);
}
static bool parseFrequency(const char *s,uint32_t &khz) {
  // Strict MHz decimal format, at most three fractional digits, no exponent.
  unsigned whole=0,n=0,frac=0,digits=0;
  while(*s>='0' && *s<='9') {
    if(++n>3) return false;
    whole=whole*10+(*s++-'0');
  }
  if(!n) return false;
  if(*s=='.') {
    ++s;
    while(*s>='0' && *s<='9') {
      if(++digits>3) return false;
      frac=frac*10+(*s++-'0');
    }
    if(!digits) return false;
  }
  if(*s) return false;
  while(digits++<3) frac*=10;
  khz=whole*1000+frac;
  return khz>=863000 && khz<=870000;
}

struct Channel {
  char name[CHANNEL_NAME_MAX+1];
  uint8_t key[16];
};
struct ChannelStore {
  uint32_t magic;
  Channel slots[CHANNEL_MAX];
};
static bool validChannelName(const char *s) {
  size_t n=strlen(s);
  if(!n || n>CHANNEL_NAME_MAX || (n==1 && s[0]=='#')) return false;
  bool visible=false;
  for(size_t i=0;i<n;++i) {
    uint8_t c=s[i];
    if(c<32 || c==127 || c==':' || c=='[' || c==']') return false;
    if(c!=' ') visible=true;
  }
  return visible && strcmp(s,"Public")!=0;
}
static int hexDigit(char c) {
  if(c>='0'&&c<='9') return c-'0';
  if(c>='a'&&c<='f') return c-'a'+10;
  if(c>='A'&&c<='F') return c-'A'+10;
  return -1;
}
static int b64Digit(char c) {
  if(c>='A'&&c<='Z') return c-'A';
  if(c>='a'&&c<='z') return c-'a'+26;
  if(c>='0'&&c<='9') return c-'0'+52;
  if(c=='+') return 62;
  if(c=='/') return 63;
  return -1;
}
static bool parseKey(const char *s,uint8_t key[16]) {
  size_t n=strlen(s);
  uint8_t tmp[16]={};
  if(n==32) {
    for(unsigned i=0;i<16;++i) {
      int a=hexDigit(s[i*2]),b=hexDigit(s[i*2+1]);
      if(a<0||b<0) return false;
      tmp[i]=(uint8_t)((a<<4)|b);
    }
  } else if(n==24 && s[22]=='=' && s[23]=='=') {
    // 16-byte standard Base64: 22 symbols + two padding characters.
    uint32_t acc=0;
    unsigned bits=0,k=0;
    for(unsigned i=0;i<22;++i) {
      int v=b64Digit(s[i]); if(v<0) return false;
      acc=(acc<<6)|(unsigned)v; bits+=6;
      if(bits>=8) { bits-=8; if(k>=16) return false; tmp[k++]=(uint8_t)(acc>>bits); }
    }
    if(k!=16 || (acc & ((1u<<bits)-1))) return false;
  } else return false;
  uint8_t nonzero=0;
  for(unsigned i=0;i<16;++i) nonzero|=tmp[i];
  if(!nonzero) return false;
  memcpy(key,tmp,16); return true;
}
} // namespace mesh
