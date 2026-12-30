#pragma once
#include "MeshConfig.h"
#include <mbedtls/md.h>

namespace mesh {
// Separate NVS blob: leaves the existing RadioConfig, channel keys and history unchanged.
static constexpr uint32_t ROUTING_MAGIC=0x4D525431;
static constexpr unsigned REGION_MAX=31;
struct RoutingConfig {
  uint32_t magic;
  uint8_t hashBytes;
  char names[CHANNEL_MAX][CHANNEL_NAME_MAX+1]; // bind a scope to its channel name
  char regions[CHANNEL_MAX][REGION_MAX+1];       // canonical region name, no leading #
};
static RoutingConfig defaultRouting(){RoutingConfig c{};c.magic=ROUTING_MAGIC;c.hashBytes=1;return c;}
// Public named regions: empty or * means deliberately unscoped.
// Keep case as entered; a region key is derived from its exact spelling.
static bool normalizeRegion(const char*s,char out[REGION_MAX+1]){
  if(!s)return false;
  if(!*s||!strcmp(s,"*")){out[0]=0;return true;}
  if(*s=='#')++s;
  size_t n=strlen(s);if(!n||n>REGION_MAX)return false;
  for(size_t i=0;i<n;++i){
    char c=s[i];
    if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'))return false;
  }
  memcpy(out,s,n+1);return true;
}
static bool validRouting(const RoutingConfig&c){
  if(c.magic!=ROUTING_MAGIC||c.hashBytes<1||c.hashBytes>3)return false;
  for(unsigned i=0;i<CHANNEL_MAX;++i){
    if(c.regions[i][REGION_MAX]||c.names[i][CHANNEL_NAME_MAX])return false;
    char normalized[REGION_MAX+1]={};
    if(!normalizeRegion(c.regions[i],normalized)||strcmp(normalized,c.regions[i]))return false;
  }
  return true;
}
static const char* routeRegion(const RoutingConfig&c,unsigned slot,const char*name){
  if(slot>=CHANNEL_MAX||!name||strcmp(c.names[slot],name))return "";
  return c.regions[slot];
}
static const char* regionDisplay(const char*scope){return scope&&*scope?scope:"Unscoped";}

// Public MeshCore region key = first 16 bytes of SHA-256("#" + region name).
// Scope tag is HMAC-SHA256 over payload type followed by the full wire payload,
// truncated to the first two bytes in little-endian order. Both reserved values
// (0000 and FFFF) are remapped. No private region keys are supported here.
static bool regionCode(const char *region,uint8_t payloadType,const uint8_t *payload,size_t len,uint16_t &code){
  char canonical[REGION_MAX+1]={};if(!normalizeRegion(region,canonical)||!canonical[0]||!payload||len>254)return false;
  char name[REGION_MAX+2]={};name[0]='#';memcpy(name+1,canonical,strlen(canonical));
  const auto *sha=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);if(!sha)return false;
  uint8_t digest[32],input[255],mac[32];
  if(mbedtls_md(sha,(const uint8_t*)name,strlen(name),digest)!=0)return false;
  input[0]=payloadType;memcpy(input+1,payload,len);
  if(mbedtls_md_hmac(sha,digest,16,input,len+1,mac)!=0)return false;
  code=(uint16_t)mac[0]|((uint16_t)mac[1]<<8);
  if(!code)code=1;else if(code==0xFFFF)code=0xFFFE;
  return true;
}
} // namespace mesh
