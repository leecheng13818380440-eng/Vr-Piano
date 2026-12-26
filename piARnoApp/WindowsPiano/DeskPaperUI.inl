 // Independent of legacy FrontPlane profiles. Startup always asks for a
 // fresh reference, even when a matching saved rig is available.
 struct PaperSession {
  enum Stage {Off,Corners,Ready,Sliding,Offset,Review,Verify};
  Stage stage=Off;
  bool enabled=false,live=false,obscured[2]{};
  a4::Model model;
  a4::Drift ref[2];
  int counts[2]{},goal=0;
  Plane clicks[2];
  struct Rect {float x,y,w,h;} panes[2]{};
  vector<a4::Sample> samples;
  array<a4::XY,4> measured{};
  a4::Dwell dwell;
  wstring message;
  string rig;
  int64_t start=0,checkAt=0;
  int64_t frames[2]{};
  bool active()const{return stage!=Off;}
 } paper;
 string paperId()const{
  string id=to_string(mirror)+"_"+to_string(turn)+"_"+to_string(metricFov);
  for(auto c:array<const Camera*,2>{&::camera,&second}){
   id+="_"+to_string(c->w)+"x"+to_string(c->h);
   for(auto ch:c->deviceId)id+="."+to_string(unsigned(ch));
  }
  return id;
 }
 fs::path paperPath()const{return root/"DeskHands"/"desk-a4-v1.txt";}
 void beginPaper(wstring why=L""){
  if(guide.running())endGuide();
  guide={};cancelLabel();editing=false;pausedInput=false;tuningOpen=false;
  pointerEnabled=true;playerView=false;pointerReverse=false;
  sim.select(port.gate,glove::Simulator::CameraTap);
  clear();surface={};metric={};frontLocated=false;loggedMetric=-1;
  paper={};paper.enabled=true;paper.stage=PaperSession::Corners;paper.message=why;
  if(!trace.is_open())startTrace();
  if(trace.is_open())trace<<"A4_BEGIN "<<clockMs()<<' '<<metricFov<<endl;
 }
 bool paperImage(int i,a4::Drift::Image& image){
  auto& c=i?second:camera;
  lock_guard<mutex> guard(c.lock);
  if(c.state!=2||!c.w||!c.h||c.pixels.size()<size_t(c.w)*c.h*4||
     c.frameTime==paper.frames[i]||clockMs()-c.frameTime>450)return false;
  image.load(c.pixels.data(),c.w,c.h,mirror!=turn,turn);paper.frames[i]=c.frameTime;
  return true;
 }
 void paperLog(){
  if(!trace.is_open())return;
  trace<<"A4_MODEL "<<clockMs()<<' '<<paper.live<<' '<<paper.model.noise<<' '<<paper.model.before<<' '<<paper.model.after;
  for(auto v:{paper.model.zero,paper.model.mx,paper.model.my})for(auto x:v)trace<<' '<<x;
  trace<<endl;
  for(int i:{0,1}){
   auto& v=paper.model.views[i];
   trace<<"A4_VIEW "<<clockMs()<<' '<<i<<' '<<v.fov<<' '<<v.error;
   for(auto p:v.plane.p)trace<<' '<<p.x<<' '<<p.y;
   trace<<endl;
  }
 }
 bool installPaper(bool reuse){
  auto& p=paper;auto& m=p.model;
  if(!pairedDevices()){p.message=L"等待主、副摄和识别线程就绪";return false;}
  auto id=paperId();
  if(reuse){
   ifstream f(paperPath());
   if(!m.read(f,id)){p.message=L"没有匹配当前设备、方向和分辨率的标定，请重新点四角";return false;}
  }else{
   for(int i:{0,1}){
    if(p.counts[i]!=4){p.message=L"主摄和副摄都要点满 4 个纸角";return false;}
    auto& c=i?second:camera;
    bool ok=m.views[i].fit(p.clicks[i],double(c.w)/c.h,metricFov);
    if(trace.is_open())trace<<"A4_FIT "<<clockMs()<<' '<<i<<' '<<ok<<' '<<m.views[i].error<<' '<<m.views[i].fov<<endl;
    if(!ok){
     p.counts[i]=0;
     p.message=wstring(i?L"副摄":L"主摄")+L"四角和 A4 不匹配，请横放纸张，重新点这一路的四角";return false;
    }
   }
  }
  if(!m.baseline(metric,double(camera.w)/camera.h,double(second.w)/second.h)){
   logMetric(clockMs());
   p.message=L"双目几何检查失败，检查两路四角和镜头间距后重标";return false;
  }
  p.rig=id;p.message.clear();p.stage=reuse?PaperSession::Verify:PaperSession::Ready;
  surface={};surface.a=m.views[0].plane;surface.b=m.views[1].plane;
  plane=surface.a;surface.ready=frontLocated=true;
  clear();paperLog();logMetric(clockMs());return true;
 }
 bool anchorPaper(){
  for(int i:{0,1}){
   a4::Drift::Image img;
   paper.frames[i]=0;
   if(!paperImage(i,img)||!paper.ref[i].start(img,paper.model.views[i].plane)){
    paper.message=wstring(i?L"副摄":L"主摄")+L"参照点不足，移开手，让纸边和桌面有明显颜色差异后重试";return false;
   }
  }
  paper.checkAt=clockMs()+1000;
  paper.obscured[0]=paper.obscured[1]=false;
  return true;
 }
 wstring paperWarning()const{
  if(!paper.obscured[0]&&!paper.obscured[1])return L"";
  return wstring(paper.obscured[0]?(paper.obscured[1]?L"双摄":L"主摄"):L"副摄")+L"参照点不清 · 移开手核对纸张位置";
 }
 void paperCommand(int id){
  auto& p=paper;
  if(id==PaperOpen){beginPaper();return;}
  if(id==Retry){startCamera();beginPaper();return;}
  if(id==PaperCancel){
   clear();surface={};metric={};frontLocated=false;paper={};paper.enabled=true;
   if(trace.is_open())trace<<"A4_CANCEL "<<clockMs()<<endl;
   return;
  }
  if(id==PaperReuse&&p.stage==PaperSession::Corners){installPaper(true);return;}
  if(id==PaperUndoMain||id==PaperUndoSide){
   int i=id==PaperUndoSide;
   if(p.stage==PaperSession::Corners&&p.counts[i])--p.counts[i];
   p.message.clear();return;
  }
  if(id==PaperRetryZero){p.samples.clear();p.dwell={};p.goal=0;p.stage=PaperSession::Ready;p.message.clear();p.checkAt=0;return;}
  if(id==PaperRetryFix){p.goal=0;p.dwell={};p.stage=PaperSession::Offset;p.message.clear();return;}
  if(id!=PaperNext)return;
  if(p.stage==PaperSession::Corners){installPaper(false);return;}
  if(!pairedDevices()||p.rig!=paperId()){beginPaper(L"摄像头已改变，请重新点四角");return;}
  if(p.stage==PaperSession::Ready){
   if(!anchorPaper())return;
   p.start=0;p.samples.clear();p.stage=PaperSession::Sliding;p.message.clear();clear();
   if(trace.is_open())trace<<"A4_ZERO_ARM "<<clockMs()<<endl;
   return;
  }
  if(p.stage==PaperSession::Verify&&!anchorPaper())return;
  if(p.stage!=PaperSession::Review&&p.stage!=PaperSession::Verify)return;
  if(p.stage==PaperSession::Review){
   auto path=paperPath(),tmp=path;tmp+=L".tmp";
   ofstream f(tmp);p.model.write(f,p.rig);f.close();
   if(!f||!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
    p.message=L"未能保存，请检查 DeskHands 目录后重试";return;
   }
  }
  p.live=metricLive=true;p.stage=PaperSession::Off;clear();paperLog();
  if(trace.is_open())trace<<"A4_LIVE "<<clockMs()<<' '<<heightGate<<endl;
 }
 void paperSample(){
  auto& p=paper;
  a4::Sample s{{metric.point.x*a4::unit,metric.point.y*a4::unit},metric.height*a4::unit,metric.at};
  if(p.stage==PaperSession::Sliding&&s.p.x>=-35&&s.p.x<=332&&s.p.y>=-35&&s.p.y<=245){
   if(!p.start)p.start=s.t;
   if(s.t>=p.start&&s.t-p.start<=8000)p.samples.push_back(s);
  }
  if(p.stage!=PaperSession::Offset)return;
  s.z-=p.model.eval(p.model.zero,s.p);
  if(!p.dwell.add(s,a4::goals[p.goal],p.measured[p.goal]))return;
  auto q=p.measured[p.goal];
  if(trace.is_open())trace<<"A4_TOUCH "<<s.t<<' '<<p.goal<<' '<<q.x<<' '<<q.y<<endl;
  if(++p.goal<4)return;
  bool ok=p.model.learnFix(p.measured);
  if(trace.is_open())trace<<"A4_FIX "<<clockMs()<<' '<<ok<<' '<<p.model.before<<' '<<p.model.after<<endl;
  if(ok){p.stage=PaperSession::Review;p.message.clear();}
  else{p.goal=0;p.message=L"触点偏差过大，请按标记重新摸四角，指腹轻贴、手掌保持入镜";}
 }
 void paperPoll(int64_t now){
  auto& p=paper;
  if(!p.enabled||(!p.active()&&!p.live))return;
  if(!p.rig.empty()&&(!pairedDevices()||paperId()!=p.rig)){
   beginPaper(L"摄像头连接或画幅变化，旧标定已停用，请重新标定");return;
  }
  if(p.stage==PaperSession::Sliding&&p.start&&now-p.start>=8050){
   bool ok=p.model.learnZero(p.samples);
   if(trace.is_open())trace<<"A4_ZERO "<<now<<' '<<ok<<' '<<p.samples.size()<<' '<<p.model.noise<<endl;
   p.stage=ok?PaperSession::Offset:PaperSession::Ready;p.goal=0;p.dwell={};
   if(!ok){p.checkAt=0;p.message=p.samples.size()<15?L"双目有效点不足 15 个，露出食指和手掌再试":L"抖动过大或滑动范围不足，请贴纸画大圈，左右跨 12 厘米、前后跨 6 厘米";}
  }
  if(!p.checkAt||now<p.checkAt)return;
  p.checkAt=now+1000;
  for(int i:{0,1}){
   a4::Drift::Image img;
   auto& ref=p.ref[i];
   auto result=paperImage(i,img)?ref.check(img):(++ref.lost>=5?a4::Drift::Obscured:a4::Drift::Uncertain);
   if(trace.is_open())trace<<"A4_DRIFT "<<now<<' '<<i<<' '<<result<<' '<<ref.displacement<<' '<<ref.good<<' '<<ref.refs.size()<<endl;
   if(result==a4::Drift::Stable)p.obscured[i]=false;
   if(result==a4::Drift::Obscured)p.obscured[i]=true;
   if(result==a4::Drift::Moved){
    beginPaper(wstring(i?L"副摄":L"主摄")+L"或纸张发生移动，请重新标定");return;
   }
  }
 }
 bool paperClick(LPARAM lp){
  using namespace studio;
  if(!paper.active()||paper.stage!=PaperSession::Corners||unit<=0||!pairedDevices())return false;
  for(int i:{0,1}){
   auto r=paper.panes[i];if(r.w<=0||r.h<=0)continue;
   double x=(GET_X_LPARAM(lp)/unit-(W-1440)*.5f-r.x)/r.w,y=(GET_Y_LPARAM(lp)/unit-r.y)/r.h;
   if(x<0||x>1||y<0||y>1)continue;
   auto& n=paper.counts[i];
   if(n<4){
    for(int j=0;j<n;j++)if(a4::distance(paper.clicks[i].p[j],{x,y})<.015)return true;
    paper.clicks[i].p[n++]={x,y};paper.message.clear();
    if(trace.is_open())trace<<"A4_CLICK "<<clockMs()<<' '<<i<<' '<<n<<' '<<x<<' '<<y<<endl;
   }
   return true;
  }
  return false;
 }
 static wstring paperNumber(double x){return to_wstring(int(round(x*10))/10)+L"."+to_wstring(abs(int(round(x*10)))%10);}
 void drawPaper(){
  using namespace studio;
  auto& p=paper;auto s=p.stage;bool corners=s==PaperSession::Corners;
  box(0,0,1440,64,0,ground);
  text(32,32,L"piARno   /   双目 A4 标定",22,studio::white,0);
  text(720,32,background?L"窗口暂停，点回窗口继续":!pairedDevices()?L"正在连接双摄和识别模型":corners?L"1 / 4    标出纸角":
   s==PaperSession::Offset?L"3 / 4    指尖位移校准":s==PaperSession::Review?L"4 / 4    确认并保存":s==PaperSession::Verify?L"核对已保存的轮廓":L"2 / 4    校准桌面高度",19,green);
  button(PaperCancel,1190,32,218,L"返回屏幕琴键   Esc",true);
  float top=115,bottom=H-162;
  for(int i:{0,1}){
   auto& cam=i?second:camera;auto& worker=i?side:live;auto& e=i?witness:engine;
   float x=28+704.f*i,w=680,h=bottom-top;
   bool ready=cam.state==2&&cam.w&&cam.h;
   wstring title=i?L"副摄":L"主摄";
   if(ready)title+=L"    "+to_wstring(cam.w)+L" × "+to_wstring(cam.h)+L"     采集 "+to_wstring(cam.captureFps.load())+L"    识别 "+to_wstring(worker.fps.load())+L" FPS";
   text(x,89,title,16,studio::white,0,465);
   text(x+w,89,corners?to_wstring(p.counts[i])+L" / 4 个角":L"拟合误差 "+paperNumber(p.model.views[i].error)+L" px",16,green,1);
   preview(x,top,w,h,cam,e);p.panes[i]={};
   if(!ready){text(x+w/2,top+h/2,cam.state==4?L"未连接，请检查相机后点重连":L"等待相机画面",17,muted);continue;}
   float scale=min(w/cam.w,h/cam.h),rw=cam.w*scale,rh=cam.h*scale;
   auto rect=p.panes[i]={x+(w-rw)/2,top+(h-rh)/2,rw,rh};
   auto px=[&](a4::XY v){return rect.x+float(v.x)*rw;};
   auto py=[&](a4::XY v){return rect.y+float(v.y)*rh;};
   auto& points=corners?p.clicks[i].p:p.model.views[i].plane.p;
   if(!corners){
    color(green);glBegin(GL_LINE_LOOP);for(auto v:points)glVertex2f(px(v),py(v));glEnd();
   }
   for(int j=0;j<(corners?p.counts[i]:4);j++){
    auto v=points[j];bool target=s==PaperSession::Offset&&j==p.goal;
    float r=target?16.f:6.f;
    box(px(v)-r-2,py(v)-r-2,r*2+4,r*2+4,r+2,ground);
    box(px(v)-r,py(v)-r,r*2,r*2,r,target?0xffbe53:green);
    if(target)text(px(v),py(v),to_wstring(j+1),15,ground);
   }
   if(!corners&&tracks[i].accepted&&clockMs()-tracks[i].stamp<180){
    auto v=tracks[i].tip;box(px(v)-5,py(v)-5,10,10,5,0x2185ff);
   }
  }
  wstring hint,detail,next;
  if(corners){
   hint=L"横放并固定一张 A4 纸，长边左右朝向。在两幅画面里分别用鼠标点四个纸角，顺序不限。";
   detail=L"两路都要看清整张纸。后续测试请保留纸张，不要碰动相机。";
   if(pairedDevices()){
    button(PaperUndoMain,30,H-35,142,L"撤销主摄点");button(PaperUndoSide,184,H-35,142,L"撤销副摄点");
    button(PaperReuse,345,H-35,180,L"检查上次标定");
    if(p.counts[0]==4&&p.counts[1]==4)next=L"检查四角并继续";
   }else button(Retry,30,H-35,180,L"重连相机",true);
  }else{
   button(PaperOpen,30,H-35,150,L"重标纸角");
   if(s==PaperSession::Ready){
    hint=L"核对绿色轮廓，移开手后点「开始贴纸」。食指贴纸画大圈，指尖入镜配对后计时 8 秒。";
    detail=L"保持手掌和食指同时入镜，左右跨至少 12 厘米，前后跨至少 6 厘米。";next=L"开始贴纸";
   }else if(s==PaperSession::Sliding){
    hint=p.start?L"食指保持贴纸，画大圈     还剩 "+to_wstring(max(0,int((8999-clockMs()+p.start)/1000)))+L" 秒":L"把一根食指贴在纸面上，等待双目识别后开始计时";
    detail=L"双目有效点 "+to_wstring(p.samples.size())+L"    ·    蓝点为检测到的指尖";
   }else if(s==PaperSession::Offset){
    hint=L"用食指轻贴两幅画面的黄色圆点，停稳约 0.7 秒    "+to_wstring(p.goal+1)+L" / 4";
    detail=L"请让两路都看清食指，轻贴黄色圆点停稳";
    if(metric.fresh(clockMs())){
     a4::XY q{metric.point.x*a4::unit,metric.point.y*a4::unit};
     detail=L"距目标 "+paperNumber(a4::distance(q,a4::goals[p.goal]))+L" mm    ·    离纸 "+paperNumber(metric.height*a4::unit-p.model.eval(p.model.zero,q))+L" mm    ·    稳定采样 "+to_wstring(p.dwell.hold.size())+L" 帧";
    }
   }else if(s==PaperSession::Verify){
    hint=L"确认两幅画面的绿线仍贴合纸边，移开手后再使用上次标定。";detail=L"相机或纸张动过请重标纸角。";next=L"吻合，返回琴键";
   }else{
    hint=L"完成校准    ·    高度波动 "+paperNumber(p.model.noise)+L" mm    ·    四角最大偏差 "+paperNumber(p.model.before)+L" → "+paperNumber(p.model.after)+L" mm";
    detail=L"偏差来自校准点，不代表演奏精度。保留 A4 纸，左右选音、前伸选黑键，食指落桌发声。";next=L"保存并返回琴键";
   }
   if(s!=PaperSession::Ready&&s!=PaperSession::Verify)button(PaperRetryZero,195,H-35,140,L"重做贴纸");
   if(s==PaperSession::Review||s==PaperSession::Offset)button(PaperRetryFix,348,H-35,140,L"重做位移");
  }
  if(!paperWarning().empty()&&p.checkAt)detail=paperWarning();
  text(720,H-126,hint,19,studio::white,.5f,1360);
  text(720,H-87,p.message.empty()?detail:p.message,16,p.message.empty()?muted:0xffc364,.5f,1360);
  if(corners&&(p.counts[0]||p.counts[1]))button(PaperOpen,912,H-35,150,corners?L"清空纸角":L"从头开始");
  if(!next.empty())button(PaperNext,1110,H-35,300,next,false,true);
 }
