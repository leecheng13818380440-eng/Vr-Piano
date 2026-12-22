// Smoke test the actual capture state machine without reserving any camera.
#include "../DeskTracker.h"
#include <chrono>
#include <cassert>
using namespace std;
namespace fs=std::filesystem;
fs::path root;
namespace studio {
int green,white,muted;
template<class... T> void text(T...){}
template<class... T> void box(T...){}
template<class... T> void button(T...){}
}
namespace desk {
enum {PrevTask,NextTask,ArmTake,SaveTake,DiscardTake};
int64_t clockMs(){return 0;}
#include "DesktopTake.h"
}
int main(int argc,char** argv){
 assert(argc==2);root=argv[1];
 desk::DesktopTake take;
 desk::Observation obs;obs.count=2;
 for(int pass=0;pass<2;pass++){
  take.arm(true,0,1,true,false,false);
  for(int t=100;t<=16000;t+=50){
   obs.ms=t;
   take.observe(0,obs);
   if(!pass||t<2100)take.observe(1,obs);
   take.tick(t);
  }
  if(pass){assert(take.state==take.Idle&&take.rows.empty());continue;}
  assert(take.state==take.Review&&take.ncue==10&&take.good[1]>260);
  take.save();
  assert(take.state==take.Idle);
 }
}
