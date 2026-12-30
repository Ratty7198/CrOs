#pragma once
// Bounded parser for common BLE HID keyboard and relative mouse reports.
// HID report IDs are delivered separately by HOGP's Report Reference descriptor.
namespace crowHid {
struct Span {uint16_t bit=0;uint8_t width=0,count=0;};
struct Shape {
 uint8_t id=0;uint16_t bits=0;Span mods,keys,buttons,x,y;
 bool keyboard()const{return keys.width&&keys.count;}
 bool mouse()const{return x.width&&y.width;}
};
struct Map {Shape shapes[12]{};unsigned count=0;
 Shape *find(unsigned id,bool create=false){
   for(unsigned i=0;i<count;i++)if(shapes[i].id==id)return &shapes[i];
   if(!create||count>=12)return nullptr;
   shapes[count].id=id;return &shapes[count++];
 }
};
// Only conventional 6KRO key arrays and relative mouse axes; ignore vendor,
// consumer, absolute coordinate and unsupported NKRO reports.
static bool parse(Map &map,const uint8_t*data,size_t len){
 map=Map{};
 unsigned page=0,size=0,count=0,id=0,usage[32]={},nu=0,minUsage=0,maxUsage=0;bool haveMin=false,haveMax=false;
 struct Global{unsigned page,size,count,id;};Global stack[4];unsigned depth=0;
 for(size_t p=0;p<len;){
   uint8_t tag=data[p++];if(tag==0xFE)return false;
   unsigned n=tag&3;if(n==3)n=4;if(p+n>len)return false;
   uint32_t v=0;for(unsigned j=0;j<n;j++)v|=(uint32_t)data[p++]<<(8*j);
   unsigned type=(tag>>2)&3,t=tag>>4;
   if(type==1){
     if(t==0)page=v;else if(t==7)size=v;else if(t==8){if(v==0||v>255)return false;id=v;}
     else if(t==9)count=v;
     else if(t==10){if(depth==4)return false;stack[depth++]={page,size,count,id};}
     else if(t==11){if(!depth)return false;auto g=stack[--depth];page=g.page;size=g.size;count=g.count;id=g.id;}
   }else if(type==2){
     if(t==0&&nu<32)usage[nu++]=v;else if(t==1){minUsage=v;haveMin=true;}else if(t==2){maxUsage=v;haveMax=true;}
   }else if(type==0){
     if(t==8){
       if(size>32||count>256||size*count>4096)return false;
       Shape*r=map.find(id,true);if(!r||r->bits+size*count>4096)return false;
       unsigned pos=r->bits;r->bits+=size*count;
       if(!(v&1)&&size&&count){
         if(page==7&&!(v&2)&&size==8&&count<=16)r->keys={(uint16_t)pos,8,(uint8_t)count};
         if(page==7&&(v&2)&&size==1&&count==8&&haveMin&&haveMax&&minUsage==0xE0&&maxUsage==0xE7)r->mods={(uint16_t)pos,1,8};
         if(page==9&&(v&2)&&size==1&&count<=8&&haveMin&&minUsage==1)r->buttons={(uint16_t)pos,1,(uint8_t)count};
         if(page==1&&(v&2)&&(v&4)&&size<=16){
           for(unsigned i=0;i<count;i++){unsigned u=i<nu?usage[i]:(haveMin&&haveMax&&minUsage+i<=maxUsage?minUsage+i:0);
             if(u==0x30)r->x={(uint16_t)(pos+i*size),(uint8_t)size,1};
             if(u==0x31)r->y={(uint16_t)(pos+i*size),(uint8_t)size,1};
           }
         }
       }
     }
     nu=0;haveMin=haveMax=false;
   }
 }
 return true;
}
static unsigned bits(const uint8_t*p,size_t n,unsigned bit,unsigned width){
 if(!width||width>16||bit+width>n*8)return 0;
 unsigned v=0;for(unsigned i=0;i<width;i++)v|=((p[(bit+i)/8]>>((bit+i)%8))&1U)<<i;return v;
}
static int signedBits(const uint8_t*p,size_t n,Span s){
 unsigned v=bits(p,n,s.bit,s.width);if(s.width&&v&(1U<<(s.width-1)))return (int)v-(1<<s.width);return (int)v;
}
struct Input {uint8_t type=0,mods=0,keys[16]={},button=0;int16_t dx=0,dy=0;};
static bool decode(const Shape&s,const uint8_t*d,size_t n,Input &out){
 if(n*8<s.bits)return false;
 out=Input{};
 if(s.keyboard()){
   out.type=1;out.mods=bits(d,n,s.mods.bit,s.mods.count);
   for(unsigned i=0;i<s.keys.count;i++)out.keys[i]=bits(d,n,s.keys.bit+i*8,8);
   // HID rollover error: don't turn an invalid packet into misleading keystrokes.
   for(auto k:out.keys)if(k>=1&&k<=3)return false;
   return true;
 }
 if(s.mouse()){
   out.type=2;out.button=bits(d,n,s.buttons.bit,s.buttons.count);
   out.dx=signedBits(d,n,s.x);out.dy=signedBits(d,n,s.y);return true;
 }
 return false;
}
static Shape bootKeyboard(){Shape s;s.bits=64;s.mods={0,1,8};s.keys={16,8,6};return s;}
static Shape bootMouse(){Shape s;s.bits=24;s.buttons={0,1,3};s.x={8,8,1};s.y={16,8,1};return s;}
// UK layout, ASCII plus pound sign. User can select US from settings.
static const char *keyText(uint8_t k,bool shift,bool caps,bool uk,char b[5]){
 b[0]=0;b[1]=0;
 if(k>=4&&k<=29){b[0]=(char)((shift!=caps?'A':'a')+k-4);return b;}
 if(k>=30&&k<=39){const char*un="1234567890";const char*us="!@#$%^&*()";const char*gb="!\"#$%^&*()";
   if(uk&&shift&&k==32){b[0]=(char)0xC2;b[1]=(char)0xA3;b[2]=0;return b;}
   b[0]=(shift?(uk?gb:us):un)[k-30];return b;
 }
 switch(k){
 case 44:b[0]=' ';break;case 45:b[0]=shift?'_':'-';break;case 46:b[0]=shift?'+':'=';break;
 case 47:b[0]=shift?'{':'[';break;case 48:b[0]=shift?'}':']';break;
 case 49:b[0]=shift?(uk?'~':'|'):(uk?'#':'\\');break;
 case 50:b[0]=shift?'~':'#';break;
 case 51:b[0]=shift?':':';';break;case 52:b[0]=shift?(uk?'@':'"'):'\'';break;
 case 53:if(uk&&shift){b[0]=(char)0xC2;b[1]=(char)0xAC;b[2]=0;return b;}b[0]=shift?'~':'`';break;
 case 54:b[0]=shift?'<':',';break;case 55:b[0]=shift?'>':'.';break;case 56:b[0]=shift?'?':'/';break;
 case 100:b[0]=shift?'|':'\\';break;
 default:if(k>=89&&k<=98)b[0]="1234567890"[k-89];else if(k==99)b[0]='.';break;
 }
 return b;
}
}
