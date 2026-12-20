#pragma once
namespace harmony {
// Keep attacks, not releases or pedal state. Treat a slightly rolled simultaneous
// chord as one group and never drop individual members to manufacture a match.
struct History {
 struct Attack {double time;Keys keys;};
 array<Attack,12> groups{};
 int count=0;
 static constexpr double gap=2.4,span=6.5;
 void add(double time,const Keys& keys){
  if(keys.none())return;
  if(count){
   double elapsed=time-groups[count-1].time;
   if(elapsed<0||elapsed>gap)count=0;
   else if(elapsed<.065){groups[count-1].keys|=keys;return;}
  }
  if(count==int(groups.size())){
   for(int i=1;i<count;i++)groups[i-1]=groups[i];
   --count;
  }
  groups[count++]={time,keys};
 }
};
inline History played;
}
