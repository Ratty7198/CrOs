#pragma once
#include "CrowGameEngines.h"
namespace crowGameCanvas {
using namespace crowGameRules;
// One PSRAM canvas, used only for an open game. No audio, network or SD dependency.
enum class Game:uint8_t{Word,Solitaire,Chess,Naval,Mahjong,Paddle,Blocks,Space};
static constexpr int W=760,H=392;
static constexpr const char* names[]={"Word Search","Solitaire","Chess","Naval Battle","Mahjong","Paddle Tennis","Falling Blocks","Space Defence"};
static Game mode=Game::Word;
static lv_obj_t *win=nullptr,*canvas=nullptr,*status=nullptr,*controls[5]{},*newBtn=nullptr;
static lv_timer_t *timer=nullptr;
static lv_image_dsc_t desc{};
static uint16_t *pixels=nullptr;
static char displayedStatus[160]{};
static bool paused=true,computer=true;static int chessSelected=-1,promotion=chess::Queen;
static uint32_t nextChess=0;
static words::Game ws;static solitaire::Game sol;static chess::State ch;static naval::Game nav;
static mahjong::Game mj;static paddle::Game pt;static blocks::Game bl;static space::Game sp;
static constexpr uint16_t gray(unsigned v){return ((v>>3)<<11)|((v>>2)<<5)|(v>>3);}
static constexpr uint16_t PIX_WHITE=gray(255),PIX_BLACK=gray(20),PIX_LIGHT=gray(232),PIX_MID=gray(195),PIX_DARK=gray(100);
static void rect(int x,int y,int w,int h,uint16_t c){
  if(!pixels||w<=0||h<=0)return;int x2=bound(x+w,0,W),y2=bound(y+h,0,H);x=bound(x,0,W);y=bound(y,0,H);
  for(int yy=y;yy<y2;++yy){uint16_t *p=pixels+yy*W+x;for(int xx=x;xx<x2;++xx)*p++=c;}
}
static void frame(int x,int y,int w,int h,uint16_t c=PIX_BLACK){rect(x,y,w,1,c);rect(x,y+h-1,w,1,c);rect(x,y,1,h,c);rect(x+w-1,y,1,h,c);}
static void line(int x,int y,int xx,int yy,uint16_t c=PIX_BLACK){
  int dx=abs(xx-x),dy=-abs(yy-y),sx=x<xx?1:-1,sy=y<yy?1:-1,e=dx+dy;
  for(;;){rect(x,y,1,1,c);if(x==xx&&y==yy)break;int a=e*2;if(a>=dy){e+=dy;x+=sx;}if(a<=dx){e+=dx;y+=sy;}}
}
static void dot(int x,int y,int r,uint16_t c){for(int yy=-r;yy<=r;++yy)for(int xx=-r;xx<=r;++xx)if(xx*xx+yy*yy<=r*r)rect(x+xx,y+yy,1,1,c);}
// 5x7 original fixed-width bitmap letterforms. This avoids extra fonts / LVGL objects.
static const uint8_t font[36][7]={
{14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
{30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},
{7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
{17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
{30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
{17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
{14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
{30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
{14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,1,14}};
static int textWidth(const char*s,int scale){return strlen(s)*6*scale-scale;}
static void text(int x,int y,const char*s,int scale=2,uint16_t c=PIX_BLACK){
  for(;*s;++s,x+=6*scale){
    char a=*s;if(a>='a'&&a<='z')a-=32;int i=a>='A'&&a<='Z'?a-'A':a>='0'&&a<='9'?26+a-'0':-1;
    if(i>=0){for(int r=0;r<7;++r)for(int k=0;k<5;++k)if(font[i][r]&(16>>k))rect(x+k*scale,y+r*scale,scale,scale,c);}
    else if(a=='-')rect(x,y+3*scale,5*scale,scale,c);
    else if(a==':'){rect(x+2*scale,y+2*scale,scale,scale,c);rect(x+2*scale,y+5*scale,scale,scale,c);}
    else if(a=='.')rect(x+2*scale,y+6*scale,scale,scale,c);
    else if(a=='/'){for(int k=0;k<5;++k)rect(x+(4-k)*scale,y+(1+k)*scale,scale,scale,c);}
    else if(a=='+'){rect(x,y+3*scale,5*scale,scale,c);rect(x+2*scale,y+scale,scale,5*scale,c);}
    else if(a=='?'){rect(x+scale,y,3*scale,scale,c);rect(x+4*scale,y+scale,scale,2*scale,c);rect(x+2*scale,y+3*scale,2*scale,scale,c);rect(x+2*scale,y+4*scale,scale,scale,c);rect(x+2*scale,y+6*scale,scale,scale,c);}
  }
}
static void center(int x,int y,const char*s,int scale=2,uint16_t c=PIX_BLACK){text(x-textWidth(s,scale)/2,y,s,scale,c);}
static void heading(int x,int y,const char*s){text(x,y,s,2);}
static void putStatus(const char*s){if(status&&strcmp(displayedStatus,s)){snprintf(displayedStatus,sizeof(displayedStatus),"%s",s);networkLabel(status,displayedStatus);}}
static void drawWords(){
  const int x=20,y=12,sz=36;
  for(int i=0;i<words::N*words::N;++i){int xx=x+i%10*sz,yy=y+i/10*sz;
    uint16_t bg=i==ws.selected?PIX_BLACK:ws.lit[i]?PIX_MID:PIX_WHITE;rect(xx,yy,sz,sz,bg);frame(xx,yy,sz,sz,PIX_MID);
    char b[]={ws.grid[i],0};center(xx+sz/2,yy+9,b,2,i==ws.selected?PIX_WHITE:PIX_BLACK);}
  heading(410,17,"FIND THESE WORDS");for(int i=0;i<words::COUNT;++i){int yy=52+i*36;frame(410,yy,19,19);
    if(ws.found[i]){line(413,yy+10,418,yy+15);line(418,yy+15,427,yy+3);}
    text(444,yy+2,ws.targetWord(i),3,ws.found[i]?PIX_DARK:PIX_BLACK);}
  char b[90];snprintf(b,sizeof(b),ws.done==words::COUNT?"All %d words found!":"%d / 8 found. Tap first and last letter of a word.",ws.done);putStatus(b);
}
static constexpr int CARD_W=91,CARD_H=60,CPITCH=104,TX=15,TY=100;
static int cardStep(const solitaire::Pile&p){return p.n>1?bound((H-TY-CARD_H-5)/(p.n-1),7,24):24;}
static const char* const suitName[]={"H","D","C","S"};
static void suitIcon(int x,int y,int s,uint16_t col){
  if(s==0){dot(x-5,y-4,5,col);dot(x+5,y-4,5,col);for(int i=0;i<10;++i)rect(x-9+i,y+i,19-i*2,1,col);}
  else if(s==1){for(int i=-9;i<=9;++i)rect(x-(9-abs(i)),y+i,2*(9-abs(i))+1,1,col);}
  else if(s==2){dot(x,y-6,5,col);dot(x-6,y+1,5,col);dot(x+6,y+1,5,col);rect(x-2,y+2,5,9,col);}
  else{for(int i=0;i<10;++i)rect(x-i,y-9+i,2*i+1,1,col);dot(x-5,y+2,5,col);dot(x+5,y+2,5,col);rect(x-2,y+4,5,8,col);}
}
static void card(int x,int y,int c,bool selected=false,int hidden=0){
  uint16_t fg=selected?PIX_WHITE:PIX_BLACK,bg=selected?PIX_BLACK:PIX_WHITE;
  rect(x,y,CARD_W,CARD_H,hidden?PIX_MID:bg);frame(x,y,CARD_W,CARD_H,PIX_BLACK);
  if(hidden){for(int i=3;i<CARD_W-3;i+=7)rect(x+i,y+4,2,CARD_H-8,PIX_DARK);return;}
  if(c<0){frame(x+3,y+3,CARD_W-6,CARD_H-6,PIX_MID);return;}
  int r=solitaire::rank(c),s=solitaire::suit(c);char b[7];
  if(r==1)strcpy(b,"A");else if(r==11)strcpy(b,"J");else if(r==12)strcpy(b,"Q");else if(r==13)strcpy(b,"K");else snprintf(b,sizeof(b),"%d",r);
  text(x+5,y+5,b,2,fg);text(x+CARD_W-17,y+5,suitName[s],2,fg);
  suitIcon(x+CARD_W/2,y+40,s,fg);if(s<2)frame(x+2,y+2,CARD_W-4,CARD_H-4,selected?PIX_WHITE:PIX_MID);
}
static void drawSolitaire(){
  text(15,5,"STOCK",1);text(119,5,"WASTE",1);text(327,5,"FOUNDATIONS",1);
  card(15,18,-1,false,sol.stock.n?1:0);
  if(!sol.stock.n)center(15+CARD_W/2,41,"RECYCLE",1);
  card(119,18,sol.waste.n?sol.waste.card[sol.waste.n-1]:-1,sol.source==7);
  for(int i=0;i<4;++i){int x=327+i*CPITCH;card(x,18,sol.foundation[i]?i*13+sol.foundation[i]-1:-1,sol.source==8+i);if(!sol.foundation[i])center(x+CARD_W/2,40,suitName[i],3,PIX_DARK);}
  for(int i=0;i<7;++i){int x=TX+i*CPITCH;const auto&p=sol.tableau[i];if(!p.n)card(x,TY,-1);
    int step=cardStep(p);for(int j=0;j<p.n;++j)card(x,TY+j*step,p.card[j],sol.source==i&&j>=sol.at,j<p.hidden);}
  char b[128];snprintf(b,sizeof(b),sol.done()==52?"All cards in foundations!":"Foundation %d / 52 | Moves %d | Tap card(s), then destination.",sol.done(),sol.moves);putStatus(b);
}
static constexpr int CX=20,CY=15,CS=45;
static int chessResult=0;
static void chessPiece(int x,int y,int p){
  if(!p)return;uint16_t fg=p>0?PIX_BLACK:PIX_WHITE,bg=p>0?PIX_WHITE:PIX_BLACK;
  int r=17;dot(x+CS/2,y+CS/2,r,PIX_BLACK);dot(x+CS/2,y+CS/2,r-2,bg);
  static const char glyph[]=" PNBRQK";char b[]={glyph[abs(p)],0};center(x+CS/2,y+13,b,3,fg);
}
static void drawChess(){
  for(int i=0;i<64;++i){int x=CX+i%8*CS,y=CY+i/8*CS;uint16_t bg=((i%8+i/8)%2)?PIX_MID:PIX_WHITE;
    if(chessSelected==i)bg=PIX_DARK;rect(x,y,CS,CS,bg);frame(x,y,CS,CS,gray(155));chessPiece(x,y,ch.b[i]);
    if(chessSelected>=0&&ch.legal(chessSelected,i)){dot(x+CS-7,y+CS-7,4,PIX_BLACK);dot(x+CS-7,y+CS-7,2,PIX_WHITE);}
  }
  for(int i=0;i<8;++i){char a[]={(char)('A'+i),0},r[]={(char)('8'-i),0};center(CX+i*CS+CS/2,3,a,1);text(4,CY+i*CS+18,r,1);}
  heading(418,35,ch.turn>0?"WHITE TO MOVE":"BLACK TO MOVE");
  text(418,73,computer?"COMPUTER: BLACK":"LOCAL TWO PLAYER",2);
  text(418,113,"PIECES",2);
  const char* const rows[]={"K  KING","Q  QUEEN","R  ROOK","B  BISHOP","N  KNIGHT","P  PAWN"};
  for(int i=0;i<6;++i)text(418,145+i*34,rows[i],2);
  if(chessResult)putStatus(chessResult==1?"Checkmate. White wins.":chessResult==-1?"Checkmate. Black wins.":"Draw: stalemate, insufficient material or 50 moves.");
  else if(ch.check(ch.turn))putStatus(ch.turn>0?"White is in check.":"Black is in check.");
  else putStatus(computer&&ch.turn<0?"Computer is thinking...":"Select a piece, then a legal destination.");
}
static constexpr int NX0=13,NX1=394,NY=47,NS=48;
static void fleet(const naval::Fleet&f,int x,bool own){
  for(int i=0;i<naval::N*naval::N;++i){int xx=x+i%naval::N*NS,yy=NY+i/naval::N*NS;bool shown=f.ship[i]&&(own||f.shot[i]||nav.outcome);
    rect(xx,yy,NS,NS,shown?PIX_MID:PIX_WHITE);frame(xx,yy,NS,NS,gray(145));
    if(shown){rect(xx+5,yy+5,NS-10,NS-10,PIX_DARK);frame(xx+5,yy+5,NS-10,NS-10);}
    if(f.shot[i]){if(f.ship[i]){line(xx+12,yy+12,xx+NS-13,yy+NS-13,PIX_WHITE);line(xx+12,yy+NS-13,xx+NS-13,yy+12,PIX_WHITE);center(xx+NS/2,yy+13,"X",3,PIX_WHITE);}
      else dot(xx+NS/2,yy+NS/2,5,PIX_DARK);}
  }
}
static void drawNaval(){
  heading(NX0,12,"YOUR FLEET");heading(NX1,12,"ENEMY WATERS");
  char b[80];snprintf(b,sizeof(b),"%d CELLS",nav.player.remaining());text(NX0+240,16,b,1);
  snprintf(b,sizeof(b),"%d CELLS",nav.enemy.remaining());text(NX1+240,16,b,1);
  fleet(nav.player,NX0,true);fleet(nav.enemy,NX1,false);
  if(nav.outcome)putStatus(nav.outcome==1?"Enemy fleet destroyed! You win.":"Your fleet was lost. Try a new game.");
  else if(nav.lastPlayer>=0){snprintf(b,sizeof(b),"%s | Enemy %s | Turn %d",nav.enemy.ship[nav.lastPlayer]?"Hit!":"Miss.",nav.lastEnemy>=0&&nav.player.ship[nav.lastEnemy]?"hit":"missed",nav.turns);putStatus(b);}
  else putStatus("Fleets deployed. Tap an enemy square to fire.");
}
static constexpr int MX=23,MY=44,MW=82,MH=78;
static void mjPos(const mahjong::Tile&t,int&x,int&y){x=MX+t.x*MW+4*t.z;y=MY+t.y*MH-6*t.z;}
static void drawMahjong(){
  char b[60];snprintf(b,sizeof(b),"TILES LEFT: %d     AVAILABLE PAIRS: %d",mj.left,mj.availablePairs());heading(23,11,b);
  for(int i=0;i<mahjong::COUNT;++i)if(mj.tiles[i].live){const auto&t=mj.tiles[i];int x,y;mjPos(t,x,y);bool available=mj.free(i),sel=mj.selected==i;
    rect(x+4,y+5,MW-8,MH-9,PIX_DARK);rect(x,y,MW-8,MH-9,sel?PIX_BLACK:available?PIX_WHITE:PIX_LIGHT);frame(x,y,MW-8,MH-9);
    int v=t.symbol,kind=v/7,num=v%7+1;uint16_t col=sel?PIX_WHITE:PIX_BLACK;
    const char*const type[]={"DOT","BAM","WAN"};center(x+(MW-8)/2,y+8,type[kind],1,col);
    if(kind==0){for(int k=0;k<num;++k){int dx=x+18+(k%3)*17,dy=y+25+(k/3)*13;dot(dx,dy,4,col);}}
    else if(kind==1){for(int k=0;k<num;++k){int dx=x+17+(k%4)*12,dy=y+25+(k/4)*15;rect(dx,dy,4,12,col);rect(dx-3,dy+5,10,2,col);}}
    else{snprintf(b,sizeof(b),"%d",num);center(x+(MW-8)/2,y+25,b,4,col);}
    if(available)rect(x+6,y+MH-16,MW-20,2,col);
  }
  if(!mj.left)putStatus("All pairs cleared!");else if(!mj.availablePairs())putStatus("No exposed pairs remain. Start a new deal.");else putStatus("Match identical exposed tiles. A free tile has at least one open side.");
}
static constexpr int PX=30,PY=45;
static void drawPaddle(){
  char b[64];snprintf(b,sizeof(b),"YOU %d        COMPUTER %d",pt.human,pt.cpu);center(W/2,10,b,3);
  rect(PX,PY,paddle::W,paddle::H,PIX_LIGHT);frame(PX,PY,paddle::W,paddle::H);frame(PX+4,PY+4,paddle::W-8,paddle::H-8,PIX_MID);
  for(int y=PY+14;y<PY+paddle::H-10;y+=18)rect(PX+paddle::W/2,y,2,9,PIX_DARK);
  rect(PX+14,PY+int(pt.player)-paddle::PH/2,10,paddle::PH,PIX_BLACK);rect(PX+paddle::W-24,PY+int(pt.opponent)-paddle::PH/2,10,paddle::PH,PIX_BLACK);
  dot(PX+int(pt.ballX),PY+int(pt.ballY),6,PIX_BLACK);
  if(pt.over)putStatus(pt.human>=7?"You won the match!":"Computer won the match.");
  else putStatus(paused?"Press Start. First to 7 wins.":"Drag anywhere on the court to move your paddle.");
}
static constexpr int BX=190,BY=11,BS=26;
static void drawBlocks(){
  rect(BX,BY,blocks::W*BS,blocks::H*BS,PIX_LIGHT);
  for(int r=0;r<blocks::H;++r)for(int c=0;c<blocks::W;++c){int x=BX+c*BS,y=BY+r*BS;frame(x,y,BS,BS,PIX_MID);if(bl.grid[r][c]){rect(x+2,y+2,BS-4,BS-4,PIX_DARK);frame(x+2,y+2,BS-4,BS-4);}}
  if(!bl.over){int ghost=bl.ghost();for(int r=0;r<4;++r)for(int c=0;c<4;++c)if(bl.piece&(1u<<(r*4+c))){
    if(ghost+r>=0)frame(BX+(bl.x+c)*BS+3,BY+(ghost+r)*BS+3,BS-6,BS-6,PIX_DARK);
    if(bl.y+r>=0){int x=BX+(bl.x+c)*BS,y=BY+(bl.y+r)*BS;rect(x+2,y+2,BS-4,BS-4,PIX_BLACK);frame(x+4,y+4,BS-8,BS-8,PIX_WHITE);}}}
  char b[40];heading(25,45,"SCORE");snprintf(b,sizeof(b),"%d",bl.score);text(25,75,b,3);heading(25,145,"ROWS");snprintf(b,sizeof(b),"%d",bl.rows);text(25,175,b,3);
  heading(465,45,"NEXT PIECE");uint16_t n=blocks::shapes[bl.next];for(int r=0;r<4;++r)for(int c=0;c<4;++c)if(n&(1u<<(r*4+c))){rect(465+c*24,78+r*24,22,22,PIX_BLACK);frame(467+c*24,80+r*24,18,18,PIX_WHITE);}
  putStatus(bl.over?"The well is full. Start a new game.":paused?"Press Start. Clear complete rows.":"Mixed shapes. Complete rows to score; the fall speed increases.");
}
static constexpr int SX=35,SY=40;
static void drawSpace(){
  char b[80];snprintf(b,sizeof(b),"SCORE %d    WAVE %d    HULL %d",sp.score,sp.wave,sp.hull);center(W/2,12,b,3);
  rect(SX,SY,space::W,space::H,PIX_WHITE);frame(SX,SY,space::W,space::H);
  // Original hovering drones and triangular interceptor; no game artwork imported.
  for(const auto&d:sp.drones)if(d.live){int x=SX+d.x,y=SY+d.y;rect(x-18,y-7,36,14,PIX_DARK);frame(x-18,y-7,36,14);rect(x-8,y-12,16,10,PIX_BLACK);rect(x-12,y,7,3,PIX_WHITE);rect(x+5,y,7,3,PIX_WHITE);}
  for(const auto&b:sp.bolts)if(b.live)rect(SX+b.x-1,SY+b.y-7,3,9,PIX_BLACK);
  for(const auto&b:sp.hazards)if(b.live)dot(SX+b.x,SY+b.y,4,PIX_DARK);
  int x=SX+sp.x,y=SY+space::H-18;for(int i=0;i<18;++i)rect(x-i,y-17+i,i*2+1,1,PIX_BLACK);rect(x-19,y,39,6,PIX_BLACK);
  rect(x-10,y+7,5,3,PIX_DARK);rect(x+6,y+7,5,3,PIX_DARK);
  putStatus(sp.over?"Hull lost. Start a new mission.":paused?"Press Start. Drag to steer the interceptor.":sp.autoFire?"Auto-fire on. Drag to avoid hazards.":"Drag to steer; tap Fire to launch a shot.");
}
static bool arcade(){return mode==Game::Paddle||mode==Game::Blocks||mode==Game::Space;}
static void render(){
  if(!pixels||!canvas)return;memset(pixels,0xff,W*H*2);
  switch(mode){case Game::Word:drawWords();break;case Game::Solitaire:drawSolitaire();break;case Game::Chess:drawChess();break;case Game::Naval:drawNaval();break;case Game::Mahjong:drawMahjong();break;case Game::Paddle:drawPaddle();break;case Game::Blocks:drawBlocks();break;case Game::Space:drawSpace();break;}
  lv_image_cache_drop(&desc);lv_obj_invalidate(canvas);
}
static void buttonName(unsigned i,const char*s){if(controls[i])networkLabel(lv_obj_get_child(controls[i],0),s);}
static void updateControls(){
  if(arcade()){buttonName(0,paused?"Start":"Pause");if(mode==Game::Space)buttonName(2,sp.autoFire?"Auto: On":"Auto: Off");}
  else if(mode==Game::Chess){buttonName(0,computer?"CPU: On":"CPU: Off");char b[20];snprintf(b,sizeof(b),"Promote: %c"," PNBRQK"[promotion]);buttonName(1,b);}
}
static void reset(){
  paused=true;chessSelected=-1;chessResult=0;promotion=chess::Queen;nextChess=millis();
  switch(mode){case Game::Word:ws.reset();break;case Game::Solitaire:sol.reset();break;case Game::Chess:ch.reset();break;case Game::Naval:nav.reset();break;case Game::Mahjong:mj.reset();break;case Game::Paddle:pt.reset();break;case Game::Blocks:bl.reset();break;case Game::Space:sp.reset();break;}
  updateControls();render();
}
static void restart(lv_event_t*){if(pixels)reset();}
static void chessMove(int a,int z,int promo){
  if(!ch.legal(a,z))return;ch.apply(a,z,promo);chessSelected=-1;chessResult=ch.result();nextChess=millis();
}
static void touchAt(int x,int y,bool press){
  if(!pixels||x<0||y<0||x>=W||y>=H)return;
  if(mode==Game::Paddle){pt.steer(y-PY);if(paused)render();return;}
  if(mode==Game::Space){sp.steer(x-SX);if(paused)render();return;}
  if(!press)return;
  switch(mode){
    case Game::Word:if(x>=20&&x<380&&y>=12&&y<372)ws.tap((y-12)/36*10+(x-20)/36);break;
    case Game::Solitaire:{
      if(y>=18&&y<18+CARD_H){
        if(x>=15&&x<15+CARD_W)sol.draw();
        else if(x>=119&&x<119+CARD_W){if(sol.source==7)sol.source=sol.at=-1;else sol.select(7);}
        else if(x>=327&&x<327+4*CPITCH){int s=(x-327)/CPITCH;if((x-327)%CPITCH<CARD_W&&!sol.toFoundation(s))sol.select(8+s);}
      }else if(y>=TY&&x>=TX&&x<TX+7*CPITCH&&(x-TX)%CPITCH<CARD_W){
        int i=(x-TX)/CPITCH;auto&p=sol.tableau[i];
        if(!sol.toTableau(i)){int index=p.n?bound((y-TY)/cardStep(p),0,p.n-1):0;
          if(y<TY+(p.n?p.n-1:0)*cardStep(p)+CARD_H)sol.select(i,index);}
      }break;
    }
    case Game::Chess:if(!chessResult&&(!computer||ch.turn>0)&&x>=CX&&x<CX+8*CS&&y>=CY&&y<CY+8*CS){int i=(y-CY)/CS*8+(x-CX)/CS;
      if(chessSelected>=0&&ch.legal(chessSelected,i))chessMove(chessSelected,i,promotion);
      else chessSelected=ch.b[i]*ch.turn>0&&chessSelected!=i?i:-1;}break;
    case Game::Naval:if(x>=NX1&&x<NX1+naval::N*NS&&y>=NY&&y<NY+naval::N*NS)nav.fire((y-NY)/NS*naval::N+(x-NX1)/NS);break;
    case Game::Mahjong:for(int i=mahjong::COUNT-1;i>=0;--i)if(mj.tiles[i].live){int xx,yy;mjPos(mj.tiles[i],xx,yy);if(x>=xx&&x<xx+MW-8&&y>=yy&&y<yy+MH-9){mj.tap(i);break;}}break;
    default:break;
  }
  render();
}
static void touched(lv_event_t*e){
  if(!canvas||!win)return;lv_indev_t*in=lv_event_get_indev(e);if(!in)return;
  if(g_active_window!=win)set_active(win);lv_point_t p;lv_indev_get_point(in,&p);lv_area_t a;lv_obj_get_coords(canvas,&a);
  touchAt(p.x-a.x1,p.y-a.y1,lv_event_get_code(e)==LV_EVENT_PRESSED);
}
static void action(lv_event_t*e){
  if(!win||!pixels)return;unsigned i=(uintptr_t)lv_event_get_user_data(e);if(i>=5)return;
  if(mode==Game::Chess){if(i==0){computer=!computer;reset();}else if(i==1){promotion=promotion==chess::Queen?chess::Rook:promotion==chess::Rook?chess::Bishop:promotion==chess::Bishop?chess::Knight:chess::Queen;}}
  if(arcade()&&i==0){if((mode==Game::Paddle&&pt.over)||(mode==Game::Blocks&&bl.over)||(mode==Game::Space&&sp.over))reset();paused=!paused;}
  if(!paused&&mode==Game::Blocks){if(i==1)bl.shift(-1);if(i==2)bl.shift(1);if(i==3)bl.rotate();if(i==4)bl.drop();}
  if(mode==Game::Space){if(i==1&&!paused)sp.fire();if(i==2)sp.autoFire=!sp.autoFire;}
  updateControls();render();
}
static void tick(lv_timer_t*){
  if(!win||!pixels||g_active_window!=win)return;
  if(mode==Game::Chess&&computer&&ch.turn<0&&!chessResult&&(uint32_t)(millis()-nextChess)>=250){int a,z;if(ch.computer(a,z))chessMove(a,z,chess::Queen);else chessResult=ch.result();render();}
  if(paused||!arcade())return;
  bool over=false,redraw=true;switch(mode){
    case Game::Paddle:pt.step();over=pt.over;break;case Game::Blocks:{int y=bl.y,rows=bl.rows;uint16_t p=bl.piece;bl.step();over=bl.over;redraw=over||y!=bl.y||p!=bl.piece||rows!=bl.rows;break;}case Game::Space:sp.step();over=sp.over;break;default:break;}
  if(over){paused=true;updateControls();}if(redraw)render();
}
static void canvasDeleted(lv_event_t*e){
  if(pixels){lv_image_cache_drop(&desc);heap_caps_free(pixels);pixels=nullptr;}
}
static void deleted(lv_event_t*e){
  if(lv_event_get_target(e)!=win)return;
  if(timer){lv_timer_delete(timer);timer=nullptr;}paused=true;
  if(g_active_window==win)g_active_window=nullptr;
  win=canvas=status=newBtn=nullptr;for(auto&p:controls)p=nullptr;
  // The canvas's own delete event releases pixels after it is no longer drawable.
}
static void shutdown(){if(win)lv_obj_del(win);}
static void open(Game requested){
  if(win&&mode==requested){set_active(win);return;}
  shutdown();mode=requested;displayedStatus[0]=0;
  win=make_window(names[(unsigned)mode],48,4,928,538);lv_obj_add_event_cb(win,deleted,LV_EVENT_DELETE,nullptr);
  newBtn=netButton(win,"New game",12,38,160,42,restart);
  const char*help="Touch or click to play";
  if(mode==Game::Solitaire)help="Alternate H/D with C/S. Tap cards, then their destination.";
  if(mode==Game::Mahjong)help="Match open identical tiles to clear the board.";
  if(mode==Game::Chess)help="Tap a piece, then a square. CPU: Off for local play.";
  auto *hint=crowApps::label(win,help,188,50,700,&lv_font_montserrat_16);(void)hint;
  status=crowApps::label(win,"",12,499,886);
  pixels=static_cast<uint16_t*>(heap_caps_malloc(W*H*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if(!pixels){networkLabel(status,"Not enough PSRAM. Close other apps, then reopen this game.");netDisable(newBtn,true);return;}
  crowApps::imageDesc(desc,pixels,W,H);
  canvas=retro::image(win,&desc);lv_obj_set_pos(canvas,12,88);lv_obj_add_flag(canvas,LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(canvas,touched,LV_EVENT_PRESSED,nullptr);
  if(mode==Game::Paddle||mode==Game::Space)lv_obj_add_event_cb(canvas,touched,LV_EVENT_PRESSING,nullptr);
  lv_obj_add_event_cb(canvas,canvasDeleted,LV_EVENT_DELETE,nullptr);
  const char *labels[5]{};
  switch(mode){
    case Game::Chess:labels[0]="CPU: On";labels[1]="Promote: Q";computer=true;break;
    case Game::Paddle:labels[0]="Start";break;
    case Game::Blocks:labels[0]="Start";labels[1]="Left";labels[2]="Right";labels[3]="Rotate";labels[4]="Drop";break;
    case Game::Space:labels[0]="Start";labels[1]="Fire";labels[2]="Auto: On";break;
    default:break;
  }
  for(unsigned i=0;i<5;++i)if(labels[i])controls[i]=netButton(win,labels[i],780,88+i*67,118,56,action,(void*)(uintptr_t)i);
  reset();
  if(arcade()||mode==Game::Chess){timer=lv_timer_create(tick,arcade()?40:150,nullptr);if(!timer){if(arcade())netDisable(controls[0],true);else{computer=false;updateControls();}putStatus("Timer unavailable. Reopen the game to retry.");}}
}
} // namespace crowGameCanvas
