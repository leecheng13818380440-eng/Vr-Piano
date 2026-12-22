#include "DeskKeys.h"
#include "DeskPlane.h"
#include <cassert>
#include <iostream>
using namespace desk;
int main(int argc,char** argv){
 Plane plane;
 IndexSelection sel;
 auto move=[&](int t,double x,double y,int held=-1){
  auto pt=plane.keyPoint(Plane::Projection(plane),x,y);
  sel.update(plane,t,pt.x,pt.y,held);
  return sel.stable;
 };
 assert(move(0,1.1,.75)==2);
 for(int i=1;i<=10;i++)assert(move(i*40,1.1,.585)==2);
 assert(move(450,1.1,.2)==2&&move(450,1.1,.2)==2);
 assert(move(500,1.1,.2)==1);
 assert(move(550,6.5,.8,1)==1&&move(600,6.5,.8,1)==1);
 assert(move(650,6.5,.8)==1&&move(700,6.5,.8)==white[6]);
 assert(move(750,-1,.4)==-1);
 assert(move(800,.5,.8)==0&&move(1050,1.1,.2)==1);
 if(argc>1){
  sel.reset();
  int64_t t;double x,y;
  while(std::cin>>t>>x>>y){
   sel.update(plane,t,x,y,-1);
   std::cout<<t<<" "<<plane.hit(x,y)<<" "<<sel.stable<<"\n";
  }
  return 0;
 }
 Plane q;
 for(int round=0;round<3;round++){
  assert(q.valid());
  Plane::Projection pr(q);
  for(bool flip:{false,true}){
  q.playerAbove=flip;
  auto check=[&](double x,double y,int expected){
   auto z=q.keyPoint(pr,x,y),t=pr.inverse(z);
   assert(std::abs(t.x-x)<1e-7&&std::abs(t.y-(flip?1-y:y))<1e-7);
   assert(q.hit(z.x,z.y)==expected);
   for(bool player:{true,false}){
    double sy=viewY(z.y,player);
    assert(q.hit(z.x,viewY(sy,player))==expected);
   }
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
  auto top=pr.project(1.05,.12),bottom=pr.project(1.05,.88);
  assert(q.hit(top.x,top.y)==(flip?2:1));
  assert(q.hit(bottom.x,bottom.y)==(flip?1:2));
  }
  if(!round)q.p={{{.04,.39},{.7,.12},{.98,.88},{.22,.97}}};
  else q.p={{{0,0},{1,0},{1,1},{0,1}}};
 }
 std::swap(q.p[1],q.p[2]);assert(!q.valid());
 std::cout<<"PASS plane: both directions, 3 projections, all keys, boundaries, outside, folded corners\n";
}
