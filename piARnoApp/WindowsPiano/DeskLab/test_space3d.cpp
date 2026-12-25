#include "../DeskSpace.h"
#include "../DeskShadow.h"
#include <cassert>
#include <iostream>
using namespace desktop3d;
// Independent target, test signed coordinates for both forward and steep cameras.
UV project(XYZ p,double eye,double h){
 double depth=400*400+h*h+400*p.z-h*p.y;
 return {640+500*(p.x-eye)*std::hypot(400.,h)/depth,360-500*(400*p.y+h*p.z)/depth};
}
int main(int argc,char** argv){
 assert(argc==2);
 tapmodel::Shadow v2;
 assert(v2.load(argv[1])&&v2.tag=="multiview-v2-001");
 int points=0;
 for(double h:{85.,160.,400.,1200.}){
  Stereo s;
  for(int c:{0,1}){
   Anchor target[12];int n=0;
   for(double y:{0.,50.})for(double x:{-140.,0.,140.})for(double z:{-65.,65.}){
    XYZ p{x,y,z};target[n++]={p,project(p,c?60:-60,h)};
   }
   assert(!s.cam[c].fit(target,6));
   assert(s.cam[c].fit(target,n));
  }
  for(double x:{-110.,20.,120.})for(double y:{0.,15.,46.})for(double z:{-44.,51.}){
   XYZ p{x,y,z},q;
   assert(s.locate(project(p,-60,h),project(p,60,h),q));
   assert(std::abs(x-q.x)+std::abs(y-q.y)+std::abs(z-q.z)<.001);
   points++;
  }
  XYZ q;assert(!s.locate({310,100},{400,320},q));
 }
 ImpactGate gate;
 assert(!gate.accept(10,true,true));
 gate.push(60);
 assert(!gate.accept(55,true,true)&&!gate.accept(61,false,true));
 assert(gate.accept(90,true,true)&&!gate.accept(91,true,true));
 gate.push(50);assert(!gate.accept(92,true,true));
 gate.push(120);assert(!gate.accept(220,true,true));
 assert(gate.accept(230,true,false));
 std::cout<<"PASS "<<points<<" XYZ, planar rejection, mismatched rays, impact gate\n";
}
