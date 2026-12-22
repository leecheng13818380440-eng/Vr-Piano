#pragma once
// Included inside namespace desk. No image or audio buffers enter this recorder.
struct DesktopTake {
 enum State {Idle,Waiting,Recording,Review};
 State state=Idle;
 bool enabled=false,stereo=false;
 int task=6,interval=800;
 int64_t start=0,stable=0,seen[2]{},cue[10]{};
 int count[2]{},good[2]{},total[2]{},ncue=0;
 wstring msg;
 string meta;
 struct Entry {int view; Observation obs;};
 vector<Entry> rows;
 bool busy()const{return state==Waiting||state==Recording;}
 void cancel(const wstring& why){
  rows.clear();state=Idle;stable=0;msg=why;
 }
 void arm(bool dual,int primary,int secondary,bool mirror,bool turn,bool reverse){
  cancel(L"");state=Waiting;stereo=dual;
  interval=task==13?400:800;
  meta=to_string(primary)+","+to_string(secondary)+","+to_string(mirror)+","+to_string(turn)+","+to_string(reverse);
  ncue=0;
  for(int i:{0,1})good[i]=total[i]=count[i]=0;
 }
 void observe(int view,const Observation& obs){
  seen[view]=obs.ms;count[view]=obs.count;
  if(state!=Recording||obs.ms<start||obs.ms>=start+duration())return;
  rows.push_back({view,obs});
  total[view]++;good[view]+=obs.count==2;
 }
 int duration()const{return 6000+10*interval;}
 void tick(int64_t now){
  bool valid=count[0]==2&&now-seen[0]<300&&(!stereo||(count[1]==2&&now-seen[1]<300));
  if(state==Waiting){
   if(!valid)stable=0;
   else if(!stable)stable=now;
   else if(now-stable>=1500){state=Recording;start=now;}
  }
  if(state!=Recording)return;
  auto dt=now-start;
  if(ncue<10&&dt>=3000+ncue*interval){
   if(dt>3000+ncue*interval+interval/2){cancel(L"节拍中断，请重录");return;}
   cue[ncue++]=dt;
  }
  if(dt<duration()+180)return;
  for(int v=0;v<=int(stereo);v++){
   if(total[v]<duration()/200||good[v]*10<total[v]*8){
    cancel(L"有效双手帧不足，请调整镜头重录");return;
   }
  }
  state=Review;
 }
 void save(){
  if(state!=Review)return;
  auto dir=root/"LabData"/"takes";
  auto id=to_string(chrono::duration_cast<chrono::milliseconds>(chrono::system_clock::now().time_since_epoch()).count());
  error_code ec;fs::create_directories(dir,ec);
  auto tmp=dir/(id+".part"),dst=dir/(id+".csv");
  ofstream file(tmp);
  file<<"# desk_v1,task,"<<task<<",duration_ms,"<<duration()<<",views,"<<1+stereo<<",primary_secondary_mirror_turn_reverse,"<<meta<<"\n";
  file<<"# prompt_ms";for(int i=0;i<ncue;i++)file<<","<<cue[i];
  file<<"\nms,view,aspect,hands";
  for(int h:{0,1}){
   file<<",label"<<h;
   for(int j=0;j<21;j++)for(char axis:string("xyz"))file<<","<<axis<<h<<"_"<<j;
  }
  file<<"\n";
  for(auto& item:rows){
   auto& obs=item.obs;
   file<<obs.ms-start<<","<<item.view<<","<<obs.aspect<<","<<obs.count;
   for(auto& hand:obs.hands){
    file<<","<<hand.label;
    for(auto p:hand.p)file<<","<<p.x<<","<<p.y<<","<<p.z;
   }
   file<<"\n";
  }
  file.close();
  if(file)fs::rename(tmp,dst,ec);
  if(!file||ec){msg=L"写入失败，请检查空间";return;}
  cancel(L"已保存到本机 · "+to_wstring(rows.size())+L" 帧");
 }
 wstring name()const{
  const wchar_t* names[]={L"拇指",L"食指",L"中指",L"无名指",L"小指"};
  if(task<10)return wstring(task<5?L"左手":L"右手")+names[task%5];
  return task==10?L"双手静止":task==11?L"贴桌平移":task==12?L"右食指＋中指齐敲":L"右食指快敲";
 }
 void draw(float y,float h){
  using namespace studio;
  auto dt=clockMs()-start;
  box(34,y,1372,h,14,0x102239);
  text(58,y+28,L"真实桌面采集   /   "+name(),19,studio::white,0);
  text(1380,y+28,L"仅本地保存手部坐标和提示时间 · 不录音录像",14,muted,1);
  float mid=y+h*.48f;
  bool quiet=task==10||task==11;
  wstring prompt=quiet?L"前后静止，亮灯期间"+name()+L"，不要敲击":L"双手平放 · 每亮一格，"+name()+L"敲一下，共 10 下";
  if(state==Waiting)prompt=L"双手平放到空桌面，保持在镜头内 1.5 秒";
  if(state==Recording){
   prompt=dt<3000?L"保持静止   "+to_wstring(3-dt/1000):dt>=3000+interval*10?L"结束 · 双手保持静止":name()+(quiet?L" · 不敲击":L" · 敲   ")+to_wstring(ncue)+L" / 10";
  }
  if(state==Review)prompt=msg.empty()?(quiet?L"没有敲击？确认后保存":L"按提示完成 10 次？确认后保存，否则重录"):msg;
  text(720,mid-9,prompt,22,green);
  float line=y+h-27;
  if(state==Recording){
   for(int i=0;i<10;i++)box(420+i*61,mid+17,54,9,4,i<ncue?(i==ncue-1&&dt-cue[i]<210?0xffffff:green):0x304760);
  }
  if(state==Idle){
   button(PrevTask,54,line,94,L"上一项");button(NextTask,158,line,94,L"下一项");
   text(720,line,msg.empty()?L"点击开始后再放好双手 · 无需实体琴键":msg,15,muted);
   button(ArmTake,1198,line,182,L"开始采集",false,true);
  }else if(state==Review){
   button(DiscardTake,54,line,142,L"丢弃重录");
   text(720,line,L"双手可见帧   主摄 "+to_wstring(good[0])+L" / "+to_wstring(total[0])+(stereo?L"    副摄 "+to_wstring(good[1])+L" / "+to_wstring(total[1]):L""),15,muted);
   button(SaveTake,1198,line,182,L"确认保存",false,true);
  }else button(DiscardTake,1198,line,182,L"取消采集");
 }
};
