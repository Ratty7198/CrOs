#pragma once
// Shared asynchronous SD worker for View, Paint and Term. No filesystem work in LVGL.
#include <esp_heap_caps.h>
#ifndef CROWVIEW_JPEG
#define CROWVIEW_JPEG 0
#endif
#ifndef CROWVIEW_PNG
#define CROWVIEW_PNG 0
#endif
#if CROWVIEW_JPEG
#include <JPEGDEC.h>
#endif
#if CROWVIEW_PNG
#include <PNGdec.h>
#endif
namespace crowDiskApps {
static constexpr unsigned LIMIT=96,VIEW_W=780,VIEW_H=364,PAINT_W=660,PAINT_H=352;
enum class Job:uint8_t {Scan,Load,Save,List};
enum class Phase:uint8_t {Idle,Queued,Working,Done};
struct Photo {char path[storage::PATH];};
struct Work {
  Job job; int index; uint16_t *snapshot;
  char path[storage::PATH];
};
static Work work{};
static std::atomic<Phase> phase{Phase::Idle};
static bool ready=false,ok=false;
static char message[160]={},listing[1600]={};
static Photo *photos=nullptr;
static unsigned photoCount=0,visited=0;
static bool scanLimited=false,scanError=false;
static uint16_t *picture=nullptr;
static unsigned pictureW=0,pictureH=0;
static uint32_t revision=UINT32_MAX;
static uint16_t rgb565(unsigned r,unsigned g,unsigned b){return ((r&248)<<8)|((g&252)<<3)|(b>>3);}
static uint16_t *pixels(unsigned w,unsigned h){
  if(!w||!h||w>4096||h>4096)return nullptr;
  return static_cast<uint16_t*>(heap_caps_malloc((size_t)w*h*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
}
static void fit(unsigned iw,unsigned ih,unsigned &ow,unsigned &oh){
  ow=iw;oh=ih;
  if(ow>VIEW_W){ow=VIEW_W;oh=(uint64_t)ih*ow/iw;if(!oh)oh=1;}
  if(oh>VIEW_H){oh=VIEW_H;ow=(uint64_t)iw*oh/ih;if(!ow)ow=1;}
}
static bool allocatePicture(unsigned w,unsigned h){
  if(!w||!h||w>4096||h>4096)return false;
  fit(w,h,pictureW,pictureH);picture=pixels(pictureW,pictureH);
  if(picture)memset(picture,0,(size_t)pictureW*pictureH*2);
  return picture!=nullptr;
}
static bool ext(const char *p,const char *e){const char *x=strrchr(p,'.');return x&&!strcasecmp(x,e);}
static bool validPhoto(const char *p){return ext(p,".bmp")||(CROWVIEW_JPEG&&(ext(p,".jpg")||ext(p,".jpeg")))||(CROWVIEW_PNG&&ext(p,".png"));}
static int compare(const void*a,const void*b){return strcasecmp(static_cast<const Photo*>(a)->path,static_cast<const Photo*>(b)->path);}
static void walk(const char *path,unsigned depth){
  if(photoCount>=LIMIT||visited>=4096){scanLimited=true;return;}
  char full[storage::PATH+16];if(!storage::fullPath(full,sizeof(full),path))return;
  DIR*d=opendir(full);if(!d){scanError=true;return;}
  while(photoCount<LIMIT&&visited<4096){
    errno=0;dirent*e=readdir(d);if(!e){if(errno)scanError=true;break;}
    if(e->d_name[0]=='.')continue;++visited;
    char rel[storage::PATH],name[storage::PATH+16];
    if(!storage::childPath(rel,sizeof(rel),path,e->d_name)||!storage::fullPath(name,sizeof(name),rel))continue;
    struct stat st{};if(stat(name,&st))continue;
    if(S_ISDIR(st.st_mode)){if(depth<3)walk(rel,depth+1);}
    else if(S_ISREG(st.st_mode)&&validPhoto(rel))storage::copy(photos[photoCount++].path,storage::PATH,rel);
    if(!(visited%64))vTaskDelay(1);
  }
  if(photoCount>=LIMIT||visited>=4096)scanLimited=true;
  closedir(d);
}
static bool scan(){
  photoCount=visited=0;scanLimited=scanError=false;
  if(!photos)photos=static_cast<Photo*>(heap_caps_malloc(sizeof(Photo)*LIMIT,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if(!photos)return false;
  walk("/",0);qsort(photos,photoCount,sizeof(Photo),compare);
  snprintf(message,sizeof(message),"%u picture(s)%s%s.",photoCount,scanLimited?" (scan limit reached)":"",scanError?" - some folders unreadable":"");
  return !scanError||photoCount;
}
static uint16_t u16(const uint8_t*p){return (uint16_t)p[0]|((uint16_t)p[1]<<8);}
static uint32_t u32(const uint8_t*p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void put16(uint8_t *p,uint16_t v){p[0]=v;p[1]=v>>8;}
static void put32(uint8_t *p,uint32_t v){put16(p,v);put16(p+2,v>>16);}
static bool bmp(FILE*f){
  uint8_t h[54];if(fseek(f,0,SEEK_END))return false;long len=ftell(f);
  if(len<54||fseek(f,0,SEEK_SET)||fread(h,1,54,f)!=54||memcmp(h,"BM",2)||u32(h+14)<40||u16(h+26)!=1)return false;
  int32_t iw=(int32_t)u32(h+18),signedH=(int32_t)u32(h+22);
  unsigned bpp=u16(h+28);uint32_t compression=u32(h+30),dib=u32(h+14),off=u32(h+10);
  if(iw<=0||iw>4096||!signedH||signedH==INT32_MIN)return false;
  unsigned ih=signedH<0?-signedH:signedH;if(ih>4096)return false;
  // CroS screenshots are little-endian RGB565, BI_BITFIELDS, with explicit masks.
  // Also retain normal uncompressed 24/32-bit BMP support (including Paint).
  bool rgb16=bpp==16&&compression==3;
  if(!rgb16&&(compression!=0||(bpp!=24&&bpp!=32)))return false;
  if(off<54||uint64_t(dib)+14>off)return false;
  if(rgb16){
    uint8_t masks[12];if((dib!=40&&dib<52)||off<66||fread(masks,1,sizeof(masks),f)!=sizeof(masks)||
      u32(masks)!=0xF800||u32(masks+4)!=0x07E0||u32(masks+8)!=0x001F)return false;
  }
  uint32_t rowBytes=((unsigned)iw*(bpp/8)+3)&~3u;
  if((uint64_t)off+(uint64_t)rowBytes*ih>(uint64_t)len||!allocatePicture(iw,ih))return false;
  uint8_t *row=static_cast<uint8_t*>(heap_caps_malloc(rowBytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if(!row)return false;
  bool good=true;
  for(unsigned y=0;y<pictureH;++y){
    unsigned sy=(uint64_t)y*ih/pictureH,fy=signedH>0?ih-1-sy:sy;
    if(fseek(f,(long)(off+(uint64_t)fy*rowBytes),SEEK_SET)||fread(row,1,rowBytes,f)!=rowBytes){good=false;break;}
    for(unsigned x=0;x<pictureW;++x){
      const uint8_t *p=row+((uint64_t)x*iw/pictureW)*(bpp/8);
      picture[y*pictureW+x]=rgb16?u16(p):rgb565(p[2],p[1],p[0]);
    }
    if(!(y%16))vTaskDelay(1);
  }
  free(row);return good;
}
#if CROWVIEW_JPEG || CROWVIEW_PNG
static unsigned sourceW=0,sourceH=0;
static void block(const uint16_t *data,unsigned x,unsigned y,unsigned w,unsigned h){
  if(!picture||!sourceW||!sourceH||x>=sourceW||y>=sourceH)return;
  unsigned endX=x+w>sourceW?sourceW:x+w, endY=y+h>sourceH?sourceH:y+h;
  unsigned dx0=((uint64_t)x*pictureW+sourceW-1)/sourceW,dx1=((uint64_t)endX*pictureW+sourceW-1)/sourceW;
  unsigned dy0=((uint64_t)y*pictureH+sourceH-1)/sourceH,dy1=((uint64_t)endY*pictureH+sourceH-1)/sourceH;
  for(unsigned dy=dy0;dy<dy1;++dy)for(unsigned dx=dx0;dx<dx1;++dx)
    picture[dy*pictureW+dx]=data[((uint64_t)dy*sourceH/pictureH-y)*w+((uint64_t)dx*sourceW/pictureW-x)];
}
static uint8_t *readCompressed(FILE *f,int &len){
  if(fseek(f,0,SEEK_END))return nullptr;long n=ftell(f);
  if(n<=0||n>8*1024*1024||fseek(f,0,SEEK_SET))return nullptr;
  uint8_t*p=static_cast<uint8_t*>(heap_caps_malloc(n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if(p&&fread(p,1,n,f)==(size_t)n){len=n;return p;}free(p);return nullptr;
}
#endif
#if CROWVIEW_JPEG
static int jpegDraw(JPEGDRAW *d){if(d->x>=0&&d->y>=0&&d->iWidth>0&&d->iHeight>0)block(d->pPixels,d->x,d->y,d->iWidth,d->iHeight);return 1;}
static bool jpeg(FILE*f){
  int n=0;uint8_t*bytes=readCompressed(f,n);if(!bytes)return false;
  JPEGDEC *decoder=new(std::nothrow) JPEGDEC();bool good=false;
  if(decoder&&decoder->openRAM(bytes,n,jpegDraw)){
    sourceW=decoder->getWidth();sourceH=decoder->getHeight();
    if(allocatePicture(sourceW,sourceH)){decoder->setPixelType(RGB565_LITTLE_ENDIAN);good=decoder->decode(0,0,0)!=0;}
    decoder->close();
  }
  delete decoder;free(bytes);return good;
}
#endif
#if CROWVIEW_PNG
static PNG *pngDecoder=nullptr;
static uint16_t *pngRow=nullptr;
static int pngDraw(PNGDRAW*d){if(!pngRow||!pngDecoder||d->y<0||(unsigned)d->y>=sourceH)return 0;
  pngDecoder->getLineAsRGB565(d,pngRow,PNG_RGB565_LITTLE_ENDIAN,0xFFFFFFFF);
  block(pngRow,0,d->y,sourceW,1);return 1;}
static bool png(FILE*f){
  int n=0;uint8_t*bytes=readCompressed(f,n);if(!bytes)return false;
  pngDecoder=new(std::nothrow) PNG();bool good=false;
  if(pngDecoder&&pngDecoder->openRAM(bytes,n,pngDraw)==PNG_SUCCESS){
    sourceW=pngDecoder->getWidth();sourceH=pngDecoder->getHeight();
    if(sourceW<=2048&&allocatePicture(sourceW,sourceH)){
      pngRow=pixels(sourceW,1);
      if(pngRow)good=pngDecoder->decode(nullptr,0)==PNG_SUCCESS;
    }
    pngDecoder->close();
  }
  free(pngRow);pngRow=nullptr;delete pngDecoder;pngDecoder=nullptr;free(bytes);return good;
}
#endif
static bool load(int index){
  free(picture);picture=nullptr;pictureW=pictureH=0;
  if(index<0||(unsigned)index>=photoCount||!photos)return false;
  const char *p=photos[index].path;char full[storage::PATH+16];
  if(!storage::fullPath(full,sizeof(full),p))return false;
  FILE*f=fopen(full,"rb");if(!f)return false;
  bool good=false;
  if(ext(p,".bmp"))good=bmp(f);
#if CROWVIEW_JPEG
  else if(ext(p,".jpg")||ext(p,".jpeg"))good=jpeg(f);
#endif
#if CROWVIEW_PNG
  else if(ext(p,".png"))good=png(f);
#endif
  fclose(f);if(!good){free(picture);picture=nullptr;pictureW=pictureH=0;}
  if(good)snprintf(message,sizeof(message),"%s  |  %u x %u displayed",crowPlayer::baseName(p),pictureW,pictureH);
  return good;
}
static bool writeBmp(FILE*f,const uint16_t *src,unsigned w,unsigned h){
  if(!src||!w||!h||w>4096||h>4096)return false;
  unsigned rowBytes=(w*3+3)&~3u;uint8_t header[54]={};
  memcpy(header,"BM",2);put32(header+2,54+rowBytes*h);put32(header+10,54);put32(header+14,40);
  put32(header+18,w);put32(header+22,h);put16(header+26,1);put16(header+28,24);put32(header+34,rowBytes*h);
  if(fwrite(header,1,54,f)!=54)return false;
  uint8_t *row=static_cast<uint8_t*>(heap_caps_malloc(rowBytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));if(!row)return false;
  memset(row,0,rowBytes);bool good=true;
  for(unsigned y=h;y>0;--y){
    for(unsigned x=0;x<w;++x){uint16_t c=src[(y-1)*w+x];row[3*x]=(c&31)*255/31;row[3*x+1]=((c>>5)&63)*255/63;row[3*x+2]=(c>>11)*255/31;}
    if(fwrite(row,1,rowBytes,f)!=rowBytes){good=false;break;}if(!(y%16))vTaskDelay(1);
  }
  free(row);return good;
}
static bool save(const uint16_t*src){
  char rel[32],full[storage::PATH+16];int fd=-1;
  for(unsigned i=1;i<=9999;++i){
    snprintf(rel,sizeof(rel),"/Paint%04u.bmp",i);if(!storage::fullPath(full,sizeof(full),rel))return false;
    fd=open(full,O_WRONLY|O_CREAT|O_EXCL,0666);if(fd>=0)break;if(errno!=EEXIST)return false;
    if(!(i%64))vTaskDelay(1);
  }
  if(fd<0)return false;
  FILE*f=fdopen(fd,"wb");if(!f){close(fd);unlink(full);return false;}
  bool good=writeBmp(f,src,PAINT_W,PAINT_H);
  if(fflush(f)||fsync(fd))good=false;
  if(fclose(f))good=false;
  if(!good){unlink(full);return false;}
  snprintf(message,sizeof(message),"Saved %s",rel);return true;
}
static bool list(const char *rel){
  listing[0]=0;char path[storage::PATH+16];if(!storage::fullPath(path,sizeof(path),rel))return false;
  DIR*d=opendir(path);if(!d)return false;
  unsigned n=0;size_t used=0;bool good=true;
  while(n<24){
    errno=0;dirent*e=readdir(d);if(!e){if(errno)good=false;break;}
    if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
    char clean[65];snprintf(clean,sizeof(clean),"%.64s",e->d_name);
    for(char*p=clean;*p;++p)if((unsigned char)*p<32)*p='?';
    int add=snprintf(listing+used,sizeof(listing)-used,"%s\n",clean);
    if(add<0||(size_t)add>=sizeof(listing)-used){listing[sizeof(listing)-1]=0;break;}
    used+=add;++n;
  }
  closedir(d);if(!n)snprintf(listing,sizeof(listing),"(empty)\n");
  else if(n==24&&used+15<sizeof(listing))strcpy(listing+used,"... more files\n");
  return good;
}
static void process(){
    if(phase.load()==Phase::Queued){
      phase.store(Phase::Working);message[0]=0;ok=false;
      switch(work.job){
        case Job::Scan:ok=scan();break;
        case Job::Load:ok=load(work.index);break;
        case Job::Save:ok=save(work.snapshot);free(work.snapshot);work.snapshot=nullptr;break;
        case Job::List:ok=list(work.path);break;
      }
      if(!ok&&!message[0])snprintf(message,sizeof(message),"SD operation failed or file format unsupported.");
      phase.store(Phase::Done);
    }
}
static void task(void*){
  for(;;){
    process();
    vTaskDelay(pdMS_TO_TICKS(15)>0?pdMS_TO_TICKS(15):1);
  }
}
static void init(){ready=xTaskCreate(task,"crow-disk-apps",12288,nullptr,1,nullptr)==pdPASS;}
static bool available(){return ready&&phase.load()==Phase::Idle&&storage::ui.mounted&&!storage::blocked();}
static bool submit(Job j,int i=-1,uint16_t *snapshot=nullptr,const char*path="/"){
  if(!available()||!storage::safeRelative(path))return false;
  work.job=j;work.index=i;work.snapshot=snapshot;storage::copy(work.path,sizeof(work.path),path);
  storage::appLease.store(true);phase.store(Phase::Queued);return true;
}
} // namespace crowDiskApps
