 bool playerView=true;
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
   key+="_"+to_string(c->w)+"x"+to_string(c->h);
   for(auto ch:c->deviceName)key+="."+to_string(unsigned(ch));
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
  int result=surface.capture(clockMs());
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
  if(!cameraTap()||!pairedDevices()||sim.held||editing)return {x,y};
  return surface.corrected({x,y},engine.now);
 }
 bool airborne(int64_t t)const{
  return cameraTap()&&!editing&&!sim.held&&dual&&second.state==2&&side.status==1&&surface.above(t);
 }
 void surfaceFrame(const Engine& e,bool aux){
  if(!surface.ready&&surface.step<0)return;
  if(e.visible!=1){surface.flush();return;}
  auto& palm=e.palms[e.palms[0].seen==e.now?0:1];
  auto& f=palm.tips[1];
  surface.push(aux,e.now,{f.x,f.y});
 }
 wstring surfaceHint()const{
  if(!dual||second.state!=2||side.status!=1)return L"请等待两路摄像头就绪";
  const wchar_t* names[]={L"左下角",L"右下角",L"右上角",L"左上角",L"中心"};
  wstring prefix=fitStatus==-3?L"校验未通过，重新采点 · ":fitStatus==-2?L"双摄未稳定 · ":L"";
  return prefix+to_wstring(surface.step+1)+L"/5  食指贴桌放在期望琴区的"+names[surface.step]+L"，对准圆环停稳自动采点 · 也可按空格";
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
  name=L"DeskPlane_"+name+(mirror?L"_M":L"_N")+(turn?L"_180":L"_0")+L".txt";
  if(name==profile)return;
  profile=name;restorePending=true;surface={};savedSurface={};plane=Plane{};
  ifstream file(root/profile);Plane candidate;
  for(auto& a:candidate.p)if(!(file>>a.x>>a.y))return;
  int above=1;if(file>>above)candidate.playerAbove=above!=0;
  if(candidate.valid())plane=candidate;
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
   auto goal=surface.step==4?pr.project(7,.5):plane.p[surface.corner()];
   float gx=x+w*goal.x,gy=y+h*viewY(goal.y,playerView);
   box(gx-18,gy-18,36,36,18,0xffc364);
   box(gx-14,gy-14,28,28,14,ground);
   text(gx,gy,to_wstring(surface.step+1),16,studio::white);
   for(int i=0;i<surface.step;i++){
    auto a=surface.a.p[surface.a.playerAbove?i:3-i];
    box(x+w*a.x-8,y+h*viewY(a.y,playerView)-8,16,16,8,green);
   }
   if(!surface.main.empty()&&clockMs()-surface.main.back().t<180){
    auto a=surface.main.back().p;
    box(x+w*a.x-7,y+h*viewY(a.y,playerView)-7,14,14,7,0xffbd46);
   }
   return;
  }
  if(editing)for(auto a:plane.p){
   float cx=x+w*a.x,cy=y+h*viewY(a.y,playerView);
   box(cx-11,cy-11,22,22,11,ground);box(cx-8,cy-8,16,16,8,green);
  }
 }
