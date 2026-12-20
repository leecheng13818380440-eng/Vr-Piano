#pragma once
// A single attack owns the rings. A sustained note never follows into a later attack.
struct TutorBeat {
 Prompt notes;
 float progress=0;
 bool ready=false;
 array<unsigned,2> fingers()const{
  array<unsigned,2> mask{};
  for(int k=28;k<=100;++k)if(notes.keys[k]){
   int f=notes.fingers[k];
   if(f>=1&&f<=5)mask[notes.side[k]]|=1u<<(f-1);
  }
  return mask;
 }
};
TutorBeat tutorBeat(){
 auto& j=song->judge;auto& c=song->clip;
 TutorBeat beat;
 if(follow){
  if(j.done())return beat;
  size_t i=j.completed();
  double stop=j.stop(),from=max(stop-.95*c.fps,i?double(j.onset(i-1)):0.);
  if(c.cursor<from)return beat;
  beat.notes=groupPrompt(i,false);
  beat.notes.keys &= j.missing();
  beat.ready=j.waiting(c.cursor);
  beat.progress=beat.ready?1.f:float(std::clamp((c.cursor-from)/max(1.,stop-from),0.,1.));
 }else{
  size_t next=upcomingIndex();
  if(!next)return beat;
  size_t i=next-1;
  beat.notes=groupPrompt(i,false);
  beat.notes.keys &= c.frames[c.index()].keys;
  if(beat.notes.keys.none())return beat;
  double from=j.onset(i),end=next<j.count()?double(j.onset(next)):double(c.frames.size());
  beat.progress=float(std::clamp((c.cursor-from)/max(1.,end-from),0.,1.));
  beat.ready=true;
 }
 return beat;
}
void tutorCues(float start,float bottom,float scale,float mid,const TutorBeat& beat){
 using namespace studio;
 auto& p=beat.notes;
 if(p.keys.none())return;
 const float alpha=opacity.tip*.01f,size=std::clamp(scale,.7f,1.f);
 auto disc=[](float x,float y,float r,Color ink,float a){box(x-r,y-r,2*r,2*r,r,ink,a);};
 auto ring=[](float x,float y,float r,float width,Color ink,float a,float fraction=1.f){
  color(ink,a);glBegin(GL_TRIANGLE_STRIP);
  for(int i=0;i<=48;i++){
   float phi=-1.570796327f+fraction*i*.130899694f,dx=cosf(phi),dy=sinf(phi);
   glVertex2f(x+r*dx,y+r*dy);glVertex2f(x+(r-width)*dx,y+(r-width)*dy);
  }
  glEnd();
 };
 auto stroke=[](float x,float y,float u,float v,float width,Color ink,float a){
  float len=hypotf(u-x,v-y);if(len<.1f)return;
  float dx=(y-v)*width/(2*len),dy=(u-x)*width/(2*len);
  color(ink,a);glBegin(GL_QUADS);
  glVertex2f(x+dx,y+dy);glVertex2f(u+dx,v+dy);glVertex2f(u-dx,v-dy);glVertex2f(x-dx,y-dy);glEnd();
 };
 struct Marker {float x,y,r;int finger;Color hand;};
 array<Marker,128> marks{};
 int count=0;
 for(int k=28;k<=100;k++)if(p.keys[k]){
  int finger=p.fingers[k];
  // Follow the projected fingertip throughout the approach, including lifted fingers.
  if(finger<1||finger>5)continue;
  int index=song->allTips[p.side[k]*5+finger-1];
  if(index<0)continue;
  const auto* v=hands.vertices.data()+3*index;
  float x=W*.5f+(1000*v[0]-mid)*scale;
  float y=start+(62+1000*(.9510565f*v[2]-.309017f*v[1]))*scale;
  marks[count++]={x,y,12*size,finger,p.side[k]?0x6de1ffu:0xff91bdu};
 }
 for(int i=0;i<count;i++)for(int j=0;j<i;j++){
  auto& a=marks[i];auto& b=marks[j];
  float limit=max(7.f,.48f*hypotf(a.x-b.x,a.y-b.y));
  a.r=min(a.r,limit);b.r=min(b.r,limit);
 }
 for(int i=1;i<count;i++){
  auto& a=marks[i-1];auto& b=marks[i];
  float dx=b.x-a.x,dy=b.y-a.y,len=hypotf(dx,dy);
  if(len<=a.r+b.r+4)continue;
  float u=(a.r+2)/len,v=(b.r+2)/len;
  stroke(a.x+dx*u,a.y+dy*u,b.x-dx*v,b.y-dy*v,1.4f,beat.ready?RecitalSkin::strikeGold:muted,alpha*.5f);
 }
 for(int i=0;i<count;i++){
  auto [x,y,r,finger,hand]=marks[i];
  Color ink=beat.ready?RecitalSkin::strikeGold:hand;
  ring(x,y,r+1,3.8f,ground,alpha*.62f);
  ring(x,y,r,1.8f,hand,alpha*.48f);
  ring(x,y,r,1.8f,ink,alpha*.95f,beat.progress);
  float angle=6.2831853f*beat.progress-1.5707963f;
  disc(x+cosf(angle)*(r-.9f),y+sinf(angle)*(r-.9f),1.6f,white,alpha);
  // Keep the pad clear. Drop the number if no free space remains outside the halo.
  for(int side:{0,-1,1}){
   float tx=x+side*(r+8),ty=side?y:y-r-9;
   if(ty<start+8||ty>bottom-8||tx<7||tx>W-7)continue;
   bool clear=true;
   for(int j=0;j<count;j++)if(j!=i&&hypotf(tx-marks[j].x,ty-marks[j].y)<marks[j].r+9)clear=false;
   if(!clear)continue;
   box(tx-6,ty-7,12,14,5,ground,alpha*.72f);
   text(tx,ty,to_wstring(finger),12,white,.5f,12,alpha);
   break;
  }
 }
}
