#pragma once
// On-air format retained from the proven CrowPanel Public TX/RX test.
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <mbedtls/aes.h>
#include <mbedtls/md.h>
#include "MeshConfig.h"
#include "MeshRouting.h"

namespace mesh {
static constexpr size_t MAX_TEXT_BYTES = 128;
static constexpr size_t MAX_NODE_BYTES = 24;
static const uint8_t PUBLIC_KEY[32] = {
  0x8B, 0x33, 0x87, 0xE9, 0xC5, 0xCD, 0xEA, 0x6A,
  0xC9, 0xE5, 0xED, 0xBA, 0xA1, 0x15, 0xCD, 0x72
  // Remaining bytes are zero; current MeshCore's 128-bit channel key
  // is zero-extended to 32 bytes for HMAC.
};

static bool channelHashFor(const uint8_t key[16], uint8_t &channelHash) {
  const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (!md) return false;
  uint8_t hash[32];
  if (mbedtls_md(md, key, 16, hash) != 0) return false;
  channelHash = hash[0];
  return true;
}

static bool calcMAC(const uint8_t key[16], const uint8_t *data, size_t len, uint8_t mac[32]) {
  uint8_t padded[32]={}; memcpy(padded,key,16);
  const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  return md && mbedtls_md_hmac(md, padded, sizeof(padded),
                                data, len, mac) == 0;
}

static bool aesECB(const uint8_t key[16], bool encrypt, const uint8_t *input, uint8_t *output, size_t len) {
  if (len == 0 || len % 16 != 0) return false;
  mbedtls_aes_context ctx;
  mbedtls_aes_init(&ctx);
  int rc = encrypt ? mbedtls_aes_setkey_enc(&ctx, key, 128)
                   : mbedtls_aes_setkey_dec(&ctx, key, 128);
  for (size_t i = 0; rc == 0 && i < len; i += 16) {
    rc = mbedtls_aes_crypt_ecb(&ctx, encrypt ? MBEDTLS_AES_ENCRYPT : MBEDTLS_AES_DECRYPT,
                              input + i, output + i);
  }
  mbedtls_aes_free(&ctx);
  return rc == 0;
}

static size_t makeChannelPacket(const uint8_t key[16], const char *node, const char *message, uint32_t timestamp,
                               uint8_t *frame, size_t capacity,
                               const char *region=nullptr, uint8_t hashBytes=1) {
  char scope[REGION_MAX+1]={};
  if(hashBytes<1||hashBytes>3||!normalizeRegion(region?region:"",scope)) return 0;
  bool scoped=scope[0]!=0;
  size_t pathOffset=scoped?5:1;
  size_t messageLen = strlen(message);
  if (messageLen == 0 || messageLen > MAX_TEXT_BYTES) return 0;

  // [timestamp LE32][plain-text flags][sender: message], zero pad AES blocks.
  uint8_t plain[176] = {};
  static_assert(5+MAX_NODE_BYTES+2+MAX_TEXT_BYTES+1<=sizeof(plain),"Message exceeds plaintext buffer");
  static_assert(9+((5+MAX_NODE_BYTES+2+MAX_TEXT_BYTES+15)&~size_t(15))+64<=255,
                "Full-size scoped message must fit with maximum relay path");
  plain[0] = (uint8_t)timestamp;
  plain[1] = (uint8_t)(timestamp >> 8);
  plain[2] = (uint8_t)(timestamp >> 16);
  plain[3] = (uint8_t)(timestamp >> 24);
  plain[4] = 0;
  int textLen = snprintf((char*)plain + 5, sizeof(plain) - 5,
                         "%s: %s", node, message);
  if (textLen <= 0 || (size_t)textLen >= sizeof(plain) - 5) return 0;
  size_t used = 5 + (size_t)textLen;
  size_t padded = (used + 15) & ~(size_t)15;
  if (padded > sizeof(plain) || capacity < pathOffset + 4 + padded) return 0;

  // Group text, scoped transport flood (0) or legacy unscoped flood (1).
  frame[0]=(5<<2)|(scoped?0:1);
  frame[pathOffset]=(uint8_t)((hashBytes-1)<<6); // zero hops on initial TX
  uint8_t *payload=frame+pathOffset+1;
  if(!channelHashFor(key,payload[0])) return 0;
  if(!aesECB(key,true,plain,payload+3,padded)) return 0;
  uint8_t mac[32];
  if(!calcMAC(key,payload+3,padded,mac)) return 0;
  payload[1]=mac[0];payload[2]=mac[1];
  if(scoped){
    uint16_t code;
    if(!regionCode(scope,5,payload,3+padded,code)) return 0;
    frame[1]=(uint8_t)code;frame[2]=(uint8_t)(code>>8);
    frame[3]=frame[4]=0; // reserved second transport code
  }
  return pathOffset+4+padded;
}


struct Decoded {
  uint32_t timestamp;
  uint8_t hops, hashBytes;
  bool scoped;
  uint16_t scopeCode;
  uint8_t hash[32];
  char text[252];
};

static bool payloadHash(const uint8_t *data, size_t len, uint8_t hash[32]) {
  const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  return md && mbedtls_md(md, data, len, hash) == 0;
}

static bool decodeChannel(const uint8_t key[16], const uint8_t *data, size_t len, Decoded &out) {
  if (len < 2 || len > 256 || (data[0] >> 6) != 0) return false;
  if (((data[0] >> 2) & 0x0F) != 5) return false;
  uint8_t route = data[0] & 3;
  size_t offset = (route == 0 || route == 3) ? 5 : 1;
  if (offset >= len) return false;
  uint8_t path = data[offset++];
  uint8_t hops = path & 63;
  uint8_t hashSize = (path >> 6) + 1;
  if (hashSize > 3 || (size_t)hops * hashSize > 64 || (size_t)hops * hashSize > len - offset) return false;
  offset += (size_t)hops * hashSize;
  if (len - offset < 19) return false;
  const uint8_t *payload = data + offset;
  uint8_t channelHash;
  if (!channelHashFor(key,channelHash) || payload[0] != channelHash) return false;
  size_t encryptedLen = len - offset - 3;
  if (!encryptedLen || encryptedLen > 256 || encryptedLen % 16) return false;
  uint8_t mac[32];
  if (!calcMAC(key,payload + 3, encryptedLen, mac) ||
      mac[0] != payload[1] || mac[1] != payload[2]) return false;
  uint8_t plain[257] = {};
  if (!aesECB(key,false, payload + 3, plain, encryptedLen) ||
      encryptedLen < 5 || (plain[4] >> 2) != 0) return false;
  out = {};
  out.timestamp = (uint32_t)plain[0] | ((uint32_t)plain[1] << 8) |
                  ((uint32_t)plain[2] << 16) | ((uint32_t)plain[3] << 24);
  out.hops = hops;
  out.hashBytes = hashSize;
  out.scoped = route==0 || route==3;
  if(out.scoped) out.scopeCode=(uint16_t)data[1]|((uint16_t)data[2]<<8);
  if (!payloadHash(payload + 3, encryptedLen, out.hash)) return false;
  size_t n = 0;
  // Bound and sanitize control characters before showing received text.
  while (n < sizeof(out.text) - 1 && n + 5 < encryptedLen && plain[n + 5]) {
    uint8_t c = plain[n + 5];
    out.text[n++] = (c < 32 || c == 127) ? ' ' : (char)c;
  }
  out.text[n] = 0;
  return n != 0;
}
// Compare a known public scope to the actual transport code on this packet.
// A 16-bit match is evidence of a candidate scope, not a unique identification.
static bool scopeMatches(const char*region,const uint8_t *packet,size_t len){
  if(len<6||!region||!*region||((packet[0]&3)!=0&&(packet[0]&3)!=3))return false;
  size_t offset=6+(size_t)(packet[5]&63)*((packet[5]>>6)+1);
  if((packet[5]>>6)>2||offset>len||offset-6>64)return false;
  uint16_t expected;
  return regionCode(region,(packet[0]>>2)&15,packet+offset,len-offset,expected)&&
         expected==((uint16_t)packet[1]|((uint16_t)packet[2]<<8));
}
// Preserve original Public helpers for diagnostics and test compatibility.
static bool decodePublic(const uint8_t *data,size_t len,Decoded &out) {
  return decodeChannel(PUBLIC_KEY,data,len,out);
}
static size_t makePublicPacket(const char *node,const char *message,uint32_t timestamp,
                               uint8_t *frame,size_t capacity) {
  return makeChannelPacket(PUBLIC_KEY,node,message,timestamp,frame,capacity);
}
static bool deriveHashtag(const char *name,uint8_t key[16]) {
  if(name[0]!='#' || !validChannelName(name)) return false;
  uint8_t hash[32];
  if(!payloadHash((const uint8_t*)name,strlen(name),hash)) return false;
  memcpy(key,hash,16); return true;
}
} // namespace mesh
