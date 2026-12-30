#pragma once
// Bounded spreadsheet evaluator. No scripting, network, or executable formulas.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
namespace crowFieldCalc {
static constexpr unsigned COLS=6,ROWS=12,CELL=48;
struct Sheet{char cells[ROWS][COLS][CELL];};
struct Eval {
  const Sheet &sheet;bool used[ROWS*COLS]{},ok=true;unsigned budget=512,depth=0;
  bool take(){if(!budget){ok=false;return false;}--budget;return true;}
  static void space(const char *&p){while(*p&&isspace((unsigned char)*p))++p;}
  bool reference(const char *&p,unsigned &r,unsigned &c){
    space(p);int l=toupper((unsigned char)*p);
    if(l<'A'||l>='A'+int(COLS))return false;
    ++p;if(!isdigit((unsigned char)*p))return false;
    unsigned n=0;while(isdigit((unsigned char)*p)){n=n*10+unsigned(*p++-'0');if(n>ROWS)return false;}
    if(!n)return false;r=n-1;c=l-'A';return true;
  }
  double cell(unsigned r,unsigned c){
    if(!take()||r>=ROWS||c>=COLS||depth>=12||used[r*COLS+c]){ok=false;return 0;}
    used[r*COLS+c]=true;++depth;
    const char*p=sheet.cells[r][c];space(p);double v=0;
    if(*p=='='){++p;v=expr(p);space(p);if(*p)ok=false;}
    else if(*p){char*end=nullptr;v=strtod(p,&end);if(end==p)ok=false;else{p=end;space(p);if(*p)ok=false;}}
    if(!isfinite(v))ok=false;
    --depth;used[r*COLS+c]=false;return v;
  }
  double factor(const char *&p){
    space(p);if(!take()||depth>=12){ok=false;return 0;}
    ++depth;double v=0;
    if(*p=='+'||*p=='-'){bool neg=*p++=='-';v=factor(p);if(neg)v=-v;}
    else if(*p=='('){++p;v=expr(p);space(p);if(*p!=')')ok=false;else ++p;}
    else{
      const char*start=p;char word[10]{};unsigned j=0;
      while(isalpha((unsigned char)*p)&&j<sizeof(word)-1)word[j++]=toupper((unsigned char)*p++);
      space(p);bool sum=!strcmp(word,"SUM"),avg=!strcmp(word,"AVG")||!strcmp(word,"AVERAGE");
      if((sum||avg)&&*p=='('){
        ++p;unsigned r0=0,c0=0,r1=0,c1=0;
        if(!reference(p,r0,c0)){ok=false;}
        else{space(p);r1=r0;c1=c0;if(*p==':'){++p;if(!reference(p,r1,c1))ok=false;}space(p);
          if(*p!=')')ok=false;else ++p;
          if(r1<r0){unsigned x=r0;r0=r1;r1=x;}if(c1<c0){unsigned x=c0;c0=c1;c1=x;}
          unsigned n=0;
          for(unsigned r=r0;ok&&r<=r1;++r)for(unsigned c=c0;ok&&c<=c1;++c){v+=cell(r,c);++n;}
          if(avg&&n)v/=n;
        }
      }else{
        p=start;unsigned r,c;
        if(reference(p,r,c))v=cell(r,c);
        else{p=start;char*end=nullptr;v=strtod(p,&end);if(end==p)ok=false;else p=end;}
      }
    }
    --depth;if(!isfinite(v))ok=false;return v;
  }
  double term(const char *&p){
    double v=factor(p);
    while(ok){space(p);char op=*p;if(op!='*'&&op!='/')break;++p;double b=factor(p);if(op=='/'&&b==0){ok=false;break;}v=op=='*'?v*b:v/b;if(!isfinite(v))ok=false;}
    return v;
  }
  double expr(const char *&p){
    double v=term(p);
    while(ok){space(p);char op=*p;if(op!='+'&&op!='-')break;++p;double b=term(p);v=op=='+'?v+b:v-b;if(!isfinite(v))ok=false;}
    return v;
  }
};
static bool calculate(const Sheet &s,unsigned r,unsigned c,double &v){Eval e{s};v=e.cell(r,c);return e.ok&&isfinite(v);}
} // namespace crowFieldCalc
