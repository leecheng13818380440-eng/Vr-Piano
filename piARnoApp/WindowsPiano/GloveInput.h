#pragma once
#include <charconv>
#include <string>
#include <cstdint>
#include <algorithm>
#include <cmath>
namespace glove {
struct Frame {uint32_t seq,ms,raw,valid;};
inline bool decode(std::string line,Frame& out){
 if(!line.empty()&&line.back()=='\r')line.pop_back();
 if(line.compare(0,3,"R2,")!=0)return false;
 const char *p=line.data()+3,*end=line.data()+line.size();
 for(auto field:{&out.seq,&out.ms,&out.raw,&out.valid}){
  auto r=std::from_chars(p,end,*field);
  if(r.ec!=std::errc{})return false;
  p=r.ptr;
  if(field!=&out.valid&&(p==end||*p++!=','))return false;
 }
 return p==end&&out.raw<16384&&out.valid<=1;
}
struct Gate {
 static int delta(int a,int b){return ((a-b+24576)%16384)-8192;}
 int up=-1,touch=-1,level=0,down=-1,threshold=80,streak=0;
 int calibration=0,first=0,sum=0,n=0,spread=0;
 int64_t deadline=0,received=-1;
 unsigned hits=0,errors=0;
 bool armed=false,valid=false,sequence=false;
 Frame prev{};
 std::wstring message;
 bool ready()const{return up>=0&&touch>=0&&std::abs(delta(touch,up))>=64;}
 void silence(){down=-1;armed=false;streak=0;}
 void reset(){silence();calibration=0;sequence=false;valid=false;received=-1;}
 void mark(int id,int64_t t){
  silence();calibration=id;deadline=t+2400;n=sum=spread=0;message.clear();
  if(id==1)up=-1;
  touch=-1;
 }
 void check(int64_t t,int key){
  if(key<0)silence();
  if(received<0||t-received>150){valid=false;sequence=false;silence();}
  if(calibration&&t>deadline+150){calibration=0;message=L"无有效读数，请重试";}
 }
 void bad(){errors++;valid=false;silence();if(calibration){calibration=0;message=L"数据异常，重新标定";}}
 void input(Frame f,int64_t t,int key){
  check(t,key);
  if(sequence){
   uint32_t d=f.seq-prev.seq,dt=f.ms-prev.ms;
   if(!d||!dt||d>15||dt>150){bad();sequence=false;return;}
  }
  sequence=true;received=t;prev=f;
  if(!f.valid){bad();return;}
  valid=true;
  if(calibration){
   if(t<deadline-400)return;
   if(!n)first=f.raw;
   int offset=delta(f.raw,first);
   spread=(std::max)(spread,std::abs(offset));sum+=offset;n++;
   if(t<deadline)return;
   int mode=calibration;calibration=0;
   if(n<10||spread>48){message=L"未放稳或帧数不足，请重试";return;}
   int value=(first+sum/n+16384)%16384;
   if(mode==1){up=value;message=L"已记抬起，再标定触桌";}
   else{touch=value;message=ready()?L"已标定，先抬指再敲":L"行程太小，请重新标定";}
   return;
  }
  if(!ready())return;
  int range=delta(touch,up);
  int pct=int(std::round(100.*delta(f.raw,up)/range));
  if(pct < -80||pct>180){bad();return;}
  level=std::clamp(pct,0,100);
  if(key<0)return;
  if(level<=threshold-20){down=-1;streak=0;armed=true;}
  else if(armed&&level>=threshold){
   if(++streak>=2){down=key;hits++;armed=false;streak=0;}
  }else streak=0;
 }
};
struct Stream {
 std::string line;
 bool overflow=false;
 template<class Fn>void feed(const char* p,size_t len,Fn fn){
  for(size_t i=0;i<len;i++){
   if(p[i]=='\n'){
    Frame f{};
    bool ok=!overflow&&decode(line,f);fn(ok,f);
    line.clear();overflow=false;
   }else if(line.size()<64)line+=p[i];else overflow=true;
  }
 }
};
}
