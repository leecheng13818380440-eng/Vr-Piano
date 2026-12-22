 Plane plane,savedPlane;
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
  profile=name;plane=Plane{};
  ifstream file(root/profile);Plane candidate;
  for(auto& a:candidate.p)if(!(file>>a.x>>a.y))return;
  if(candidate.valid())plane=candidate;
 }
 bool moveCorner(LPARAM lp,bool start){
  using namespace studio;
  if(!editing||pwImage<=0||phImage<=0)return false;
  float x=GET_X_LPARAM(lp)/unit-(W-1440)*.5f-px,y=GET_Y_LPARAM(lp)/unit-py;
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
  if(q.valid())plane=q;
  return true;
 }
 void drawPlane(float x,float y,float w,float h){
  using namespace studio;
  px=x;py=y;pwImage=w;phImage=h;
  Plane::Projection pr(plane);
  int hover=visionKey(clockMs());
  auto vertex=[&](double u,double v){
   auto a=pr.project(u,v);glVertex2f(x+w*a.x,y+h*a.y);
  };
  auto tile=[&](int note,double l,double r,double bottom,bool black){
   int k=engine.base+note;
   bool down=sent[k],lit=hover==k;
   Color ink=down?green:lit?0xffbd46:black?0x071322:studio::white;
   auto quad=[&](unsigned mode){
    glBegin(mode);vertex(l,0);vertex(r,0);vertex(r,bottom);vertex(l,bottom);glEnd();
   };
   color(ink,down||lit?.85f:black?.87f:.27f);quad(GL_QUADS);
   color(black?0x8daabd:studio::white,.8f);quad(GL_LINE_LOOP);
   if(editing&&w>525){
    auto a=pr.project((l+r)*.5,black?.31:.79);
    text(x+w*a.x,y+h*a.y,wide(pitch(k)),13,black?studio::white:ground);
   }
  };
  for(int i=0;i<14;i++)tile(desk::white[i],i,i+1,1,false);
  for(int i=1;i<14;i++)if(hasBlack(i))tile(desk::white[i]-1,i-Plane::half,i+Plane::half,Plane::depth,true);
  if(editing)for(auto a:plane.p){
   float cx=x+w*a.x,cy=y+h*a.y;
   box(cx-11,cy-11,22,22,11,ground);box(cx-8,cy-8,16,16,8,green);
  }
 }
