 void startGuide(){
  if(sim.held||background||guide.running())return;
  const int original=guide.visible()?guide.savedBase:engine.base;
  clear();
  if(trace.is_open())trace.close();
  startTrace();
  if(!trace.is_open()||!trace){
   MessageBoxW(host,L"无法创建测试日志，请检查 DeskHands 目录。",L"未开始测试",MB_OK);return;
  }
  guide={};guide.savedBase=original;engine.base=48;
  pausedInput=false;tuningOpen=false;suspended=false;
  sim.select(port.gate,cameraTap()?glove::Simulator::CameraTap:glove::Simulator::Manual);
  trace<<"# TEST_TRIAL id stage attempt target selected sound delay_us off early changed motion_frames cancelled\n";
  trace<<"TEST_BEGIN "<<clockMs()<<" 1 "<<followSingle<<' '<<mirror<<' '<<turn<<(cameraTap()?" VISION":" SPACE")<<endl;
  frontFrames[0]=frontFrames[1]=0;
  if(front&&cameraTap())trace<<"FRONT_BEGIN 1"<<endl;
  guide.next(DeskGuide::Seek,trace,clockMs());
 }
 void endGuide(){
  finishTrigger("CANCEL",clockUs());
  if(cameraTap())trace<<"PROBE_RESULT "<<guide.probed<<' '<<guide.wouldSound<<endl;
  guide.summary(trace);
  if(front&&cameraTap())trace<<"FRONT_END "<<frontFrames[0]<<' '<<frontFrames[1]<<endl;
  trace.close();
  guide.writeError=!trace;guide.stage=DeskGuide::Result;
  engine.base=guide.savedBase;pausedInput=false;clear();
 }
 void guidePanel(float bottom){
  using namespace studio;
  auto& g=guide;
  auto n=[](int v){return to_wstring(v);};
  constexpr Color violet=0xc7b4ff,amber=0xffc364;
  auto row=[&](float y,const wstring& s,Color c=studio::white,float size=17){
   text(798,y,s,size,c,0,581);
  };
  if(!g.running()){
   row(107,g.writeError?L"日志写入失败 · 数据可能不完整":g.complete?L"测试完成":L"已保存部分结果",
       g.writeError?amber:green,21);
   text(1380,107,n(g.attempts)+L" / 23 次",16,muted,1);
   row(146,L"定点正确 "+n(g.correct[0])+L" / 10      换键正确 "+n(g.correct[1])+L" / 10      滑动通过 "+n(g.slides)+L" / 3");
   row(177,L"未选键 "+n(g.rejected)+L"     错音 "+n(g.wrong)+L"     漏响 "+n(g.missed)+L"     额外起音 "+n(g.extra),amber);
   row(207,L"疑似跳键 "+n(g.bounces)+L"     提前停音 "+n(g.early)+L"     换音 "+n(g.changed)+L"     缺停音 "+n(g.noOff));
   if(cameraTap())row(237,L"悬空候选起音 "+n(g.wouldSound)+L" 次    有效检测 "+n(g.probed)+L" 帧    起音 / 停音 "+n(g.on)+L" / "+n(g.off),muted,15);
   else row(237,L"滑过琴区有效帧 "+n(g.valid)+L" / "+n(g.frames)+L"      起音 / 停音 "+n(g.on)+L" / "+n(g.off),muted,15);
   auto d=g.latency();
   wstring delay=d.first<0?L"暂无可配对的起音":cameraTap()?
    L"触发帧到软件起音    中位 "+to_wstring(d.first/1000)+L" ms    P95 "+to_wstring(d.second/1000)+L" ms":
    L"空格到软件起音    中位 "+to_wstring(d.first)+L" μs    P95 "+to_wstring(d.second)+L" μs";
   row(268,delay,green,16);
   if(bottom>385)row(299,cameraTap()?L"仅统计已识别的敲击    中断重做 "+n(g.cancelled)+L" 次":L"跟踪阶段按空格 "+n(g.unplanned)+L" 次      中断重做 "+n(g.cancelled)+L" 次",muted,14);
   row(bottom-42,front&&cameraTap()?L"主 / 副 "+n(frontFrames[0])+L" / "+n(frontFrames[1])+L" 帧 · 在 GEIST 训练中心复核配对片段":tracePath.filename().wstring(),muted,14);
   button(TestClose,798,bottom,220,L"结束并保存，返回琴键");
   button(Report,976,bottom,168,L"全部输入统计",true);
   button(TestStart,1218,bottom,162,L"重新测试",false,true);
   return;
  }
  bool paused=pausedInput||background;
  int phase=max(1,int(g.stage)-1);
  const wchar_t* titles[]={L"食指跟踪",L"定点连按",L"黑白键切换",L"按住滑动"};
  row(105,L"引导测试    "+n(phase)+L" / 4     "+titles[phase-1],studio::white,19);
  text(1380,105,paused?L"已暂停":front&&cameraTap()?L"主 "+n(frontFrames[0])+L"  副 "+n(frontFrames[1]):L"●  记录中",14,paused?amber:green,1);
  for(int i=0;i<4;++i){
   float x=798+147*i;
   box(x,129,141,5,2,0x30445c);
   float f=i<phase-1?1.f:i>=phase?0.f:phase==1?1-g.remaining/20000.f:float(g.step)/g.quota();
   if(f>0)box(x,129,141*f,5,2,green);
  }
  bool sweep=phase==1,wait=g.stage==DeskGuide::Seek;
  wstring title=wait?L"右手食指移入琴区":sweep?L"来回滑过黑白键":L"目标   "+wide(pitch(g.target()));
  row(169,paused?L"测试已暂停":title,violet,25);
  text(1380,169,sweep?to_wstring((g.remaining+999)/1000)+L" 秒":n(g.step+1)+L" / "+n(g.quota()),19,studio::white,1);
  wstring hint=wait?L"只伸右手，选中任意键后自动计时 20 秒":
   sweep?L"左右往返，不按空格。下一项是 C4 定点连按":
   phase==2?L"保持指尖在 C4，每次按下空格后松开":
   phase==3?L"跟随紫色标记    C4   C#4   D4   C#4   C4    共两轮":
   L"从 C4 按住空格，向右滑过多个键再松开";
  if(cameraTap()&&!wait){
   if(sweep)hint=L"悬空左右移动，静音检测误触。计时结束后再敲 C4";
   else if(tap.state==IndexTap::Rest)hint=L"食指轻放在目标键上，抬起后自然敲下";
   else if(tap.state==IndexTap::Learn)hint=L"只抬起食指，稍停，再落回桌面";
   else if(phase==4)hint=L"敲下 C4，贴桌向右滑过几个键，再抬起";
   else hint=phase==2?L"轻敲 C4，抬指完成一次。无需空格":L"抬指移动到紫色目标键，敲桌后再抬起";
  }
  row(207,paused?(background?L"点击窗口继续":L"点击下方继续测试"):hint,studio::white,16);
  int key=visionKey(clockMs());
  wstring status=key<0?indexStatus(clockMs()):L"当前选键   "+wide(pitch(key));
  if(cameraTap()&&!sweep&&!paused)status+=L"    "+tapHint();
  else if(!cameraTap()&&key>=0)status+=sim.held?L"    空格按住":L"    空格松开";
  row(242,status,amber);
  row(271,sweep?L"琴区有效帧 "+n(g.valid)+L" / "+n(g.frames)+L"    疑似跳键 "+n(g.bounces):
      g.feedback.empty()?(cameraTap()?L"绿色表示发声，抬指停音并计数":L"每次松开后进入下一次，未选中也记入结果"):L"上一次    "+g.feedback,muted,15);
  if(cameraTap()&&!sweep)button(TestRest,984,bottom,149,L"重新学触桌");
  row(bottom-40,L"已完成 "+n(g.attempts)+L" / 23 次      失焦自动暂停，进度保留",muted,14);
  button(TestStop,798,bottom,240,L"退出测试，返回琴键");
  button(Pause,1218,bottom,162,pausedInput?L"继续测试":L"暂停测试",true);
 }
