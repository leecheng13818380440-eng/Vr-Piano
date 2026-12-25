#pragma once
// Included in namespace desk. Targets are instructions only. They never enter
// the camera classifier, pitch selection, or synthesis path.
struct DeskGuide {
 enum Stage {Idle,Seek,Sweep,Repeat,Alternate,Slide,Result};
 Stage stage=Idle;
 bool running()const{return stage>=Seek&&stage<=Slide;}
 bool visible()const{return stage!=Idle;}
 int savedBase=48,step=0;
 int quota()const{return stage==Slide?3:10;}
 int target()const{
  static constexpr int pattern[]={60,61,62,61,60};
  return stage==Alternate?pattern[step%5]:stage==Repeat||stage==Slide?60:-1;
 }
 bool complete=false,writeError=false;
 int64_t remaining=20000,prevTick=-1;
 int probed=0,wouldSound=0;
 int frames=0,valid=0,slotChanges=0,bounces=0;
 int before=-1,last=-1,run=0;
 int64_t since=0,lastFrame=-1;
 int on=0,off=0,extra=0,early=0,changed=0,cancelled=0,unplanned=0;
 int attempts=0,wrong=0,rejected=0,missed=0,noOff=0,slides=0;
 int correct[3]{};
 vector<int64_t> delays;
 wstring feedback;
 struct Trial {
  bool active=false,stopped=false,early=false,changed=false;
  unsigned id=0;
  int key=-1,sound=-1,motion=0;
  int64_t us=0,delay=-1;
 } trial;
 void breakRun(){before=last=-1;run=0;lastFrame=-1;}
 void suspend(){prevTick=-1;breakRun();}
 void next(Stage s,ostream& log,int64_t now){
  stage=s;step=0;suspend();
  log<<"TEST_STEP "<<now<<' '<<int(stage)<<' '<<target()<<endl;
 }
 void frame(int64_t ms,int raw,int selected,bool handChanged,ostream& log){
  if(!running())return;
  if(handChanged){++slotChanges;breakRun();}
  if(stage==Seek){
   if(selected<0||trial.active)return;
   next(Sweep,log,ms);
  }
  if(stage==Sweep){++frames;if(selected>=0)++valid;}
  if(trial.active){
   if(stage==Slide&&trial.sound>=0&&!trial.stopped&&ms>trial.us/1000&&raw>=0&&raw>=trial.key+2)
    ++trial.motion;
   if(trial.sound>=0&&!trial.stopped&&selected>=0&&selected!=trial.sound)trial.changed=true;
   return;
  }
  // A short A-B-A is only a candidate. Do not bridge gaps or key presses.
  if(selected<0||ms-lastFrame>180||ms<=lastFrame)breakRun();
  if(selected<0)return;
  lastFrame=ms;
  if(selected==last){++run;return;}
  if(selected==before&&run<=2&&ms-since<110){
   ++bounces;log<<"TEST_BOUNCE "<<ms<<' '<<before<<' '<<last<<' '<<ms-since<<'\n';
  }
  before=last;last=selected;run=1;since=ms;
 }
 void tick(int64_t now,ostream& log){
  if(stage!=Sweep)return;
  if(prevTick>=0)remaining=max<int64_t>(0,remaining-(now-prevTick));
  prevTick=now;
  if(!remaining&&!trial.active)next(Repeat,log,now);
 }
 void down(unsigned id,int key,int64_t us){
  if(!running())return;
  breakRun();trial={};trial.active=true;trial.id=id;trial.key=key;trial.us=us;
  if(stage<Repeat)++unplanned;
 }
 void output(unsigned id,bool attack,int key,int64_t us){
  if(!running())return;
  if(attack){
   ++on;
   if(!trial.active||id!=trial.id||trial.sound>=0||trial.key<0||us<trial.us){++extra;return;}
   trial.sound=key;
   if(key==trial.key)trial.delay=us-trial.us;
   else trial.changed=true;
  }else{
   ++off;
   if(trial.active&&id==trial.id&&trial.sound==key)trial.stopped=true;
  }
 }
 void release(bool cancel,int64_t us,ostream& log){
  if(!trial.active)return;
  auto t=trial;trial={};breakRun();
  log<<"TEST_TRIAL "<<t.id<<' '<<int(stage)<<' '<<step+1<<' '<<target()<<' '<<t.key<<' '
     <<t.sound<<' '<<t.delay<<' '<<t.stopped<<' '<<t.early<<' '<<t.changed<<' '<<t.motion<<' '<<cancel<<endl;
  if(cancel){++cancelled;feedback=L"已中断，本次重做";return;}
  if(stage<Repeat){feedback=L"移动测试无需按空格";return;}
  ++attempts;
  if(t.early)++early;
  if(t.changed)++changed;
  if(t.sound>=0&&!t.stopped)++noOff;
  if(t.delay>=0)delays.push_back(t.delay);
  if(t.key<0){++rejected;feedback=L"未选到琴键";}
  else if(t.sound<0){++missed;feedback=L"已选键，未起音";}
  else if(t.sound!=target()){++wrong;feedback=L"目标 "+wide(pitch(target()))+L"    实际 "+wide(pitch(t.sound));}
  else if(t.early||!t.stopped||t.changed||t.key!=target())feedback=L"检查停音或换音";
  else if(stage==Slide&&t.motion<2)feedback=L"未确认横移";
  else{
   ++correct[stage-Repeat];if(stage==Slide)++slides;
   feedback=wide(pitch(t.sound))+L" 正确";
  }
  if(++step==quota()){
   if(stage==Slide){complete=true;stage=Result;}
   else next(Stage(stage+1),log,us/1000);
  }
 }
 pair<int64_t,int64_t> latency()const{
  if(delays.empty())return {-1,-1};
  auto v=delays;sort(v.begin(),v.end());size_t n=v.size();
  return {(v[(n-1)/2]+v[n/2])/2,v[(95*n-1)/100]};
 }
 void summary(ostream& log){
  auto d=latency();
  log<<"TEST_RESULT "<<(complete?"COMPLETE":"PARTIAL")<<" attempts="<<attempts
     <<" repeat_ok="<<correct[0]<<" alternate_ok="<<correct[1]<<" slide_ok="<<slides
     <<" sweep_frames="<<frames<<" sweep_valid="<<valid<<" bounces="<<bounces
     <<" wrong="<<wrong<<" no_key="<<rejected<<" missing_on="<<missed<<" extra_on="<<extra
     <<" on="<<on<<" off="<<off<<" missing_off="<<noOff<<" early_off="<<early
     <<" pitch_change="<<changed<<" hand_changes="<<slotChanges<<" cancelled="<<cancelled
     <<" unplanned_space="<<unplanned<<" n_delay="<<delays.size()
     <<" median_us="<<d.first<<" p95_us="<<d.second<<endl;
 }
};
