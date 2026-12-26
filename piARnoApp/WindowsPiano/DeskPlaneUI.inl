 bool playerView=true,overlayFront=false,frontLocated=false;
 FrontFit frontFit;
 FrontCursor cursors[2];
 PalmOrder palmOrder;
 FrontTrack tracks[2];
 FrontStereo stereo;
 FrontPair frontPair;
 int stereoUsedFrames=0,stereoFallbackFrames=0;
 DeskMetric metric;
 bool metricLive=false,nativeHD=false,heightGate=false,sbs=false;
 double metricFov=67.2;
 static constexpr double raisedLimit=1.2;
 EuroCursor deskEuro;
 MotionPointer deskPointer,screenPointer;
 int loggedMetric=-1,metricSlot[2]{-1,-1};
 bool outsideDesk=false;
 enum Source {None,Screen,Single,Stereo,Outside,Held,Blocked};
 Source applied=None;
 int64_t appliedAt=-1;
 bool metricOn()const{return metricLive&&pointing()&&surface.ready&&metric.valid&&(!paper.enabled||paper.live);}
 void metricSettings(){
  double fov;
  if(ifstream(root/"DeskHands"/"stereo-fov.txt")>>fov&&fov>20&&fov<150)metricFov=fov;
 }
 void resetPair(bool aux){
  metric.clear();metricSlot[aux]=-1;
  if(!aux){deskEuro={};deskPointer={};screenPointer={};outsideDesk=false;applied=None;appliedAt=-1;}
  // The calibration dwell checks its own age. Discard live evidence immediately.
 }
 void logMetric(int64_t ms){
  if(!trace.is_open()||!metric.tried||loggedMetric==metric.revision)return;
  loggedMetric=metric.revision;
  trace<<"METRICCAL "<<ms<<' '<<metric.valid<<' '<<metricLive<<' '<<metricFov<<' '<<metric.depth<<' '<<metric.baseline;
  for(auto& c:metric.cam)trace<<' '<<c.x<<' '<<c.y<<' '<<c.height<<' '<<c.depth<<' '<<c.skew;
  trace<<' '<<metric.issue<<' '<<metric.cam[0].issue<<' '<<metric.cam[1].issue<<' '<<metric.fovs[0]<<' '<<metric.fovs[1]<<endl;
 }
 void measure(bool aux,int64_t ms,Plane::XY tip){
  if(!surface.ready||editing)return;
  auto aspect=[](const Camera& c){return double(c.w)/max(1,int(c.h));};
  if(!paper.enabled)metric.configure(surface.a,surface.b,aspect(camera),aspect(second),metricFov);
  logMetric(ms);
  if(metric.push(aux,ms,tip)){
   if(trace.is_open())trace<<"METRIC "<<metric.at<<' '<<metric.height<<' '<<metric.residual<<' '<<metric.point.x<<' '<<metric.point.y<<'\n';
   if(paper.active())paperSample();
  }else if(metric.rejected&&trace.is_open())trace<<"PAIR_REJECT "<<ms<<' '<<metric.used<<'\n';
 }
 double relativeHeight()const{
  if(!paper.live)return metric.height;
  return metric.height-paper.model.eval(paper.model.zero,{metric.point.x*a4::unit,metric.point.y*a4::unit})/a4::unit;
 }
 Plane::XY deskKey(Plane::XY image,int64_t ms)const{
  if(!paper.live)return metric.keyboard(image,ms);
  // Keep the low-latency main ray. Use the paired height when available.
  // During fallback intersect with the learned contact plane instead of
  // assuming the tracked landmark is on the paper itself.
  auto q=metric.desk(0,image),d=metric.slope(0,q);
  auto& m=paper.model;auto z=m.zero;
  double denom=1-z[0]*d.x-z[1]*d.y;
  double h=metric.fresh(ms)?metric.height:
    (denom>.25?m.eval(z,{q.x*a4::unit,q.y*a4::unit})/a4::unit/denom:0);
  h=std::clamp(h,-1.5,3.);
  auto v=m.fix({(q.x+h*d.x)*a4::unit,(q.y+h*d.y)*a4::unit});
  return {v.x/a4::unit,v.y/a4::depth};
 }
 bool deskInput(int64_t ms,Plane::XY& out)const{
  if(!surface.ready||!metric.valid)return false;
  auto k=deskKey(deskEuro.pos,ms);
  double v=surface.a.playerAbove?1-k.y:k.y;
  out={.10+k.x/17.5,.34+.50*(1-v)};
  return DeskMetric::inside(k)&&DeskMetric::inside(deskKey(tracks[0].tip,ms));
 }
 wstring metricStatus()const{
  if(!surface.ready)return paper.enabled?L"未启用双目 · 点上方「A4 标定」":L"等待双摄贴桌校准";
  if(metric.tried&&!metric.valid)return L"双目标定不一致，请重标";
  if(!metricOn())return L"双目仅记录 · 屏幕坐标选键";
  if(background||pausedInput)return L"双目已标定 · 窗口暂停";
  if(!paperWarning().empty())return paperWarning();
  if(clockMs()-appliedAt>220||applied==None)return L"双目已标定 · 等待食指";
  if(applied==Outside)return L"指尖在琴区外 · 请移回纸面";
  if(applied==Held)return L"按住当前琴键 · 抬指松开";
  if(applied==Blocked)return L"指尖不稳定 · 暂停选键";
  return applied==Stereo?L"双目选键 · 食指落桌发声":L"双目配对不足 · 主摄桌面选键";
 }
 FrontTrack::Features posModel{4.958,-4.894,-3.567,-8.276,-1.291,-1.156};
 void trackCursor(Engine& e,bool aux){
  if(!front)return;
  auto& c=cursors[aux];
  auto& track=tracks[aux];
  if(tipState(e,e.now,true)!=4){
   resetPair(aux);
   if(e.visible>1)paper.dwell={};
   track.accepted=false;c.suspect=true;
   if(e.visible>1||e.now-c.stamp>160){c={};track={};if(!aux){stablePointer={};motion={};boneMotion={};}}
   return;
  }
  auto& palm=e.palms[e.palms[0].seen==e.now?0:1];
  int slot=palm.seen==e.palms[0].seen?0:1;
  if(palm.reacquired||(metricSlot[aux]>=0&&metricSlot[aux]!=slot)){
   if(metricSlot[aux]>=0&&metricSlot[aux]!=slot)paper.dwell={};
   resetPair(aux);track={};c={};
  }
  metricSlot[aux]=slot;
  if(!aux&&pointing()&&followSingle&&annotate<0){
   auto& joints=palm.joints.p;
   double span=joints[5].x-joints[17].x;
   if(!palmOrder.accept(e.now,span)){
    if(trace.is_open())trace<<"PALM_REJECT "<<e.now<<' '<<span<<'\n';
    resetPair(aux);track.accepted=false;c.suspect=true;return;
   }
  }
  auto& f=palm.tips[1];
  auto& cam=aux?second:camera;
  track.update(palm.joints.p,double(cam.w)/max(1,int(cam.h)),e.now,posModel);
  candidate(track,aux,e.now);
  if(annotate==int(aux)&&frozen.empty()){
   auto& src=aux?side:live;
   lock_guard<mutex> guard(src.gate);
   if(src.snapshotAt==e.now&&!src.snapshot.empty()){
    src.capture=false;frozen.swap(src.snapshot);fw=src.sw;fh=src.sh;
    labelTrack=track;
    labelSize=std::max(.045,hypot(track.palm[1].x-track.palm[4].x,(track.palm[1].y-track.palm[4].y)*fh/fw));
   }
  }
  if(trace.is_open())trace<<"TIP "<<e.now<<' '<<aux<<' '<<track.raw.x<<' '<<track.raw.y<<' '<<track.quality<<' '<<track.accepted<<' '<<track.outlier<<' '<<track.tip.x<<' '<<track.tip.y<<'\n';
  if(!track.accepted||track.outlier){resetPair(aux);track.accepted=false;c.suspect=true;return;}
  if(!editing){f.x=float(track.tip.x);f.y=float(track.tip.y);}
  Plane::XY tipXY{f.x,f.y};
  if(!aux&&pointing())tipXY=stablePointer.update(e.now,tipXY,palm.joints);
  if(!aux&&pointing()){
   bool bad=boneMotion.bone.reject(e.now,palm.joints.p,double(cam.w)/max(1,int(cam.h)));
   motion.update(e.now,tipXY,false);
   boneMotion.update(e.now,tipXY,bad);
  }
  auto xy=c.update(e.now,tipXY);
  if(trace.is_open())trace<<"CURSOR "<<e.now<<' '<<aux<<' '<<f.x<<' '<<f.y<<' '<<xy.x<<' '<<xy.y<<' '<<c.suspect<<'\n';
  // Keep vertical lift timing independent of the slower display filter.
  if(!editing&&c.suspect&&std::abs(f.x-xy.x)>.038)track.accepted=false;
  if(!track.accepted){resetPair(aux);return;}
  if(!aux)deskEuro.update(e.now,track.tip);
  measure(aux,e.now,track.tip);
 }
 int64_t nextFit=0,nextRefit=0,fitStamp[2]{};
 void findFrontDesk(int64_t now){
  if(!front||surface.ready||engine.visible||sim.held||editing||guide.visible()||tuningOpen||!pairedDevices()||now<nextFit)return;
  if(frontLocated&&now<nextRefit)return;
  nextFit=now+450; nextRefit=now+900;
  Plane result[2];
  for(int i=0;i<2;i++){
   auto& cam=i?second:camera; vector<BYTE> pixels;int w,h;
   { lock_guard<mutex> guard(cam.lock); if(cam.frameTime==fitStamp[i]||now-cam.frameTime>350){frontFit.count=0;return;} fitStamp[i]=cam.frameTime;pixels=cam.pixels;w=cam.w;h=cam.h; }
   if(!frontDesk(result[i],pixels,w,h,mirror!=turn,turn)){frontFit.count=0;if(trace.is_open())trace<<"DESK "<<now<<" REJECT "<<i<<endl;return;}
  }
  if(!frontFit.add(result[0],result[1]))return;
  bool first=!frontLocated;
  if(first){plane=result[0];frontLocated=true;selection.reset();}
  else for(int i=0;i<4;i++){plane.p[i].x=plane.p[i].x*.82+result[0].p[i].x*.18;plane.p[i].y=plane.p[i].y*.82+result[0].p[i].y*.18;}
  if(trace.is_open()){trace<<"DESK "<<now<<(first?" AUTO_PERSPECTIVE ":" AUTO_PERSPECTIVE_UPDATE ")<<frontFit.confidence()<<" ESTIMATE";for(auto a:plane.p)trace<<' '<<a.x<<' '<<a.y;trace<<endl;}
 }

 Observation handFrame{};
 // Paint the camera texture back through a landmark-based hand silhouette.
 void restoreHands(float x,float y,float w,float h){
  if(!handFrame.count||clockMs()-handFrame.ms>180)return;
  glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,::camera.tex);studio::color(studio::white);
  auto vertex=[&](float sx,float sy){
   float u=std::clamp(sx/w,0.f,1.f),v=std::clamp(sy/h,0.f,1.f);
   glTexCoord2f(u,v);
   glVertex2f(x+w*(mirror!=turn?1-u:u),y+h*viewY(turn?1-v:v,playerView));
  };
  for(int i=0;i<handFrame.count;i++){
   auto& hand=handFrame.hands[i];
   float scale=Engine::scaleOf(hand,w/h)*w;
   if(scale<.038f*w)continue;
   auto& a=hand.p;
   glBegin(GL_TRIANGLE_FAN);
   for(int j:{0,1,2,5,9,13,17})vertex(a[j].x*w,a[j].y*h);
   glEnd();
   auto stroke=[&](int j,int k,float r){
    float ax=a[j].x*w,ay=a[j].y*h,bx=a[k].x*w,by=a[k].y*h;
    float d=std::hypot(ax-bx,ay-by);
    if(d>.01f){
     float nx=(ay-by)*r/d,ny=(bx-ax)*r/d;
     glBegin(GL_QUADS);vertex(ax+nx,ay+ny);vertex(bx+nx,by+ny);
     vertex(bx-nx,by-ny);vertex(ax-nx,ay-ny);glEnd();
    }
    glBegin(GL_TRIANGLE_FAN);vertex(bx,by);
    for(int n=0;n<=14;n++){
     float angle=n*.448799f;vertex(bx+r*cosf(angle),by+r*sinf(angle));
    }
    glEnd();
   };
   for(int j:{1,5,9,13,17}){
    stroke(0,j,scale*.135f);
    for(int k=j;k<j+3;k++)stroke(k,k+1,scale*(j==1?.115f:j==17?.082f:.093f));
   }
  }
  glDisable(GL_TEXTURE_2D);
 }
 DeskSurface surface,savedSurface;
 bool requestSurface=false,restorePending=true;
 int lastSurfaceState=-1;
 int64_t sampleAfter=0;
 string cameraPair()const{
  string key="v1";
  for(const Camera* c:std::array<const Camera*,2>{&::camera,&second}){
   // Corners are normalized, so native 720p and its 2x2 average share them.
   int scale=c->w==1280&&c->h==720?2:1;
   key+="_"+to_string(c->w/scale)+"x"+to_string(c->h/scale);
   for(auto ch:(camera.deviceName==second.deviceName&&!c->deviceId.empty()?c->deviceId:c->deviceName))key+="."+to_string(unsigned(ch));
  }
  return key;
 }
 bool pairedDevices()const{
  return dual&&camera.state==2&&second.state==2&&live.status==1&&side.status==1;
 }
 void restoreSurface(){
  if(!sim.enabled||!restorePending||editing||profile.empty()||!pairedDevices())return;
  restorePending=false;
  ifstream f(root/profile);
  Plane p,b;
  for(auto& q:p.p)if(!(f>>q.x>>q.y))return;
  int above;string key;
  if(!(f>>above>>key)||key!=cameraPair())return;
  for(auto& q:b.p)if(!(f>>q.x>>q.y))return;
  if(!b.valid()||!p.valid())return;
  for(int i=0;i<4;i++)if(DeskSurface::distance(p.p[i],plane.p[i])>.00001)return;
  surface={};surface.a=plane;surface.b=b;surface.ready=true;
  if(trace.is_open())trace<<"CALIB "<<clockMs()<<" RESTORED\n";
 }
 void sampleSurface(bool automatic){
  if(!pairedDevices()){fitStatus=-2;return;}
  int oldStep=surface.step;
  int result=surface.capture(clockMs());
  if(result==1&&oldStep<2){
   // Carry a verified near-side boundary to the far corner on that side.
   auto point=surface.a.p[surface.a.playerAbove?oldStep:3-oldStep];
   auto u=Plane::Projection(plane).inverse(point).x/14;
   surface.inset[oldStep]=std::clamp(oldStep?1-u:u,0.,.30);
  }
  fitStatus=result<0?-3:result==0?-2:surface.ready?2:0;
  if(surface.ready)plane=surface.a;
  if(trace.is_open())trace<<"CALIB "<<clockMs()<<' '<<(automatic?"DWELL":"SPACE")<<' '<<result<<' '<<surface.step<<' '<<surface.ready<<endl;
 }
 int surfaceState(int64_t t)const{
  if(!pairedDevices())return 0;
  if(surface.step>=0)return 1;
  if(!surface.ready)return 2;
  if(surface.checked<0||t-surface.checked>230||surface.residual<0)return 3;
  return airborne(t)?5:4;
 }
 const wchar_t* surfaceLabel(int64_t t)const{
  const wchar_t* labels[]={L"单摄 · 等待双摄",L"采点中",L"未校准 · 调整琴区 → 双摄贴桌",L"已校准 · 等待配对",L"双摄贴桌 · 已配对",L"双摄 · 疑似悬空"};
  return labels[surfaceState(t)];
 }
 Plane::XY keyPosition(double x,double y)const{
  if(paper.enabled||!cameraTap()||!pairedDevices()||sim.held||editing)return {x,y};
  return surface.corrected({x,y},engine.now);
 }
 bool airborne(int64_t t)const{
  if(!cameraTap()||editing||sim.held||!pairedDevices())return false;
  if(metricOn())return heightGate&&metric.raised(engine.now,raisedLimit)&&relativeHeight()>raisedLimit;
  if(paper.enabled)return false;
  if(front&&stereo.at>=0&&t-stereo.at<100&&tracks[0].accepted&&tracks[1].accepted
     &&stereo.at>=tracks[0].stamp&&surface.ready)
   return stereo.z>.85||surface.above(t);
  return surface.above(t);
 }
 void surfaceFrame(const Engine& e,bool aux){
  if(!surface.ready&&surface.step<0)return;
  if(e.visible!=1||(front&&!tracks[aux].accepted)){
   if(front&&e.visible==1&&tracks[aux].rejects==1&&surface.step>=0)return;
   surface.miss(aux);return;
  }
  auto& palm=e.palms[e.palms[0].seen==e.now?0:1];
  auto& f=palm.tips[1];
  surface.push(aux,e.now,{f.x,f.y});
 }
 int tipState(const Engine& e,int64_t now,bool raw=false)const{
  if(front&&!raw&&e.visible==1&&!tracks[&e==&witness].accepted)return 3;
  if(now-e.now>270)return 0;
  if(e.visible!=1)return e.visible?2:1;
  auto& p=e.palms[e.palms[0].seen==e.now?0:1];
  auto& f=p.tips[1];
  return p.seen==e.now&&f.x>0&&f.x<1&&f.y>0&&f.y<1?4:3;
 }
 wstring surfaceHint()const{
  if(!pairedDevices())return L"等待两路摄像头连接";
  const wchar_t* names[]={L"左下角",L"右下角",L"右上角",L"左上角",L"中心"};
  wstring msg=wstring(names[surface.step])+L"   ·   ";
  auto now=clockMs();
  int m=tipState(engine,now),s=tipState(witness,now);
  if(fitStatus==-3)return L"两路位置不一致，请从第一个圆环重新采点";
  if(m==2||s==2)return msg+L"只保留一只手入镜";
  if(surface.moves>=3&&(m!=4||s!=4))return msg+L"请将手移回圆环，若仍不可见请调整机位后重新采点";
  if(m!=4&&s!=4)return msg+L"请在两幅画面中露出手掌和食指";
  if(m!=4)return msg+L"主摄未见指尖，请向桌面中央移动";
  if(s!=4){
   return msg+(surface.moves?L"圆环已内移，请跟随圆环，让副摄看到手":L"副摄未见指尖，请往琴区中央移动");
  }
  if(surface.main.empty()||DeskSurface::distance(surface.main.back().p,surface.goal(plane))>=.075)
   return msg+L"将食指贴桌，移到主摄的黄色圆环内";
  return msg+L"双摄已看到指尖，保持不动自动采点";
 }
 void calibrationViews(){
  using namespace studio;
  auto now=clockMs();
  int m=tipState(engine,now),s=tipState(witness,now);
  auto panel=[&](float x,float w,Camera& cam,Engine& e,Live& model,int status,bool aux){
   bool online=cam.state==2&&model.status==1;
   auto color=online&&status==4?green:online?0xffc364u:0xff8080u;
   const wchar_t* reason[]={L"画面延迟",L"未看到手",L"多只手",L"指尖出界",L"食指已识别"};
   text(x,91,wstring(aux?L"副摄   ":L"主摄   ")+cam.deviceName,16,studio::white,0,w-186);
   text(x+w,91,online?wstring(reason[status])+L"   "+to_wstring(model.fps.load())+L" FPS":L"等待连接",15,color,1);
   preview(x,116,w,H-216,cam,e);
   if(!online)text(x+w/2,H/2,L"等待相机和手部模型",16,studio::muted);
  };
  panel(34,878,camera,engine,live,m,false);
  panel(932,474,second,witness,side,s,true);
  box(34,H-84,1372,64,12,0x112135);
  int done=surface.step>=0?surface.step:surface.ready?5:0;
  for(int i=0;i<5;++i)box(56+i*34,H-55,28,6,3,i<done?green:i==surface.step?0xffc364:0x39536b);
  text(241,H-52,to_wstring(done)+L" / 5",17,studio::white,0);
  wstring msg=surface.step>=0?surfaceHint():surface.ready?L"双摄验证通过，点击右上角保存琴区":
    fitStatus>0?L"已贴合桌沿，确认后保存":fitStatus<0?L"桌沿不清晰，请移开手再试":L"选择双摄贴桌，按黄色圆环依次采点";
  text(336,H-52,msg,17,fitStatus<0||m!=4||s!=4?0xffc364:green,0,1040);
 }
 void drawSideSurface(float x,float y,float w,float h){
  studio::color(0x55efd1,.8f);
  glBegin(GL_LINE_LOOP);
  for(auto p:surface.b.p)glVertex2f(x+w*p.x,y+h*viewY(p.y,playerView));
  glEnd();
 }
 Plane plane,savedPlane;
 int fitStatus=0;
 bool editing=false;
 int corner=-1;
 float px=0,py=0,pwImage=0,phImage=0;
 wstring profile;
 void loadPlane(){
  if(camera.state!=2)return;
  wstring name=camera.deviceName;
  for(auto& c:name)if(!iswalnum(c))c=L'_';
  name=(front?L"FrontPlane_":L"DeskPlane_")+name+(mirror?L"_M":L"_N")+(turn?L"_180":L"_0")+L".txt";
  if(name==profile)return;
  profile=name;restorePending=true;surface={};savedSurface={};plane=Plane{};
  if(front){frontLocated=false;frontFit={};plane=frontSeed();}
  ifstream file(root/profile);Plane candidate;
  for(auto& a:candidate.p)if(!(file>>a.x>>a.y))return;
  int above=1;if(file>>above)candidate.playerAbove=above!=0;
  if(candidate.valid()){plane=candidate;frontLocated=front;}
 }
 bool moveCorner(LPARAM lp,bool start){
  using namespace studio;
  if(!editing||surface.step>=0||pwImage<=0||phImage<=0)return false;
  float x=GET_X_LPARAM(lp)/unit-(W-1440)*.5f-px,y=GET_Y_LPARAM(lp)/unit-py;
  if(playerView)y=phImage-y;
  if(start){
   corner=-1;
   double best=23;
   for(int i=0;i<4;i++){
    auto a=plane.p[i];double d=std::hypot(x-a.x*pwImage,y-a.y*phImage);
    if(d<best){best=d;corner=i;}
   }
  }
  if(corner<0)return false;
  auto q=plane;
  q.p[corner]={std::clamp(x/pwImage,0.f,1.f),std::clamp(y/phImage,0.f,1.f)};
  if(q.valid()){plane=q;fitStatus=0;surface={};}
  return true;
 }
 void drawPlane(float x,float y,float w,float h){
  using namespace studio;
  px=x;py=y;pwImage=w;phImage=h;
  Plane::Projection pr(plane);
  int hover=visionKey(clockMs());
  auto vertex=[&](double u,double v){
   auto a=plane.keyPoint(pr,u,v);glVertex2f(x+w*a.x,y+h*viewY(a.y,playerView));
  };
  auto tile=[&](int note,double l,double r,double bottom,bool black){
   int k=engine.base+note;
   bool down=sent[k],lit=hover==k;
   Color ink=down?green:lit?0xffbd46:black?0x071322:studio::white;
   auto quad=[&](unsigned mode){
    glBegin(mode);vertex(l,0);vertex(r,0);vertex(r,bottom);vertex(l,bottom);glEnd();
   };
   color(ink,down||lit?.85f:black?.69f:.19f);quad(GL_QUADS);
   if(guide.target()==k&&!lit&&!down){color(0xa382ff,.76f);quad(GL_QUADS);}
   color(black?0x233348:0xffefda,editing?.85f:.52f);quad(GL_LINE_LOOP);
   if(editing&&w>525){
    auto a=plane.keyPoint(pr,(l+r)*.5,black?.31:.79);
    text(x+w*a.x,y+h*viewY(a.y,playerView),wide(pitch(k)),13,black?studio::white:ground);
   }
  };
  for(int i=0;i<14;i++)tile(desk::white[i],i,i+1,1,false);
  for(int i=1;i<14;i++)if(hasBlack(i))tile(desk::white[i]-1,i-Plane::half,i+Plane::half,Plane::depth,true);
  if(editing&&surface.step>=0){
   auto goal=surface.goal(plane);
   float gx=x+w*goal.x,gy=y+h*viewY(goal.y,playerView);
   box(gx-18,gy-18,36,36,18,0xffc364);
   box(gx-14,gy-14,28,28,14,ground);
   text(gx,gy,to_wstring(surface.step+1),16,studio::white);
   for(int i=0;i<surface.step;i++){
    auto a=surface.a.p[surface.a.playerAbove?i:3-i];
    box(x+w*a.x-8,y+h*viewY(a.y,playerView)-8,16,16,8,green);
   }
   return;
  }
  if(editing)for(auto a:plane.p){
   float cx=x+w*a.x,cy=y+h*viewY(a.y,playerView);
   box(cx-11,cy-11,22,22,11,ground);box(cx-8,cy-8,16,16,8,green);
  }
 }
