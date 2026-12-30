#pragma once
// Original, offline game rules. Small fixed arrays; no LVGL, file access or dynamic allocation.
namespace crowGameRules {
static unsigned rnd(unsigned n){return n?esp_random()%n:0;}
template<typename T> static void shuffle(T*a,int n){for(int i=n-1;i>0;--i){int j=rnd(i+1);T t=a[i];a[i]=a[j];a[j]=t;}}
static int bound(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}

namespace words {
static constexpr int N=10,COUNT=8;
static const char*const pool[][COUNT]={
  {"CLOUD","RAIN","STORM","FROST","WIND","SUN","SNOW","MIST"},
  {"CROW","RAVEN","ROBIN","EAGLE","SWIFT","FINCH","OWL","HERON"},
  {"DISK","BYTE","PIXEL","FLASH","RADIO","MOUSE","SCREEN","CACHE"},
  {"RIVER","HILL","WOOD","FIELD","LAKE","VALLEY","STONE","TRAIL"},
  {"APPLE","PEAR","PLUM","GRAPE","PEACH","MELON","LEMON","BERRY"}
};
struct Game{
  char grid[N*N]{};bool lit[N*N]{},found[COUNT]{};
  int start[COUNT]{},finish[COUNT]{},theme=0,selected=-1,done=0;
  const char* targetWord(int i)const{return pool[theme][i];}
  bool place(int w,int x,int y,int dx,int dy){
    int len=strlen(targetWord(w)),ex=x+dx*(len-1),ey=y+dy*(len-1);
    if(ex<0||ex>=N||ey<0||ey>=N)return false;
    for(int i=0;i<len;++i){int at=(y+i*dy)*N+x+i*dx;if(grid[at]&&grid[at]!=targetWord(w)[i])return false;}
    for(int i=0;i<len;++i)grid[(y+i*dy)*N+x+i*dx]=targetWord(w)[i];
    start[w]=y*N+x;finish[w]=ey*N+ex;return true;
  }
  void reset(){
    *this=Game{};theme=rnd(sizeof(pool)/sizeof(pool[0]));
    static const int dx[]={1,-1,0,0,1,1,-1,-1},dy[]={0,0,1,-1,1,-1,1,-1};
    bool ok=true;
    for(int i=0;i<COUNT;++i){bool placed=false;for(int tries=0;tries<160&&!placed;++tries){int d=rnd(8);placed=place(i,rnd(N),rnd(N),dx[d],dy[d]);}if(!placed){ok=false;break;}}
    if(!ok){memset(grid,0,sizeof(grid));for(int i=0;i<COUNT;++i)place(i,rnd(N-strlen(targetWord(i))+1),i,1,0);}
    for(auto &c:grid)if(!c)c='A'+rnd(26);
  }
  bool tap(int at){
    if(at<0||at>=N*N||done==COUNT)return false;
    if(selected<0){selected=at;return true;}
    int first=selected;selected=-1;
    for(int i=0;i<COUNT;++i){
      if(found[i])continue;
      int len=strlen(targetWord(i)),x=first%N,y=first/N,ex=at%N,ey=at/N,dx=ex-x,dy=ey-y;
      if((dx&&dy&&abs(dx)!=abs(dy))||(abs(dx)>abs(dy)?abs(dx):abs(dy))!=len-1)continue;
      dx=(dx>0)-(dx<0);dy=(dy>0)-(dy<0);
      bool a=true,b=true;for(int k=0;k<len;++k){char c=grid[(y+k*dy)*N+x+k*dx];a&=c==targetWord(i)[k];b&=c==targetWord(i)[len-1-k];}
      if(a||b){for(int k=0;k<len;++k)lit[(y+k*dy)*N+x+k*dx]=true;found[i]=true;++done;return true;}
    }
    if(at!=first)selected=at;return true;
  }
};
}

namespace solitaire {
static int rank(int c){return c%13+1;}static int suit(int c){return c/13;}
static bool red(int c){return suit(c)<2;}
struct Pile{uint8_t card[52]{},n=0,hidden=0;};
struct Game{
  Pile tableau[7]{},stock{},waste{};uint8_t foundation[4]{};
  // source: 0..6 tableau, 7 waste, 8..11 foundation; -1 no selection
  int source=-1,at=-1,moves=0;
  void reset(){
    *this=Game{};uint8_t pack[52];for(int i=0;i<52;++i)pack[i]=i;shuffle(pack,52);
    int p=0;for(int i=0;i<7;++i){tableau[i].n=i+1;tableau[i].hidden=i;for(int j=0;j<=i;++j)tableau[i].card[j]=pack[p++];}while(p<52)stock.card[stock.n++]=pack[p++];
  }
  int done()const{return foundation[0]+foundation[1]+foundation[2]+foundation[3];}
  void draw(){source=at=-1;if(stock.n)waste.card[waste.n++]=stock.card[--stock.n];else while(waste.n)stock.card[stock.n++]=waste.card[--waste.n];++moves;}
  int selectedCard()const{
    if(source>=0&&source<7&&at>=tableau[source].hidden&&at<tableau[source].n)return tableau[source].card[at];
    if(source==7&&waste.n)return waste.card[waste.n-1];
    if(source>=8&&source<12&&foundation[source-8])return (source-8)*13+foundation[source-8]-1;
    return -1;
  }
  int selectedCount()const{return selectedCard()<0?0:source<7?tableau[source].n-at:1;}
  bool select(int src,int index=0){
    source=src;at=index;
    if(selectedCard()<0){source=at=-1;return false;}return true;
  }
  void removeSource(){
    if(source<7){auto&p=tableau[source];p.n=at;if(p.n&&p.hidden==p.n)--p.hidden;}
    else if(source==7)--waste.n;
    else --foundation[source-8];
    source=at=-1;++moves;
  }
  bool toFoundation(int s){
    int c=selectedCard();if(s<0||s>=4||source>=8||c<0||selectedCount()!=1||suit(c)!=s||rank(c)!=foundation[s]+1)return false;
    ++foundation[s];removeSource();return true;
  }
  bool toTableau(int dst){
    int c=selectedCard(),n=selectedCount();if(dst<0||dst>=7||dst==source||c<0||!n)return false;
    auto&p=tableau[dst];if(p.n+ n>52||(!p.n?rank(c)!=13:(rank(p.card[p.n-1])!=rank(c)+1||red(c)==red(p.card[p.n-1]))))return false;
    if(source<7){const auto&s=tableau[source];for(int i=at+1;i<s.n;++i)if(rank(s.card[i-1])!=rank(s.card[i])+1||red(s.card[i-1])==red(s.card[i]))return false;
      for(int i=at;i<s.n;++i)p.card[p.n++]=s.card[i];
    }else p.card[p.n++]=c;
    removeSource();return true;
  }
};
}

namespace chess {
// Signed piece codes: white positive, black negative. A8=0, H1=63.
enum Piece:int8_t{Empty,Pawn,Knight,Bishop,Rook,Queen,King};
struct State{
  int8_t b[64]{};int8_t turn=1,enPassant=-1;uint8_t rights=15;uint16_t halfmoves=0;
  void reset(){
    *this=State{};static const int8_t back[]={Rook,Knight,Bishop,Queen,King,Bishop,Knight,Rook};
    for(int i=0;i<8;++i){b[i]=-back[i];b[i+8]=-Pawn;b[48+i]=Pawn;b[56+i]=back[i];}
  }
  bool clearPath(int a,int z)const{
    int x=a%8,y=a/8,xx=z%8,yy=z/8,dx=(xx>x)-(xx<x),dy=(yy>y)-(yy<y);
    for(x+=dx,y+=dy;x!=xx||y!=yy;x+=dx,y+=dy)if(b[y*8+x])return false;
    return true;
  }
  bool attacks(int a,int z)const{
    if(a==z||!b[a])return false;int p=abs(b[a]),dx=z%8-a%8,dy=z/8-a/8,side=b[a]>0?1:-1;
    switch(p){case Pawn:return abs(dx)==1&&dy==-side;case Knight:return abs(dx)*abs(dy)==2;
      case King:return abs(dx)<=1&&abs(dy)<=1;case Bishop:return abs(dx)==abs(dy)&&clearPath(a,z);
      case Rook:return (!dx||!dy)&&clearPath(a,z);case Queen:return (!dx||!dy||abs(dx)==abs(dy))&&clearPath(a,z);default:return false;}
  }
  bool attacked(int z,int by)const{for(int i=0;i<64;++i)if(b[i]*by>0&&attacks(i,z))return true;return false;}
  bool check(int side)const{for(int i=0;i<64;++i)if(b[i]==side*King)return attacked(i,-side);return true;}
  bool pseudo(int a,int z)const{
    if(a<0||a>=64||z<0||z>=64||a==z||b[a]*turn<=0||b[z]*turn>0||abs(b[z])==King)return false;
    int p=abs(b[a]),dx=z%8-a%8,dy=z/8-a/8;
    if(p==Pawn){
      if(abs(dx)==1&&dy==-turn)return b[z]*turn<0||(z==enPassant&&!b[z]&&b[z+8*turn]==-turn*Pawn);
      if(dx||b[z])return false;
      return dy==-turn||(dy==-2*turn&&a/8==(turn>0?6:1)&&!b[a-8*turn]);
    }
    if(p==King&&dy==0&&abs(dx)==2){
      int home=turn>0?60:4,shift=turn>0?0:2;bool right=dx>0;
      if(a!=home||!(rights&(1<<(shift+(right?0:1))))||b[home+(right?3:-4)]!=turn*Rook||check(turn))return false;
      if(right?(b[home+1]||b[home+2]):(b[home-1]||b[home-2]||b[home-3]))return false;
      // Test intermediate square after vacating the king's origin.
      State mid=*this;mid.b[home]=0;mid.b[home+(right?1:-1)]=turn*King;
      return !mid.check(turn);
    }
    return attacks(a,z);
  }
  void apply(int a,int z,int promo=Queen){
    int piece=b[a],p=abs(piece),victim=b[z],side=turn,oldEp=enPassant;
    auto clearRook=[&](int i){if(i==63)rights&=~1;if(i==56)rights&=~2;if(i==7)rights&=~4;if(i==0)rights&=~8;};
    if(p==King){rights&=side>0?~3:~12;if(abs(z-a)==2){int r=z>a?a+3:a-4,d=z>a?a+1:a-1;b[d]=b[r];b[r]=0;}}
    if(p==Rook)clearRook(a);if(abs(victim)==Rook)clearRook(z);
    b[a]=0;b[z]=piece;enPassant=-1;
    if(p==Pawn){
      if(z==oldEp&&!victim&&a%8!=z%8)b[z+8*side]=0;
      if(abs(z-a)==16)enPassant=(a+z)/2;
      if(z/8==(side>0?0:7))b[z]=side*(promo>=Knight&&promo<=Queen?promo:Queen);
    }
    halfmoves=(p==Pawn||victim)?0:halfmoves+1;turn=-side;
  }
  bool legal(int a,int z)const{if(!pseudo(a,z))return false;State next=*this;next.apply(a,z);return !next.check(turn);}
  bool any()const{for(int a=0;a<64;++a)if(b[a]*turn>0)for(int z=0;z<64;++z)if(legal(a,z))return true;return false;}
  bool insufficient()const{
    int minors=0,bishopColor=-1;bool knights=false;
    for(int i=0;i<64;++i){int p=abs(b[i]);if(!p||p==King)continue;if(p!=Bishop&&p!=Knight)return false;
      ++minors;if(p==Knight)knights=true;else{int c=(i/8+i%8)%2;if(bishopColor>=0&&bishopColor!=c)return false;bishopColor=c;}}
    return minors<=1||(!knights&&bishopColor>=0);
  }
  // 0 ongoing, 1 white wins, -1 black wins, 2 draw.
  int result()const{if(!any())return check(turn)?-turn:2;if(halfmoves>=100||insufficient())return 2;return 0;}
  bool computer(int &from,int &to)const{
    static const int value[]={0,100,320,330,500,900,20000};
    int best=-1000000,ties=0;from=to=-1;
    for(int a=0;a<64;++a)if(b[a]*turn>0)for(int z=0;z<64;++z)if(legal(a,z)){
      State s=*this;s.apply(a,z);int p=abs(b[a]),score=value[abs(b[z])]*10;
      if(p==Pawn&&z==enPassant&&!b[z])score+=1000;
      if(p==Pawn&&(z/8==0||z/8==7))score+=8000;
      if(s.attacked(z,s.turn))score-=value[abs(s.b[z])]*5;
      if(s.check(s.turn))score+=35;
      score+=14-abs(z%8*2-7)-abs(z/8*2-7);
      if(score>best){best=score;from=a;to=z;ties=1;}else if(score==best&&rnd(++ties)==0){from=a;to=z;}
    }
    return from>=0;
  }
};
}

namespace naval {
static constexpr int N=7,SHIPS=4;
static constexpr int lengths[]={4,3,2,2};
struct Fleet{
  uint8_t ship[N*N]{},shot[N*N]{};
  int remaining()const{int n=0;for(int i=0;i<N*N;++i)n+=ship[i]&&!shot[i];return n;}
  bool sunk(int k)const{for(int i=0;i<N*N;++i)if(ship[i]==k&&!shot[i])return false;return true;}
  bool place(int k,int x,int y,bool vertical){
    int n=lengths[k-1];if(x<0||y<0||x+(vertical?0:n-1)>=N||y+(vertical?n-1:0)>=N)return false;
    for(int j=0;j<n;++j)if(ship[(y+(vertical?j:0))*N+x+(vertical?0:j)])return false;
    for(int j=0;j<n;++j)ship[(y+(vertical?j:0))*N+x+(vertical?0:j)]=k;
    return true;
  }
  void reset(){
    *this=Fleet{};
    for(int k=1;k<=SHIPS;++k){bool ok=false;for(int trial=0;trial<150&&!ok;++trial)ok=place(k,rnd(N),rnd(N),rnd(2));
      if(!ok){*this=Fleet{};for(int s=1;s<=SHIPS;++s)place(s,0,s-1,false);return;}}
  }
};
struct Game{
  Fleet player{},enemy{};int turns=0,outcome=0,lastEnemy=-1,lastPlayer=-1;
  void reset(){*this=Game{};player.reset();enemy.reset();}
  bool fire(int at){
    if(outcome||at<0||at>=N*N||enemy.shot[at])return false;
    ++turns;lastPlayer=at;enemy.shot[at]=1;
    if(!enemy.remaining()){outcome=1;return true;}
    int choices[N*N],n=0;
    // Hunt beside an unsunk hit when possible, otherwise choose an untried square.
    for(int i=0;i<N*N;++i)if(!player.shot[i]){
      bool near=false;for(int j=0;j<N*N;++j)if(player.shot[j]&&player.ship[j]&&!player.sunk(player.ship[j])&&abs(i%N-j%N)+abs(i/N-j/N)==1){near=true;break;}
      if(near)choices[n++]=i;
    }
    if(!n)for(int i=0;i<N*N;++i)if(!player.shot[i])choices[n++]=i;
    if(n){lastEnemy=choices[rnd(n)];player.shot[lastEnemy]=1;}
    if(!player.remaining())outcome=-1;return true;
  }
};
}

namespace mahjong {
static constexpr int COUNT=40;
struct Tile{uint8_t x,y,z,symbol;bool live;};
struct Game{
  Tile tiles[COUNT]{};int selected=-1,left=COUNT;
  bool free(int i)const{
    if(i<0||i>=COUNT||!tiles[i].live)return false;const auto&t=tiles[i];bool l=false,r=false;
    for(int j=0;j<COUNT;++j)if(i!=j&&tiles[j].live){
      const auto&u=tiles[j];if(u.x==t.x&&u.y==t.y&&u.z>t.z)return false;
      if(u.y==t.y&&u.z==t.z){l|=(u.x+1==t.x);r|=(u.x==t.x+1);}
    }
    return !l||!r;
  }
  void reset(){
    *this=Game{};int n=0;
    for(int y=0;y<4;++y)for(int x=0;x<8;++x)tiles[n++]={(uint8_t)x,(uint8_t)y,0,0,true};
    for(int y=1;y<3;++y)for(int x=2;x<6;++x)tiles[n++]={(uint8_t)x,(uint8_t)y,1,0,true};
    // Assign matching pairs in a valid removal sequence, top layer first.
    // Each pair is unique, so no randomly generated dead deal.
    uint8_t symbols[COUNT/2];for(int i=0;i<COUNT/2;++i)symbols[i]=i;shuffle(symbols,COUNT/2);
    for(int p=0;p<COUNT/2;++p){
      int z=0;for(const auto&t:tiles)if(t.live&&t.z)z=1;
      int available[COUNT],a=0;for(int i=0;i<COUNT;++i)if(tiles[i].z==z&&free(i))available[a++]=i;
      if(a<2){ // even top-layer count and row endpoints guarantee at least two
        for(auto&t:tiles)t.live=true;return;
      }
      int k=rnd(a),first=available[k];available[k]=available[--a];int second=available[rnd(a)];
      tiles[first].symbol=tiles[second].symbol=symbols[p];tiles[first].live=tiles[second].live=false;
    }
    for(auto&t:tiles)t.live=true;
  }
  bool tap(int i){
    if(!free(i))return false;if(selected==i){selected=-1;return true;}
    if(selected>=0&&free(selected)&&tiles[selected].symbol==tiles[i].symbol){tiles[selected].live=tiles[i].live=false;selected=-1;left-=2;return true;}
    selected=i;return true;
  }
  int availablePairs()const{int n=0;for(int i=0;i<COUNT;++i)if(free(i))for(int j=i+1;j<COUNT;++j)if(free(j)&&tiles[i].symbol==tiles[j].symbol)++n;return n;}
};
}

namespace paddle {
static constexpr int W=700,H=330,PH=74;
struct Game{
  float ballX=350,ballY=165,vx=5.3f,vy=2.5f,player=165,opponent=165;int human=0,cpu=0;bool over=false;
  void serve(int dir){ballX=W/2;ballY=H/2;vx=dir*5.3f;vy=(rnd(2)?1:-1)*(1.8f+rnd(4)*.55f);}
  void reset(){*this=Game{};serve(1);}
  void steer(int y){player=bound(y,PH/2,H-PH/2);}
  void step(){
    if(over)return;
    float delta=ballY-opponent;opponent+=delta>3.8f?3.8f:delta<-3.8f?-3.8f:delta;
    if(opponent<PH/2)opponent=PH/2;if(opponent>H-PH/2)opponent=H-PH/2;
    ballX+=vx;ballY+=vy;
    if(ballY<6){ballY=6;vy=fabsf(vy);}if(ballY>H-6){ballY=H-6;vy=-fabsf(vy);}
    if(vx<0&&ballX<=27&&ballX>=10&&fabsf(ballY-player)<=PH/2+6){ballX=27;vx=fminf(10.5f,-vx+.3f);vy=(ballY-player)*.14f;}
    if(vx>0&&ballX>=W-27&&ballX<=W-10&&fabsf(ballY-opponent)<=PH/2+6){ballX=W-27;vx=-fminf(10.5f,vx+.3f);vy=(ballY-opponent)*.14f;}
    if(ballX<0){++cpu;serve(1);}else if(ballX>W){++human;serve(-1);}
    over=human>=7||cpu>=7;
  }
};
}

namespace blocks {
// Original 8x14 well with mixed two-, three-, four- and five-cell pieces.
static constexpr int W=8,H=14;
static constexpr uint16_t shapes[]={0x0003,0x0007,0x0013,0x0272,0x0720,0x0113,0x0037};
static constexpr int COUNT=sizeof(shapes)/sizeof(shapes[0]);
struct Game{
  uint8_t grid[H][W]{};uint16_t piece=0;int x=2,y=0,score=0,rows=0,next=0,ticks=0;bool over=false;
  static uint16_t rotateMask(uint16_t p){uint16_t q=0;for(int r=0;r<4;++r)for(int c=0;c<4;++c)if(p&(1u<<(r*4+c)))q|=1u<<(c*4+3-r);return q;}
  bool fits(uint16_t p,int px,int py)const{
    for(int r=0;r<4;++r)for(int c=0;c<4;++c)if(p&(1u<<(r*4+c))){int xx=px+c,yy=py+r;if(xx<0||xx>=W||yy>=H||(yy>=0&&grid[yy][xx]))return false;}
    return true;
  }
  void spawn(){piece=shapes[next];next=rnd(COUNT);x=2;y=0;ticks=0;if(!fits(piece,x,y))over=true;}
  void reset(){*this=Game{};next=rnd(COUNT);spawn();}
  int clearRows(){
    int total=0;for(int r=H-1;r>=0;){bool full=true;for(int c=0;c<W;++c)full&=grid[r][c]!=0;
      if(full){++total;for(int q=r;q>0;--q)memcpy(grid[q],grid[q-1],W);memset(grid[0],0,W);}else --r;}
    rows+=total;score+=total*total*75;return total;
  }
  void lock(){
    for(int r=0;r<4;++r)for(int c=0;c<4;++c)if(piece&(1u<<(r*4+c))){if(y+r<0){over=true;return;}grid[y+r][x+c]=1;}
    clearRows();spawn();
  }
  void down(){if(over)return;if(fits(piece,x,y+1))++y;else lock();}
  void shift(int d){if(!over&&fits(piece,x+d,y))x+=d;}
  void rotate(){if(over)return;uint16_t q=rotateMask(piece);static const int kicks[]={0,-1,1,-2,2};for(int d:kicks)if(fits(q,x+d,y)){piece=q;x+=d;return;}}
  void drop(){if(over)return;while(fits(piece,x,y+1)){++y;++score;}lock();}
  int ghost()const{int yy=y;while(fits(piece,x,yy+1))++yy;return yy;}
  void step(){if(over)return;int delay=bound(16-rows/3,4,16);if(++ticks>=delay){ticks=0;down();}}
};
}

namespace space {
static constexpr int W=690,H=338;
struct Shot{int x=0,y=0;bool live=false;};
struct Drone{int x=0,y=0,dx=0;bool live=false;};
struct Game{
  Drone drones[8]{};Shot bolts[12]{},hazards[8]{};int x=W/2,hull=3,score=0,wave=0,ticks=0;bool over=false,autoFire=true;
  void nextWave(){++wave;for(int i=0;i<8;++i)drones[i]={35+(i%4)*165,26+(i/4)*48,(i%2?1:-1)*(1+(wave<5?wave/2:2)),true};for(auto &b:bolts)b.live=false;for(auto&b:hazards)b.live=false;}
  void reset(){*this=Game{};nextWave();}
  void steer(int px){x=bound(px,22,W-22);}
  void fire(){if(over)return;for(auto&b:bolts)if(!b.live){b={x,H-34,true};break;}}
  void damage(){if(hull>0)--hull;if(!hull)over=true;}
  void step(){
    if(over)return;++ticks;
    if(autoFire&&ticks%8==0)fire();
    for(auto&d:drones)if(d.live){d.x+=d.dx;if(d.x<18||d.x>W-18){d.dx=-d.dx;d.x=bound(d.x,18,W-18);}
      if(ticks%bound(13-wave,4,13)==0)d.y+=4;
      if(d.y>=H-34){d.live=false;damage();}}
    for(auto&b:bolts)if(b.live){b.y-=9;if(b.y<0)b.live=false;else for(auto&d:drones)if(d.live&&abs(b.x-d.x)<19&&abs(b.y-d.y)<12){b.live=d.live=false;score+=10;break;}}
    if(ticks%bound(38-wave*2,14,38)==0){int live[8],n=0;for(int i=0;i<8;++i)if(drones[i].live)live[n++]=i;if(n)for(auto&b:hazards)if(!b.live){const auto&d=drones[live[rnd(n)]];b={d.x,d.y+10,true};break;}}
    for(auto&b:hazards)if(b.live){b.y+=5;if(b.y>H)b.live=false;else if(b.y>=H-34&&abs(x-b.x)<21){b.live=false;damage();}}
    bool live=false;for(auto&d:drones)live|=d.live;if(!over&&!live){score+=wave*20;nextWave();}
  }
};
}
} // namespace crowGameRules
