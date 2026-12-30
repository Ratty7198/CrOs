#pragma once
// CSP/1: bounded, data-only app interpreter. No native pointers, scripting loops,
// filesystem, sockets, GPIO or privileged calls are exposed to packages.
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <errno.h>

namespace crowCspFormat {
static constexpr unsigned FILE_MAX=4096, PACKAGE_MAX=16384, VARS=4, BUTTONS=6, OPS=8, IDLEN=32, NAMELEN=47, VERSIONLEN=15;
static constexpr double LIMIT=1000000000.0;
enum class Runtime:uint8_t {Basic,Lua};
struct Meta {char id[IDLEN+1],name[NAMELEN+1],version[VERSIONLEN+1];uint32_t fingerprint;Runtime runtime;bool readAssets,localState;};
enum class OpKind:uint8_t {Set,Add,Sub,Mul,Div,Copy,AddV,SubV,MulV,DivV};
struct Op {OpKind kind;uint8_t dest,src;double number;};
struct Variable {bool present,input;char label[33];double initial;};
struct Button {char label[33];unsigned count;Op ops[OPS];};
struct Program {Meta meta;char text[145];Variable vars[VARS];unsigned count;Button buttons[BUTTONS];};
static bool ascii(const char*s,size_t max,bool empty=false){
  size_t n=strlen(s);if((!n&&!empty)||n>max)return false;
  for(unsigned i=0;i<n;++i)if((unsigned char)s[i]<32||(unsigned char)s[i]>126)return false;
  return true;
}
static bool idOK(const char*s){
  size_t n=strlen(s);if(!n||n>IDLEN)return false;
  for(unsigned i=0;i<n;++i)if(!((s[i]>='a'&&s[i]<='z')||(s[i]>='0'&&s[i]<='9')||(i&&s[i]=='-')))return false;
  return true;
}
static bool verOK(const char*s){
  if(!ascii(s,VERSIONLEN))return false;
  for(;*s;++s)if(!((*s>='a'&&*s<='z')||(*s>='A'&&*s<='Z')||(*s>='0'&&*s<='9')||*s=='.'||*s=='-'))return false;
  return true;
}
static bool valueOK(double v){return isfinite(v)&&v>=-LIMIT&&v<=LIMIT;}
static bool number(const char*s,double&v){
  if(!s||!*s||strlen(s)>30)return false;
  bool digit=false;for(const char*p=s;*p;++p){if(*p>='0'&&*p<='9')digit=true;else if(!strchr("+-eE.",*p))return false;}
  if(!digit)return false;
  char*end=nullptr;errno=0;v=strtod(s,&end);return end&&!*end&&end!=s&&errno!=ERANGE&&valueOK(v);
}
static bool reg(const char*s,uint8_t&n){if(!s||s[0]<'0'||s[0]>'3'||s[1])return false;n=s[0]-'0';return true;}
static char* cut(char*&cursor,char delimiter){
  if(!cursor)return nullptr;char*part=cursor;char*p=strchr(cursor,delimiter);
  if(p){*p=0;cursor=p+1;}else cursor=nullptr;
  return part;
}
static bool op(char*s,Op&o){
  char name[12]{},dst[4]{},arg[32]{},extra[2]{};
  if(sscanf(s,"%11s %3s %31s %1s",name,dst,arg,extra)!=3||!reg(dst,o.dest))return false;
  static constexpr const char* names[]={"set","add","sub","mul","div","copy","addv","subv","mulv","divv"};
  unsigned i=0;while(i<sizeof(names)/sizeof(names[0])&&strcmp(name,names[i]))++i;
  if(i>=sizeof(names)/sizeof(names[0]))return false;o.kind=(OpKind)i;
  return i>=unsigned(OpKind::Copy)?reg(arg,o.src):number(arg,o.number);
}
static uint32_t fingerprint(const char*s,size_t n){
  // Change detection, NOT a signature or authentication check.
  uint32_t h=2166136261u;for(size_t i=0;i<n;++i){h^=(uint8_t)s[i];h*=16777619u;}return h;
}
static bool parse(const char*bytes,size_t n,Program&out,const char*&error){
  memset(&out,0,sizeof(out));error="Invalid CSP/1 package.";
  if(!bytes||!n||n>FILE_MAX){error="CSP/1 files must be 1 to 4096 bytes.";return false;}
  size_t off=0;unsigned row=0;bool id=false,title=false,version=false,description=false;
  while(off<n){
    char line[321];size_t begin=off;while(off<n&&bytes[off]!='\n')++off;
    size_t len=off-begin;if(off<n)++off;if(len&&bytes[begin+len-1]=='\r')--len;
    if(len>=sizeof(line)){error="Package line exceeds 320 characters.";return false;}
    for(size_t i=0;i<len;++i)if((uint8_t)bytes[begin+i]<32||(uint8_t)bytes[begin+i]>126){error="CSP/1 uses printable ASCII text.";return false;}
    memcpy(line,bytes+begin,len);line[len]=0;
    if(!row++){if(strcmp(line,"CSP/1")){error="Unsupported package format. Expected CSP/1.";return false;}continue;}
    if(!len||line[0]=='#')continue;
    char*eq=strchr(line,'=');if(!eq)return false;*eq++=0;
    if(!strcmp(line,"id")){if(id||!idOK(eq))return false;strcpy(out.meta.id,eq);id=true;}
    else if(!strcmp(line,"name")){if(title||!ascii(eq,NAMELEN))return false;strcpy(out.meta.name,eq);title=true;}
    else if(!strcmp(line,"version")){if(version||!verOK(eq))return false;strcpy(out.meta.version,eq);version=true;}
    else if(!strcmp(line,"text")){if(description||!ascii(eq,144,true))return false;strcpy(out.text,eq);description=true;}
    else if(!strcmp(line,"var")){
      char*parts=eq;char*index=cut(parts,'|'),*label=cut(parts,'|'),*initial=cut(parts,'|'),*mode=cut(parts,'|');uint8_t r;double val;
      if(parts||!index||!label||!initial||!mode||!reg(index,r)||out.vars[r].present||!ascii(label,32)||!number(initial,val))return false;
      if(strcmp(mode,"input")&&strcmp(mode,"display"))return false;
      auto&v=out.vars[r];v.present=true;v.input=!strcmp(mode,"input");strcpy(v.label,label);v.initial=val;
    } else if(!strcmp(line,"button")){
      if(out.count>=BUTTONS){error="CSP/1 supports at most six buttons.";return false;}
      char*cmds=eq;char*label=cut(cmds,'|');
      if(!cmds||!ascii(label,32)||strchr(cmds,'|'))return false;
      auto&b=out.buttons[out.count];strcpy(b.label,label);
      while(cmds){char*one=cut(cmds,';');if(b.count>=OPS||!*one||!op(one,b.ops[b.count])){error="Invalid button instruction (max 8).";return false;}++b.count;}
      if(!b.count)return false;++out.count;
    }else{error="Unknown CSP/1 field.";return false;}
  }
  if(!id||!title||!version){error="Package requires id, name and version.";return false;}
  if(!out.count&&!out.text[0]){error="Package must contain text or a button.";return false;}
  for(unsigned b=0;b<out.count;++b)for(unsigned i=0;i<out.buttons[b].count;++i){
    auto&o=out.buttons[b].ops[i];if(!out.vars[o.dest].present||(unsigned(o.kind)>=unsigned(OpKind::Copy)&&!out.vars[o.src].present)){
      error="Button references an undeclared variable.";return false;
    }
  }
  out.meta.fingerprint=fingerprint(bytes,n);error=nullptr;return true;
}
// CSP/2 metadata is parsed without running Lua; source begins after the --- line.
static bool parsePackage(const char*bytes,size_t n,Program&out,size_t&codeOffset,const char*&error){
  codeOffset=0;
  if(!bytes||n<6||memcmp(bytes,"CSP/2",5)||(bytes[5]!='\n'&&bytes[5]!='\r'))return parse(bytes,n,out,error);
  memset(&out,0,sizeof(out));error="Invalid CSP/2 Lua package header.";
  if(n>PACKAGE_MAX){error="Lua package exceeds 16 KiB.";return false;}
  size_t off=0;unsigned row=0;bool id=false,title=false,version=false,runtime=false,assets=false,state=false;
  while(off<n&&off<512&&row<12){
    char line[161];size_t begin=off;while(off<n&&bytes[off]!='\n')++off;
    size_t len=off-begin;if(off<n)++off;if(len&&bytes[begin+len-1]=='\r')--len;
    if(len>=sizeof(line))return false;
    for(size_t i=0;i<len;++i)if((uint8_t)bytes[begin+i]<32||(uint8_t)bytes[begin+i]>126)return false;
    memcpy(line,bytes+begin,len);line[len]=0;
    if(!row++){if(strcmp(line,"CSP/2"))return false;continue;}
    if(!strcmp(line,"---")){
      if(!id||!title||!version||!runtime||off>=n||(out.meta.localState&&!out.meta.readAssets))return false;
      for(size_t i=off;i<n;++i){uint8_t c=bytes[i];if((c<32&&c!='\r'&&c!='\n'&&c!='\t')||c==127){error="Lua package must contain text source, not bytecode.";return false;}}
      codeOffset=off;out.meta.runtime=Runtime::Lua;out.meta.fingerprint=fingerprint(bytes,n);error=nullptr;return true;
    }
    if(!len||line[0]=='#')continue;
    char*eq=strchr(line,'=');if(!eq)return false;*eq++=0;
    if(!strcmp(line,"id")){if(id||!idOK(eq))return false;strcpy(out.meta.id,eq);id=true;}
    else if(!strcmp(line,"name")){if(title||!ascii(eq,NAMELEN))return false;strcpy(out.meta.name,eq);title=true;}
    else if(!strcmp(line,"version")){if(version||!verOK(eq))return false;strcpy(out.meta.version,eq);version=true;}
    else if(!strcmp(line,"runtime")){if(runtime||strcmp(eq,"lua"))return false;runtime=true;}
    else if(!strcmp(line,"assets")){if(assets||strcmp(eq,"read"))return false;assets=true;out.meta.readAssets=true;}
    else if(!strcmp(line,"state")){if(state||strcmp(eq,"local"))return false;state=true;out.meta.localState=true;}
    else return false;
  }
  return false;
}
static bool execute(const Program&p,unsigned button,double values[VARS]){
  if(button>=p.count)return false;double next[VARS];memcpy(next,values,sizeof(next));
  for(unsigned i=0;i<VARS;++i)if(p.vars[i].present&&!valueOK(next[i]))return false;
  const auto&b=p.buttons[button];
  for(unsigned i=0;i<b.count;++i){
    const Op&o=b.ops[i];double&d=next[o.dest];double v=unsigned(o.kind)>=unsigned(OpKind::Copy)?next[o.src]:o.number;
    switch(o.kind){
      case OpKind::Set:case OpKind::Copy:d=v;break;
      case OpKind::Add:case OpKind::AddV:d+=v;break;
      case OpKind::Sub:case OpKind::SubV:d-=v;break;
      case OpKind::Mul:case OpKind::MulV:d*=v;break;
      case OpKind::Div:case OpKind::DivV:if(v==0)return false;d/=v;break;
    }
    if(!valueOK(d))return false;
  }
  memcpy(values,next,sizeof(next));return true;
}
}
