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
 buttons.push_back({id,x,y-20,w,40});
 if(id==pressed)y+=2;
 box(x,y-20,w,40,11,primary?(hovered==id?0x9affea:green):hovered==id?0x304969:active?0x194449:panel);
 text(x+w/2,y,s,16,primary?ground:active?green:white,.5,w-10);
}
wstring timer(double sec){
 int t=int(sec);return to_wstring(t/60)+L":"+(t%60<10?L"0":L"")+to_wstring(t%60);
}
void ortho(){
 glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,W,H,0,-1,1);glMatrixMode(GL_MODELVIEW);glLoadIdentity();
}
void tab(int id,float x,float y,float w,wstring title,bool active){
 buttons.push_back({id,x,y-19,w,38});
 if(active||hovered==id)box(x,y-18,w,36,9,active?0x254460:0x1a324c);
 text(x+w/2,y,title,16,active?white:muted);
}
constexpr float opacityX=266,opacityWidth=112;
void adjustOpacity(int id,LPARAM l){
 int& value=id==22?opacity.hand(!follow):id==23?opacity.tip:opacity.key;
 value=std::clamp(int(lround((GET_X_LPARAM(l)/unit-opacityX)*100/opacityWidth)),0,100);
}
void opacitySlider(int id,float y,int value,Color tint){
 bool on=id==24||ghostMode()!=Ghost::Off;
 if(on)buttons.push_back({id,opacityX-9,y-10,opacityWidth+18,20});
 else tint=0x43576c;
 text(opacityX-13,y,id==22?L"手掌":id==23?L"指尖":L"琴键",14,on?white:muted,1);
 float w=opacityWidth*value/100;
 box(opacityX,y-2,opacityWidth,4,2,0x354861);
 if(w>0)box(opacityX,y-2,w,4,min(2.f,w/2),tint);
 float r=on&&(hovered==id||pressed==id)?7:5;
 box(opacityX+w-r,y-r,2*r,2*r,r,tint);
 text(opacityX+opacityWidth+12,y,to_wstring(value)+L"%",13,on?tint:muted,0);
}
Color pitchColor(int k){
 auto c=registerInk(k);
 return unsigned(c[0])<<16|unsigned(c[1])<<8|c[2];
}
int blackCount(const Prompt& p){
 int n=0;
 for(int k=21;k<=108;k++)if(p.keys[k]&&sharp(k))++n;
 return n;
}
void pitchStrip(const Prompt& p,bool legato){
 box(0,76,W,60,0,0x0c1b2e);
 text(24,105,L"低音",14,muted,0);
 for(int n=0;n<6;n++){
  int k=36+n*12;
  float x=72+n*47.f;
  box(x,92,45,6,2,pitchColor(k));
  text(x+22,114,wide(pitch(k)),13,k==60?white:muted);
 }
 text(365,105,L"高音",14,muted,0);
 box(425,88,1,36,0,0x29415a);
 const int count=int(p.keys.count()),black=blackCount(p);
 text(451,94,count>1?L"下一组 · 和弦":legato?L"下一音 · 连奏":L"下一音",14,muted,0);
 text(451,117,count?to_wstring(count-black)+L" 白   "+to_wstring(black)+L" 黑":L"—",16,white,0);
 if(count){
  float w=min(112.f,570.f/count);
  int index=0;
  for(int k=21;k<=108;k++)if(p.keys[k]){
   float x=597+index++*w;
   Color hue=pitchColor(k);
   box(x,84,w-2,44,5,hue);
   if(sharp(k))box(x+3,87,w-8,38,3,0x071221);
   Color label=sharp(k)?white:0x04111f;
   text(x+w/2-1,98,wide(pitch(k)),16,label,.5f,w-6);
   wstring finger=p.side[k]?L"右":L"左";
   if(p.fingers[k])finger+=to_wstring(p.fingers[k]);
   text(x+w/2-1,117,finger,13,label,.5f,w-6);
  }
 }
 box(1192,88,1,36,0,0x29415a);
 box(1220,88,18,14,3,white);
 text(1250,95,L"白键",14,white,0);
 box(1325,88,18,14,3,white);box(1327,90,14,10,2,ground);
 text(1355,95,L"黑键",14,white,0);
 text(1220,118,L"横线同弹    曲线连奏",13,muted,0);
}
void controls(const Prompt& preview){
 ortho();buttons.clear();
 auto& c=song->clip;auto& j=song->judge;
 box(0,0,W,76,0,ground);box(0,75,W,1,0,0x233952);
 for(int a=0;a<5;a++){float len[]={16,28,36,22,12};box(24+a*6,38-len[a]/2,4,len[a],2,green);}
 pitchStrip(preview,preview.keys.any()&&connected(upcomingIndex()));
 text(65,37,L"piARno",24,white,0);
 button(1,182,38,276,menu[selection].title+L"   ▾");
 box(W/2-98,16,196,44,13,0x101f32);
 tab(20,W/2-94,38,92,L"示范",!follow);tab(21,W/2+2,38,92,L"跟练",follow);
 if(follow&&!sheet)button(13,W/2+112,38,106,focusMode?L"精简提示":L"完整提示");
 if(follow)button(14,W/2-218,38,106,level==Difficulty::Beginner?L"入门  ↻":level==Difficulty::Normal?L"普通  ↻":L"严格  ↻");
 if(camera.state==3)button(19,W-484,38,110,L"重新定位");
 if(midi){
  buttons.push_back({10,W-298,18,138,40});
  box(W-284,34,8,8,4,green);wstring status=hovered==10?L"点击重连 MIDI":lastInput<0?L"MIDI 已连接":L"MIDI "+wide(pitch(lastInput))+L" · "+to_wstring(attacksReceived);
  text(W-267,38,status,14,hovered==10?white:muted,0,116);
 }else button(10,W-298,38,132,L"MIDI 重连");
 button(15,W-156,38,132,camera.state==3?L"关闭对拍":camera.state==4?L"重试相机":camera.state?L"取消对拍":L"正面对拍",camera.state==3);
 float y=H-45;
 box(0,H-112,W,112,0,ground);
 double t=scrub?fraction*(c.frames.size()-1):c.cursor;
 float a=88,b=W-88,v=a+(b-a)*float(t/(c.frames.size()-1));
 box(a,H-92,b-a,5,2,0x30435e);if(v-a>=4)box(a,H-92,v-a,5,2,green);
 if(follow&&segment.a>=0){
  auto marker=[&](int n){return a+(b-a)*j.onset(n)/(c.frames.size()-1);};
  float left=marker(segment.a),right=segment.active()?marker(segment.b):v;
  float width=abs(right-left);
  if(width>1)box(min(left,right),H-94,width,9,2,0x50bdcf);
  box(left-2,H-101,4,23,2,0xffc56b);
  if(segment.active())box(right-2,H-101,4,23,2,0xffc56b);
 }
 box(v-6,H-95.5f,12,12,6,white);buttons.push_back({12,a-8,H-104,b-a+16,28});
 text(44,H-90,timer(t/c.fps),15);text(W-44,H-90,timer((c.frames.size()-1)/c.fps),15,muted);
 button(4,20,y,74,song->part==0?L"双手":song->part==1?L"左手":L"右手");
 button(9,102,y,112,ghostMode()==Ghost::Light?L"上方示范 · 轻":ghostMode()==Ghost::Full?L"上方示范 · 全":L"上方示范 · 关",ghostMode()!=Ghost::Off);
 opacitySlider(22,y-21,opacity.hand(!follow),green);
 opacitySlider(23,y,opacity.tip,0x75d6ff);
 opacitySlider(24,y+21,opacity.key,0xffc46b);
 button(8,441,y,84,sheet?L"瀑布流":L"五线谱",sheet);
 if(follow){
  button(7,919,y,70,L"从头");
  button(16,W/2-182,y,94,L"上一组");
  button(17,W/2+88,y,94,L"下一组");
  button(18,998,y,120,segment.active()?L"取消循环":segment.a>=0?L"设终点 B":L"区间循环",segment.a>=0);
 }else{
  button(7,W/2-166,y,80,L"从头");
  button(11,W/2+86,y,80,L"下一首");
 }
 button(2,W/2-75,y,150,c.paused?(follow?L"开始跟练":L"播放示范"):L"暂停",false,true);
 text(W-249,y,L"速度",16,muted);button(5,W-210,y,44,L"−");text(W-118,y,to_wstring(speed)+L"%",18);button(6,W-68,y,44,L"+");
 box(0,H-162,W,50,0,0x0c1a2c);
 wstring msg;
 if(camera.state==1||camera.state==2)msg=L"校准中 · 请露出两端黑键和白键前沿";
 else if(camera.state==4)msg=L"相机未连接 · 请关闭其他相机窗口后重试";
 else if(follow){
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
   if(focusMode&&!sheet){
    bool hands[2]={};
    for(int k=28;k<=100;k++)if(j.target()[k])hands[p.side[k]]=true;
    for(int h=0;h<2;h++)if(hands[h]){
     float x=hands[0]&&hands[1]?W/2+(h?183:-183):W/2+132;
     Color tint=h?0x65d4ff:0xff8eb5;
     bool complete=notes[h].empty();
     box(x-117,H-152,234,30,9,complete?0x103731:h?0x102d44:0x302139);
     text(x-106,H-137,h?L"右手":L"左手",14,complete?green:tint,0);
     text(x+18,H-137,complete?L"已按齐":notes[h],17,complete?green:white,.5f,180);
    }
    text(W/2-(hands[0]&&hands[1]?0:56),H-137,verb,16,white,.5,115);
   }else{
    text(W/2-110,H-137,verb,17,white,1);
    bool both=!notes[0].empty()&&!notes[1].empty();
    for(int h=0;h<2;h++)if(!notes[h].empty())
     text(W/2-94+(both?h*208:0),H-137,(h?L"右手  ":L"左手  ")+notes[h],21,h?0x60ceff:0xff82b9,0,both?198:390);
   }
   wstring hint;
   if(segment.active())hint=L"循环 "+to_wstring(segment.a+1)+L" – "+to_wstring(segment.b+1)+L" 组    第 "+to_wstring(segment.round)+L" 遍";
   else if(segment.a>=0)hint=L"起点 "+to_wstring(segment.a+1)+L" 组    选好终点再按 L";
   else if(c.paused)hint=L"← → 切换组     L 区间循环";
   else if(j.wrong>=0)hint=L"错键  "+wide(pitch(j.wrong));
   text(W-24,H-137,hint,14,segment.a>=0?green:muted,1,324);
  }
 }else msg=song->mesh?L"真人示范":L"模拟示范";
 text(24,H-137,msg,15,muted,0,W*.27f);
 if(follow)return;

 text(W-153,H-139,L"●  左手",16,0xff82b9);text(W-65,H-139,L"●  右手",16,0x60ceff);
}
int hit(LPARAM l){
 float x=GET_X_LPARAM(l)/unit,y=GET_Y_LPARAM(l)/unit;
 for(auto& b:buttons)if(x>=b.x&&x<=b.x+b.w&&y>=b.y&&y<=b.y+b.h)return b.id;
 return 0;
}
void pick(HWND win){
 HMENU main=CreatePopupMenu();
 for(int category:{0,1000,2000,3000}){
  HMENU sub=CreatePopupMenu();
  for(int i=0;i<int(menu.size());i++)if(menu[i].id/1000==category/1000||(category==0&&menu[i].id>=4000))
   AppendMenuW(sub,MF_STRING|(i==selection?MF_CHECKED:0),i+1,menu[i].title.c_str());
  AppendMenuW(main,MF_POPUP,UINT_PTR(sub),category==0?L"曲目":category==1000?L"真人课":category==2000?L"基础":L"双手");
 }
 POINT p{LONG(182*unit),LONG(61*unit)};ClientToScreen(win,&p);
 int ix=TrackPopupMenu(main,TPM_RETURNCMD,p.x,p.y,0,win,nullptr);DestroyMenu(main);
 if(ix)SendMessage(win,WM_COMMAND,100+ix,0);
}
}
