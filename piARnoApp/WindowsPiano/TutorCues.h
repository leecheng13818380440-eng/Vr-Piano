#pragma once
// A single attack owns the rings. A sustained note never follows into a later attack.
struct TutorBeat {
 Prompt notes;
 float progress=0;
 bool ready=false;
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
void tutorCues(float start,float bottom,float scale,float mid){
 using namespace studio;
 auto beat=tutorBeat();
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
  float x=W*.5f+(lane(k)-mid)*scale;
  // Anchor the cue to the key center, independent of hand movement.
  const float center=(start+bottom)*.5f;
  const float radius=min(14.f*size,(bottom-start)*.37f);
  bool close=(k>28&&p.keys[k-1])||(k<100&&p.keys[k+1]);
  float y=center+(close?(sharp(k)?-1.f:1.f)*(bottom-start)*.20f:0.f);
  float r=close?min(radius,(bottom-start)*.25f):radius;
  marks[count++]={x,y,r,finger,p.side[k]?0x6de1ffu:0xff91bdu};
 }
 for(int i=0;i<count;i++)for(int j=0;j<i;j++){
  auto& a=marks[i];auto& b=marks[j];
  float limit=.46f*hypotf(a.x-b.x,a.y-b.y);
  a.r=min(a.r,limit);b.r=min(b.r,limit);
 }
 for(int i=1;i<count;i++){
  auto& a=marks[i-1];auto& b=marks[i];
  stroke(a.x,a.y,b.x,b.y,5,ground,alpha*.9f);
  stroke(a.x,a.y,b.x,b.y,2.2f,beat.ready?RecitalSkin::strikeGold:muted,alpha);
 }
 for(int i=0;i<count;i++){
  auto [x,y,r,finger,hand]=marks[i];
  if(captureTesting&&(y+r+1>bottom||y-r-1<start))
   throw runtime_error("cue outside dedicated strip");
  Color ink=beat.ready?RecitalSkin::strikeGold:hand;
  float inner=r*.62f;
  disc(x,y,r+1,ground,.94f*alpha);
  ring(x,y,r,r*.21f,hand,alpha*.45f);
  ring(x,y,r,r*.21f,ink,alpha,beat.progress);
  float angle=6.2831853f*beat.progress-1.5707963f;
  disc(x+cosf(angle)*r*.895f,y+sinf(angle)*r*.895f,r*.14f,white,alpha);
  disc(x,y,inner,beat.ready?ink:ground,alpha);
  if(finger)text(x,y,to_wstring(finger),min(14.f,r*1.15f),beat.ready?ground:white,.5f,r*1.2f,alpha);
 }
}
