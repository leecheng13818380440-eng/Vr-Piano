#include "DeskKeys.h"
#include "DeskPlane.h"
#include <cassert>
#include <iostream>
using namespace desk;
int main(){
 Plane q;
 for(int round=0;round<3;round++){
  assert(q.valid());
  Plane::Projection pr(q);
  auto check=[&](double x,double y,int expected){
   auto z=pr.project(x,y),t=pr.inverse(z);
   assert(std::abs(t.x-x)<1e-7&&std::abs(t.y-y)<1e-7);
   assert(q.hit(z.x,z.y)==expected);
  };
  for(int i=0;i<14;i++){
   check(i+.5,.2,white[i]);check(i+.5,.95,white[i]);
   if(i){
    check(i+.01,.589,hasBlack(i)?white[i]-1:white[i]);
    check(i+.01,.591,white[i]);
    check(i-.331,.4,white[i-1]);
    check(i+.331,.4,white[i]);
   }
  }
  check(-.01,.2,-1);check(14.01,.8,-1);check(3,-.01,-1);check(7,1.01,-1);
  if(!round)q.p={{{.04,.39},{.7,.12},{.98,.88},{.22,.97}}};
  else q.p={{{0,0},{1,0},{1,1},{0,1}}};
 }
 std::swap(q.p[1],q.p[2]);assert(!q.valid());
 std::cout<<"PASS plane: 3 projections, all keys, boundaries, outside, folded corners\n";
}
