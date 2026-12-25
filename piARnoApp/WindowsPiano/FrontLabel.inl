 // A label uses the exact inference frame. Pixels never leave process memory.
 struct ReviewFrame {
  FrontTrack track;
  int view,w,h;
  bool flipX,flipY;
  vector<BYTE> image;
 };
 deque<ReviewFrame> reviews;
 bool labelX=false,labelY=false;
 int64_t lastReview[2]{},updatedUntil=0,nextModel=0;
 void refreshPosition(bool initial){
  auto t=clockMs();
  if(!initial&&(t<nextModel||annotate>=0||editing||guide.visible()||sim.held||port.gate.down>=0))return;
  nextModel=t+1000;
  FrontTrack::Features values{};
  ifstream in(root/"DeskHands"/"position.txt");
  bool ok=true;
  for(auto& v:values)if(!(in>>v)||!std::isfinite(v)||abs(v)>100)ok=false;
  string extra;
  if(in>>extra)ok=false;
  if(initial&&trace.is_open())trace<<"POSITION_MODEL "<<ok<<endl;
  if(!ok||values==posModel)return;
  posModel=values;
  if(!initial)updatedUntil=t+4500;
  if(trace.is_open()){
   trace<<"MODEL_APPLIED "<<t;
   for(double v:values)trace<<' '<<v;
   trace<<endl;
  }
 }
 void candidate(const FrontTrack& track,int view,int64_t t){
  if(annotate>=0||t-lastReview[view]<1800)return;
  if(track.accepted&&track.features[3]<.45&&track.quality>.65)return;
  auto& src=view?side:live;
  ReviewFrame item{track,view,0,0,mirror!=turn,turn,{}};
  {
   lock_guard<mutex> guard(src.gate);
   if(src.snapshotAt!=t||src.snapshot.empty()||src.snapshot.size()!=size_t(src.sw)*src.sh*4)return;
   item.w=src.sw;item.h=src.sh;item.image.swap(src.snapshot);
  }
  lastReview[view]=t;
  int n=0;
  for(auto& r:reviews)n+=r.view==view;
  if(n>=3)reviews.erase(find_if(reviews.begin(),reviews.end(),[&](const auto& r){return r.view==view;}));
  reviews.push_back(std::move(item));
  if(trace.is_open())trace<<"TIP_CANDIDATE "<<t<<' '<<view<<' '<<track.quality<<' '<<track.features[3]<<endl;
 }
 void reviewNext(){
  if(!front||editing||guide.visible()||sim.held||annotate>=0||reviews.empty())return;
  clear();
  auto& row=reviews.front();
  annotate=row.view;labelX=row.flipX;labelY=row.flipY;
  frozen.swap(row.image);fw=row.w;fh=row.h;labelTrack=row.track;
  labelSize=std::max(.045,hypot(labelTrack.palm[1].x-labelTrack.palm[4].x,(labelTrack.palm[1].y-labelTrack.palm[4].y)*fh/fw));
  reviews.pop_front();
 }
 int annotate=-1;
 int64_t labelEnd=0;
 vector<BYTE> frozen;
 int fw=0,fh=0;
 float fx=0,fy=0,fwView=0,fhView=0;
 double labelSize=1;
 FrontTrack labelTrack;
 GLuint labelTex=0;
 void requestLabel(int view){
  if(!front||editing||guide.visible()||sim.held||annotate>=0)return;
  auto& src=view?side:live;
  if(src.status!=1)return;
  clear();labelX=mirror!=turn;labelY=turn;annotate=view;labelEnd=clockMs()+4000;
  src.capture=true;
 }
 void cancelLabel(){
  if(annotate<0)return;
  auto& src=annotate?side:live;
  src.capture=false;
  {lock_guard<mutex> guard(src.gate);src.snapshot.clear();}
  frozen.clear();annotate=-1;fwView=0;clear();
 }
 void drawLabel(){
  using namespace studio;
  float k=min(1372.f/fw,(H-122)/fh);
  fwView=k*fw;fhView=k*fh;fx=(1440-fwView)/2;fy=78;
  text(720,32,annotate?L"副摄标注   ·   点击食指最末端同步到 GEIST，Esc 放弃":L"主摄标注   ·   点击食指最末端同步到 GEIST，Esc 放弃",19,studio::white);
  if(!labelTex)glGenTextures(1,&labelTex);
  glBindTexture(GL_TEXTURE_2D,labelTex);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
  glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,fw,fh,0,0x80E1,GL_UNSIGNED_BYTE,frozen.data());
  float u=labelX?1.f:0.f,v=labelY?1.f:0.f;
  glEnable(GL_TEXTURE_2D);color(studio::white);glBegin(GL_QUADS);
  glTexCoord2f(u,v);glVertex2f(fx,fy);glTexCoord2f(1-u,v);glVertex2f(fx+fwView,fy);
  glTexCoord2f(1-u,1-v);glVertex2f(fx+fwView,fy+fhView);glTexCoord2f(u,1-v);glVertex2f(fx,fy+fhView);
  glEnd();glDisable(GL_TEXTURE_2D);
  text(720,H-22,L"只发送定位特征和偏差   ·   指尖被遮挡时请放弃本帧",15,studio::muted);
 }
 void labelClick(LPARAM lp){
  using namespace studio;
  if(!fwView||frozen.empty())return;
  double x=(GET_X_LPARAM(lp)/unit-(W-1440)*.5f-fx)/fwView,y=(GET_Y_LPARAM(lp)/unit-fy)/fhView;
  if(x<0||y<0||x>1||y>1)return;
  auto base=root/"DeskHands"/("tip-"+to_string(GetCurrentProcessId())+"-"+to_string(clockMs()));
  auto tmp=base;tmp+=L".tmp";base+=L".label";
  double err=hypot(x-labelTrack.raw.x,(y-labelTrack.raw.y)*fh/fw)/labelSize;
  ofstream file(tmp);file<<annotate<<' '<<err;
  for(double v:labelTrack.features)file<<' '<<v;
  file.close();
  if(!file||!MoveFileExW(tmp.c_str(),base.c_str(),MOVEFILE_WRITE_THROUGH)){
   MessageBoxW(host,L"无法保存定位标注",L"piARno",MB_OK);return;
  }
  if(trace.is_open())trace<<"TIPLABEL "<<clockMs()<<' '<<annotate<<' '<<err<<' '<<x<<' '<<y<<endl;
  cancelLabel();
 }
