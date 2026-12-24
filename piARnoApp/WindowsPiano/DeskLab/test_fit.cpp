#include "../DeskKeys.h"
#include "../DeskPlane.h"
#include <cassert>
#include <cstdio>
using namespace desk;
int main(){
 for(bool fx:{true,false})for(bool fy:{true,false})for(bool top:{true,false}){
  int w=640,h=480;
  Plane q;q.playerAbove=top;
  q.p={{{.14,.50},{.81,.45},{.81,.80},{.14,.85}}};
  std::vector<unsigned char> frame(w*h*4,40);
  assert(!fitDesk(q,frame,w,h,fx,fy)&&q.p[0].x==.14);
  double c=top?.47:.72;
  for(int y=0;y<h;y++)for(int x=0;x<w;x++){
   if(((y/double(h)>c-.16*(x/double(w)-.5))==top)&&!(x>120&&x<184)){
    int i=((fy?h-y-1:y)*w+(fx?w-x-1:x))*4;
    frame[i]=frame[i+1]=frame[i+2]=170;
   }
  }
  assert(fitDesk(q,frame,w,h,fx,fy));
  for(int i:{0,1}){
   auto p=q.p[top?i:3-i];
   assert(std::abs(p.y-(c-.16*(p.x-.5)+(top?.025:-.025)))<.025);
  }
  Plane::Projection pr(q);
  for(int i=0;i<14;i++){
   auto a=q.keyPoint(pr,i+.5,.8);
   assert(q.hit(a.x,a.y)==white[i]);
   if(hasBlack(i)){
    auto b=q.keyPoint(pr,i,.3);
    assert(q.hit(b.x,b.y)==white[i]-1);
   }
  }
 }
 puts("PASS desk edge, partial obstruction, blank frame, flips, 24 keys");
}
