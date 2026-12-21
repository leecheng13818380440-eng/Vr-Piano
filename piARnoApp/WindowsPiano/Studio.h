#pragma once
#include <map>
#include <windowsx.h>
namespace studio {
using Color=unsigned;
constexpr Color white=0xf0f6ff,muted=0x9eb5cf,green=0x59efd0,panel=0x192c44,ground=0x091425;
float W,H,unit,ratio;
struct Hit {int id;float x,y,w,h;};
vector<Hit> buttons;
int hovered=0,pressed=0;
float fraction=0;
void color(Color c,float a=1){glColor4ub(c>>16,c>>8,c,BYTE(255*a));}
void box(float x,float y,float w,float h,float radius,Color c,float alpha=1){
 color(c,alpha);glBegin(GL_TRIANGLE_FAN);
 for(int k=0;k<4;k++)for(int j=0;j<=8;j++){
  float a=(k+j/8.f)*1.57079633f;
  glVertex2f(x+(k==0||k==3?w-radius:radius)+radius*cosf(a),y+(k<2?h-radius:radius)+radius*sinf(a));
 }
 glEnd();
}
struct Texture{GLuint id;int w,h;};
map<pair<int,wstring>,Texture> cache;
void text(float x,float y,const wstring& s,float size,Color c=white,float align=.5f,float limit=2000,float opacity=1){
 if(s.empty())return;
 int px=max(18,int(size*unit*1.6f));
 if(cache.size()>400){for(auto& e:cache)glDeleteTextures(1,&e.second.id);cache.clear();}
 auto& tx=cache[{px,s}];
 if(!tx.id){
  HDC mem=CreateCompatibleDC(nullptr);
  HFONT font=CreateFontW(-px,0,0,0,600,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Microsoft YaHei UI");
  auto old=SelectObject(mem,font);SIZE sz{};GetTextExtentPoint32W(mem,s.c_str(),int(s.size()),&sz);
  BITMAPINFO bi{};auto& b=bi.bmiHeader;b.biSize=sizeof b;b.biWidth=tx.w=sz.cx+4;b.biHeight=-(tx.h=sz.cy+4);b.biPlanes=1;b.biBitCount=32;
  void* ptr=nullptr;auto bitmap=CreateDIBSection(mem,&bi,DIB_RGB_COLORS,&ptr,nullptr,0);
  auto prev=SelectObject(mem,bitmap);PatBlt(mem,0,0,tx.w,tx.h,BLACKNESS);SetBkMode(mem,TRANSPARENT);SetTextColor(mem,RGB(255,255,255));
  TextOutW(mem,2,2,s.c_str(),int(s.size()));GdiFlush();
  vector<BYTE> alpha(tx.w*tx.h);for(size_t i=0;i<alpha.size();i++)alpha[i]=((BYTE*)ptr)[4*i+1];
  glGenTextures(1,&tx.id);glBindTexture(GL_TEXTURE_2D,tx.id);glPixelStorei(GL_UNPACK_ALIGNMENT,1);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
  glTexImage2D(GL_TEXTURE_2D,0,GL_ALPHA,tx.w,tx.h,0,GL_ALPHA,GL_UNSIGNED_BYTE,alpha.data());
  SelectObject(mem,prev);SelectObject(mem,old);DeleteObject(bitmap);DeleteObject(font);DeleteDC(mem);
 }
 float f=min(size/px,limit/tx.w),w=tx.w*f,h=tx.h*f;x-=align*w;y-=h/2;
 glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,tx.id);color(c,opacity);glBegin(GL_QUADS);
 glTexCoord2f(0,0);glVertex2f(x,y);glTexCoord2f(1,0);glVertex2f(x+w,y);
 glTexCoord2f(1,1);glVertex2f(x+w,y+h);glTexCoord2f(0,1);glVertex2f(x,y+h);
 glEnd();glDisable(GL_TEXTURE_2D);
}
void button(int id,float x,float y,float w,wstring s,bool active=false,bool primary=false){
 buttons.push_back({id,x,y-17,w,34});
 if(id==pressed)y+=1;
 if(primary||active||hovered==id||id==1)
  box(x,y-16,w,32,8,primary?(hovered==id?0x9affea:green):hovered==id?0x243951:active?0x14383c:panel);
 text(x+w/2,y,s,14,primary?ground:active?green:hovered==id?white:0xbdd0e3,.5,w-8);
}
wstring timer(double sec){
 int t=int(sec);return to_wstring(t/60)+L":"+(t%60<10?L"0":L"")+to_wstring(t%60);
}
void ortho(){
 glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,W,H,0,-1,1);glMatrixMode(GL_MODELVIEW);glLoadIdentity();
}
void tab(int id,float x,float y,float w,wstring title,bool active){
 buttons.push_back({id,x,y-19,w,38});
 if(active||hovered==id)box(x,y-16,w,32,8,active?0x254460:0x1a324c);
 text(x+w/2,y,title,14,active?white:muted);
}
constexpr float opacityX=266,opacityWidth=112;
bool isSlider(int id){return id==27||(id>=22&&id<=24);}
void adjustSlider(int id,LPARAM l){
 int& value=id==27?waterfallTilt:id==22?opacity.hand(!follow):id==23?opacity.tip:opacity.key;
 value=std::clamp(int(lround((GET_X_LPARAM(l)/unit-opacityX)*100/opacityWidth)),0,100);
}
void displaySlider(int id,float y,int value,Color tint){
 bool on=id==27||id==24||ghostMode()!=Ghost::Off;
 if(on)buttons.push_back({id,opacityX-9,y-10,opacityWidth+18,20});
 else tint=0x43576c;
 text(opacityX-13,y,id==27?L"倾斜":id==22?L"手掌":id==23?L"指尖":L"琴键",14,on?white:muted,1);
 float w=opacityWidth*value/100;
 box(opacityX,y-2,opacityWidth,4,2,0x354861);
 if(w>0)box(opacityX,y-2,w,4,min(2.f,w/2),tint);
 float r=on&&(hovered==id||pressed==id)?7:5;
 box(opacityX+w-r,y-r,2*r,2*r,r,tint);
 text(opacityX+opacityWidth+12,y,to_wstring(value)+L"%",13,on?tint:muted,0);
}
bool settings=false;
int blackCount(const Prompt& p){
 int n=0;
 for(int k=21;k<=108;k++)if(p.keys[k]&&sharp(k))++n;
 return n;
}
void controls(){
 ortho();buttons.clear();
 auto& c=song->clip;auto& j=song->judge;
 box(0,0,W,56,0,ground);box(0,55,W,1,0,0x203348);
 for(int a=0;a<5;a++){float len[]={9,17,26,17,9};box(22+a*5,28-len[a]/2,3,len[a],1.5f,green);}
 text(54,27,L"piARno",20,white,0);
 button(1,148,28,248,menu[selection].title+L"   ﹀");
 box(W/2-86,10,172,36,9,0x101f32);
 tab(20,W/2-84,28,82,L"示范",!follow);tab(21,W/2+2,28,82,L"跟练",follow);
 if(follow)button(14,406,28,72,level==Difficulty::Beginner?L"入门":level==Difficulty::Normal?L"普通":L"严格");
 button(28,489,28,108,L"技巧训练",courseStep>=0);
 if(!song->imported.notes.empty()){
  text(837,18,song->matched?L"真人动作适配  "+to_wstring(song->matched)+L" 段":L"模拟动作",12,green,0,147);
  text(837,37,song->imported.shifted?L"移八度 "+to_wstring(song->imported.shifted)+L" 音":L"自动分手 · 可修改",12,muted,0,147);
  button(31,987,28,99,L"改指法",true);
 }else if(courseStep>=0){
  auto& step=course::route[courseStep];
  text(837,18,course::range(step.unit),12,green,0,138);
  text(837,37,course::units[step.unit].goal,12,white,0,138);
  if(courseStep+1<int(course::route.size()))button(29,987,28,91,L"下一课",false,follow&&j.done());
 }
 if(camera.state==3)button(19,W-339,28,90,L"重新定位");
 box(W-221,25,6,6,3,midi?green:0xffbc63);
 button(10,W-212,28,92,midi?(hovered==10?L"重连 MIDI":L"MIDI 已连接"):L"MIDI 重连");
 button(15,W-116,28,96,camera.state==3?L"关闭对拍":camera.state==4?L"重试相机":camera.state?L"取消对拍":L"正面对拍",camera.state==3);
 float y=H-27;
 box(0,H-108,W,108,0,ground);
 double t=scrub?fraction*(c.frames.size()-1):c.cursor;
 float a=88,b=W-88,v=a+(b-a)*float(t/(c.frames.size()-1));
 box(a,H-62,b-a,5,2,0x30435e);if(v-a>=4)box(a,H-62,v-a,5,2,green);
 if(follow&&segment.a>=0){
  auto marker=[&](int n){return a+(b-a)*j.onset(n)/(c.frames.size()-1);};
  float left=marker(segment.a),right=segment.active()?marker(segment.b):v;
  float width=abs(right-left);
  if(width>1)box(min(left,right),H-64,width,9,2,0x50bdcf);
  box(left-2,H-71,4,23,2,0xffc56b);
  if(segment.active())box(right-2,H-71,4,23,2,0xffc56b);
 }
 box(v-6,H-65.5f,12,12,6,white);buttons.push_back({12,a-8,H-74,b-a+16,28});
 text(44,H-60,timer(t/c.fps),15);text(W-44,H-60,timer((c.frames.size()-1)/c.fps),15,muted);
 button(4,16,y,68,song->part==0?L"双手":song->part==1?L"左手":L"右手",song->part!=0);
 button(8,92,y,76,sheet?L"瀑布流":L"五线谱",sheet);
 button(25,174,y,88,L"显示设置",settings);
 button(30,270,y,follow?177:209,L"拖入或导入 MIDI");
 button(7,follow?461:544,y,70,L"从头");
 if(follow){
  button(16,542,y,94,L"上一组");
  button(17,804,y,94,L"下一组");
  button(18,912,y,105,segment.active()?L"取消循环":segment.a>=0?L"设终点 B":L"区间循环",segment.a>=0);
 }else button(11,820,y,80,L"下一首");
 button(2,650,y,140,c.paused?(follow?L"开始跟练":L"播放示范"):L"暂停",false,true);
 button(32,1035,y,116,L"十指桌面琴",true);
 text(W-188,y,L"速度",13,muted);button(5,W-158,y,38,L"−");text(W-90,y,to_wstring(speed)+L"%",15);button(6,W-60,y,38,L"+");
 wstring msg;
 if(follow){
  msg=L"第 "+to_wstring(min(j.completed()+1,j.count()))+L" / "+to_wstring(j.count())+L" 组";
  if(c.paused||j.done())msg+=L"    错键 "+to_wstring(j.review.wrong)+L"    "+wide(j.review.score());
  if(j.done())msg+=L"     已完成";
  else{
   auto p=prompt(0);p.keys=j.missing();wstring notes[2];
   for(int k=28;k<=100;k++)if(p.keys[k]){
    auto& line=notes[p.side[k]];
    if(!line.empty())line+=L" + ";
    line+=wide(pitch(k));
   }
   wstring verb=j.retryChord()?L"松手重弹":!j.waiting(c.cursor)?L"准备":p.keys.count()>1?L"同时按":L"请按";
   if(!c.paused&&!j.retryChord()&&j.waiting(c.cursor)&&j.target().count()>1&&level==Difficulty::Beginner)
    verb=p.keys==j.target()?L"可逐个按":L"还差 "+to_wstring(p.keys.count())+L" 音";
   if(c.paused)verb=L"已暂停";
   text(W/2,H-88,verb,14,white,.5f,100);
   if(!notes[0].empty())text(W/2-62,H-88,L"左手   "+notes[0],16,0xff83b2,1,265);
   if(!notes[1].empty())text(W/2+62,H-88,L"右手   "+notes[1],16,0x60ceff,0,265);
   wstring hint;
   if(segment.active())hint=L"循环 "+to_wstring(segment.a+1)+L" – "+to_wstring(segment.b+1)+L" 组    第 "+to_wstring(segment.round)+L" 遍";
   else if(segment.a>=0)hint=L"起点 "+to_wstring(segment.a+1)+L" 组    选好终点再按 L";

   else if(j.wrong>=0)hint=L"错键  "+wide(pitch(j.wrong));
   if(camera.state==0||camera.state==3)text(W-24,H-88,hint,14,segment.a>=0?green:muted,1,324);
  }
 }else msg=song->mesh?L"真人示范":L"模拟示范";
 text(24,H-88,msg,13,muted,0,350);
 if(camera.state==4)text(W-24,H-88,L"相机未连接，当前使用虚拟琴键",13,0xffc478,1);
 else if(camera.state==1||camera.state==2)text(W-24,H-88,L"定位中，请露出黑键和白键前沿",13,muted,1);
 else if(!follow){
  text(W/2-54,H-88,L"●  左手",14,0xff83b2);text(W/2+54,H-88,L"●  右手",14,0x60ceff);
 }
 if(settings){
  box(169,H-242,276,170,12,0x293f56);
  box(170,H-241,274,168,11,0x101f32);
  button(9,179,H-217,117,ghostMode()==Ghost::Full?L"幽灵手 · 开":L"幽灵手 · 关",ghostMode()!=Ghost::Off);
  if(follow)button(13,300,H-217,92,focusMode?L"精简提示":L"完整提示",focusMode);
  button(26,402,H-217,32,L"×");
  displaySlider(27,H-181,waterfallTilt,green);
  displaySlider(22,H-153,opacity.hand(!follow),green);
  displaySlider(23,H-125,opacity.tip,0x75d6ff);
  displaySlider(24,H-97,opacity.key,0xffc46b);
 }
}
int hit(LPARAM l){
 float x=GET_X_LPARAM(l)/unit,y=GET_Y_LPARAM(l)/unit;
 for(auto& b:buttons)if(x>=b.x&&x<=b.x+b.w&&y>=b.y&&y<=b.y+b.h)return b.id;
 return 0;
}
void pick(HWND win,bool training){
 if(training){
  HMENU books=CreatePopupMenu();
  for(int op:{599,849,299}){
   HMENU book=CreatePopupMenu();
   for(int u=0;u<int(size(course::units));u++){
    auto& unit=course::units[u];if(unit.op!=op)continue;
    HMENU list=CreatePopupMenu();
    bool started=false;
    for(int i=0;i<int(course::route.size());i++){
     auto& step=course::route[i];if(step.unit!=u)continue;
     auto& row=menu[step.index];
     if(row.id>=5000&&!started){AppendMenuW(list,MF_SEPARATOR,0,nullptr);started=true;}
     AppendMenuW(list,MF_STRING|(i==courseStep?MF_CHECKED:0),10000+i,row.title.c_str());
    }
    wstring label=course::range(u)+L"    "+unit.goal;
    AppendMenuW(book,MF_POPUP,UINT_PTR(list),label.c_str());
   }
   AppendMenuW(books,MF_POPUP,UINT_PTR(book),op==599?L"01   车尔尼 599    基础入门":op==849?L"02   车尔尼 849    流畅训练":L"03   车尔尼 299    快速技巧");
  }
  POINT p{LONG(489*unit),LONG(48*unit)};ClientToScreen(win,&p);
  int command=TrackPopupMenu(books,TPM_RETURNCMD,p.x,p.y,0,win,nullptr);
  DestroyMenu(books);
  if(command)SendMessage(win,WM_COMMAND,command,0);
  return;
 }
 HMENU main=CreatePopupMenu();
 if(!imports::library.empty()){
  HMENU sub=CreatePopupMenu();
  for(int i=0;i<int(menu.size());i++)if(menu[i].id>=6000)
   AppendMenuW(sub,MF_STRING|(i==selection?MF_CHECKED:0),i+1,menu[i].title.c_str());
  AppendMenuW(main,MF_POPUP,UINT_PTR(sub),L"我导入的 MIDI");
 }
 for(int category:{0,1000,2000,3000}){
  HMENU sub=CreatePopupMenu();
  for(int i=0;i<int(menu.size());i++)if(menu[i].id/1000==category/1000||(category==0&&menu[i].id>=4000&&menu[i].id<5000))
   AppendMenuW(sub,MF_STRING|(i==selection?MF_CHECKED:0),i+1,menu[i].title.c_str());
  AppendMenuW(main,MF_POPUP,UINT_PTR(sub),category==0?L"曲目":category==1000?L"真人课":category==2000?L"基础":L"双手");
 }
 POINT p{LONG(148*unit),LONG(46*unit)};ClientToScreen(win,&p);
 int ix=TrackPopupMenu(main,TPM_RETURNCMD,p.x,p.y,0,win,nullptr);DestroyMenu(main);
 if(ix)SendMessage(win,WM_COMMAND,100+ix,0);
}
}
