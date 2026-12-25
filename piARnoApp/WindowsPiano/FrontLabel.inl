 // A label uses the exact inference frame. Pixels never leave process memory.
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
  clear();annotate=view;labelEnd=clockMs()+4000;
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
  float u=mirror!=turn?1.f:0.f,v=turn?1.f:0.f;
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
