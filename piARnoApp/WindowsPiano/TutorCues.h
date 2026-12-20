#pragma once
// During a follow wait the current group is already on the fingers.
// Before arrival it remains the first preview, even after an early MIDI hit.
size_t cueIndex(){
 auto& j=song->judge;
 if(!follow)return upcomingIndex();
 return j.completed()+size_t(j.waiting(song->clip.cursor));
}
void tutorCues(float start,float bottom,float scale,float mid,const Keys& hits){
 using namespace studio;
 auto& c=song->clip;auto& j=song->judge;
 const float alpha=opacity.tip*.01f;
 const size_t index=cueIndex();
 const float size=std::clamp(scale,.67f,1.f);
 auto keyX=[&](int k){return W*.5f+(lane(k)-mid)*scale;};
 auto disc=[](float x,float y,float r,Color ink,float a){box(x-r,y-r,2*r,2*r,r,ink,a);};
 auto ring=[](float x,float y,float r,float width,Color ink,float a){
  color(ink,a);glBegin(GL_TRIANGLE_STRIP);
  for(int i=0;i<=48;i++){
   float phi=i*.130899694f,dx=cosf(phi),dy=sinf(phi);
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
 array<float,10> xs{},ys{};
 array<bool,10> correct{};
 for(int d=0;d<10;d++)if(song->tipVertex[d]>=0){
  auto* v=hands.vertices.data()+3*song->tipVertex[d];
  xs[d]=W*.5f+(1000*v[0]-mid)*scale;
  ys[d]=std::clamp(start+(62+1000*(.9510565f*v[2]-.309017f*v[1]))*scale,start+12,bottom-12);
 }
 // Earlier notes are closer to the player. Separate rows preserve repeated pitches.
 auto nearNote=groupPrompt(index,false),farNote=groupPrompt(index+1,false);
 // Keep a chord bridge from passing through an unrelated active finger.
 // Prefer the back two rows, moving by a whole row only if a tip covers the cue.
 auto blocked=[&](const Prompt& p,float y,float radius){
  float left=W,right=0;
  for(int k=28;k<=100;k++)if(p.keys[k]){
   left=min(left,keyX(k));right=max(right,keyX(k));
  }
  for(int d=0;d<10;d++)if(song->tipVertex[d]>=0){
   if(xs[d]<left-radius||xs[d]>right+radius)continue;
   if(abs(ys[d]-y)<14*size)return true;
   if(abs(ys[d]-y)<radius)for(int k=28;k<=100;k++)
    if(p.keys[k]&&abs(keyX(k)-xs[d])<radius)return true;
  }
  return false;
 };
 float nearY=start+48*size,farY=start+15*size;
 if(nearNote.keys.any()){
  for(int i=0;i<3&&blocked(nearNote,nearY,28*size);i++)nearY+=31*size;
  if(farNote.keys.any()&&blocked(farNote,farY,21*size)){
   if(nearY<start+75*size&&!blocked(nearNote,nearY+31*size,28*size))nearY+=31*size;
   for(float y=farY+30*size;y<nearY-25*size;y+=30*size)
    if(!blocked(farNote,y,21*size)){farY=y;break;}
  }
 }
 const bool showSecond=farNote.seconds<=2.6&&farNote.keys.any();
 if(nearNote.seconds<=2.6&&nearNote.keys.any()){
  if(showSecond&&nearNote.keys.count()==1&&farNote.keys.count()==1){
   int a=0,b=0;while(!nearNote.keys[a])++a;while(!farNote.keys[b])++b;
   float x=keyX(a),u=keyX(b);
   if(abs(u-x)<240){
    stroke(x,nearY,u,farY,4,ground,.7f*alpha);
    stroke(x,nearY,u,farY,1.7f,white,.88f*alpha);
   }
  }
  auto row=[&](const Prompt& p,float y,bool next){
   float a=alpha*(next?1.f:.83f);
   float radius=(next?10.5f:9.f)*size;
   int prev=-1;
   for(int k=28;k<=100;k++)if(p.keys[k]){
    if(prev>=0){
     stroke(keyX(prev),y,keyX(k),y,5,ground,a);
     stroke(keyX(prev),y,keyX(k),y,2.4f,0x63f3eb,a);
    }
    prev=k;
   }
   for(int k=28;k<=100;k++)if(p.keys[k]){
    float x=keyX(k);
    Color tint=p.side[k]?0x6de1ff:0xff91bd;
    float r=radius;
    bool tight=p.keys[k-1]||p.keys[k+1];
    if(tight)r=min(r,5.7f*scale);
    if(next&&!tight){
     float progress=std::clamp(float(p.seconds/max(.01,double(c.speed())))/1.35f,0.f,1.f);
     float outer=r+(2+5*progress)*size;
     ring(x,y,outer+1,3.6f*size,ground,a*.82f);
     ring(x,y,outer,1.6f*size,tint,a);
    }
    disc(x,y,r,ground,a);
    ring(x,y,r,2*size,tint,a);
    if(p.fingers[k])text(x,y,to_wstring(p.fingers[k]),min(13*size,r*1.45f),white,.5f,r*1.65f,a);
   }
  };
  if(showSecond)row(farNote,farY,false);
  row(nearNote,nearY,true);
 }
 // Link only notes from one attack, never a held note from a previous chord.
 auto active=index?groupPrompt(index-1,false):Prompt{};
 if(follow&&!j.waiting(c.cursor))active={};
 int prev=-1;
 for(int k=28;k<=100;k++)if(active.keys[k]&&active.fingers[k]){
  int d=5*active.side[k]+active.fingers[k]-1;
  if(song->tipVertex[d]<0)continue;
  correct[d]=hits[k];
  if(prev>=0){
   stroke(xs[prev],ys[prev],xs[d],ys[d],5,ground,.85f*alpha);
   stroke(xs[prev],ys[prev],xs[d],ys[d],2.5f,RecitalSkin::strikeGold,alpha);
  }
  prev=d;
 }
 for(int d=0;d<10;d++)if(song->tipVertex[d]>=0){
  float x=xs[d],y=ys[d],r=11.5f*size;
  Color ink=correct[d]?green:RecitalSkin::strikeGold;
  disc(x,y,r+3*size,ink,.24f*alpha);
  disc(x,y,r+1,ground,alpha);
  ring(x,y,r,2*size,ink,alpha);
  disc(x,y,r-4*size,ink,alpha);
  text(x,y,to_wstring(d%5+1),13*size,ground,.5f,15*size,alpha);
 }
}
