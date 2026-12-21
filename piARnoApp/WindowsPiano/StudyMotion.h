#pragma once
// Time-warp neighbouring contacts from local full-rate captures, never the score clock.
struct StudyMotion {
 using V=PianoLeap::V;
 struct Note {int frame,key,digit;};
 struct Arc {
  int start,end;
  const RecitalSkin* source=nullptr;
  float first=0,last=0;
  V from{0,0,0},to{0,0,0};
  bool crossing=false;
 };
 vector<Arc> arcs[2];
 struct Study {
  Mapping file;
  RecitalSkin skin;
  vector<Note> attacks[2];
 };
 static vector<Note> notes(const PianoLeap& clip,int h,bool recorded=false){
  vector<Note> list;
  for(int i=0;i<int(clip.frames.size());++i){
   auto& frame=clip.frames[i];
   for(int k=28;k<=100;++k){
    int d=int(frame.finger[k])-1-5*h;
    if(d<0||d>=5||(i&&clip.frames[i-1].keys[k]))continue;
    // Keep a barrier at chords, so a phrase never spans an unmodelled attack.
    // A capture often still holds the preceding note during a legato attack.
    bool single=frame.mask[h]==(1u<<d);
    if(recorded){
     single=true;
     for(int l=k+1;l<=100;++l){
      int other=int(frame.finger[l])-1-5*h;
      if(other>=0&&other<5&&(!i||!clip.frames[i-1].keys[l]))single=false;
     }
    }
    list.push_back({i,k,single?d:-1});
    break;
   }
  }
  return list;
 }
 static const auto& library(){
  static auto bank=[]{
   vector<unique_ptr<Study>> result;
   for(int i=repertoire::firstStudy;i<repertoire::firstJazz;++i){
    auto id=repertoire::list[i].id;
    if(id!=23&&id!=106&&id!=107)continue;
    auto entry=make_unique<Study>();
    auto path=root/"assets"/("piece"+to_string(id)+".bin");
    if(!fs::exists(path))continue;
    entry->file.open(path);
    PianoLeap clip;
    auto& file=entry->file;
    auto header=repertoire::header(i);
    if(!repertoire::decode(clip,i,file.data,file.size)||file.size<=header||
       !entry->skin.load(file.data+header,file.size-header,clip.frames.size()))continue;
    for(int h=0;h<2;h++)entry->attacks[h]=notes(clip,h,true);
    result.push_back(move(entry));
   }
   return result;
  }();
  return bank;
 }
 void build(const PianoLeap& clip,const RecitalSkin& rig,bool imported=false){
  for(int h=0;h<2;++h){
   auto dst=notes(clip,h);
   auto& out=arcs[h];out.clear();
   for(size_t i=1;i<dst.size();++i)out.push_back({dst[i-1].frame,dst[i].frame});
   vector<float> cost(out.size(),.046f);
   for(auto& entry:library()){
    if(!rig.compatible(entry->skin))continue;
    auto& src=entry->attacks[h];
    for(size_t i=0;i<out.size();++i){
     auto a=dst[i],b=dst[i+1];auto& arc=out[i];
     if(a.digit<0||b.digit<0||a.digit==b.digit||b.frame-a.frame>(imported?90:36))continue;
     for(size_t j=1;j<src.size();++j){
      auto u=src[j-1],v=src[j];
      if(u.digit!=a.digit||v.digit!=b.digit||v.frame-u.frame>48||
         (u.key-v.key)*(a.key-b.key)<=0)continue;
      auto shift=[&](Note target,Note sample){
       auto tip=entry->skin.samplePoint(h,float(sample.frame),RecitalSkin::fingertip(sample.digit));
       return clip.frames[target.frame].hand[h][5+5*target.digit]-tip;
      };
      V first=shift(a,u),last=shift(b,v);
      float score=abs(last.x-first.x)+.25f*abs(last.z-first.z)+
       .006f*((moon::black(a.key)!=moon::black(u.key))+(moon::black(b.key)!=moon::black(v.key)));
      if(score>=cost[i])continue;
      cost[i]=score;
      arc.source=&entry->skin;arc.first=float(u.frame);arc.last=float(v.frame);
      arc.from=first;arc.to=last;
      arc.crossing=(a.key-b.key)*(a.digit-b.digit)*(h?1:-1)<0;
     }
    }
   }
  }
 }
 RecitalSkin::Blend at(int h,const PianoLeap& clip)const{
  double time=clip.cursor;
  RecitalSkin::Blend result{};
  const auto& seq=arcs[h];
  auto it=lower_bound(seq.begin(),seq.end(),time,[](const Arc& a,double t){return a.end<t;});
  if(it==seq.end()||time<it->start)return result;
  // Keep the initial pose for long beats rather than stretching a quick crossing.
  int travel=it->source?min(36,it->end-it->start):it->end-it->start;
  const float phase=max(0.f,float(1.-(it->end-time)/travel));
  auto adjacent=it;
  if(phase<.5f&&it!=seq.begin())--adjacent;
  if(phase>=.5f&&it+1!=seq.end())++adjacent;
  // Crossfade around the common downbeat, including a fallback to the procedural pose.
  float w=.5f*moon::smooth(1-min(phase,1-phase)*3.f);
  if(adjacent==it)w*=2;
  bool other=adjacent!=it&&adjacent->source;
  auto pose=[](const Arc& a,float t,float weight){
   return RecitalSkin::Motion{a.source,a.first+(a.last-a.first)*t,weight,
                              a.from+(a.to-a.from)*moon::smooth(t)};
  };
  if(it->source)result.arcs[0]=pose(*it,phase,other?1.f:1-w);
  if(other)result.arcs[1]=pose(*adjacent,phase<.5f?1.f:0.f,w);
  if(!other&&!it->source)return result;
  // At 60 fps, ease over four frames (about 67 ms) on each side of contact.
  // Derive from the clip alone so scrubbing, practice waits and repeats agree.
  int frame=clip.index();
  for(int d=0;d<5;++d){
   int lo=max(0,frame-4),hi=min(int(clip.frames.size())-1,frame+4);
   float total=0;
   V center{0,0,0};
   for(int i=lo;i<=hi;++i){
    auto& pose=clip.frames[i];
    if(!(pose.mask[h]&(1u<<d)))continue;
    float distance=float(max(0.,max(i-time,time-i-1.)));
    float strength=moon::smooth(1-distance/4);
    if(i==frame){center=pose.hand[h][5+5*d];total=1;result.lock[d]=1;break;}
    if(strength<=0)continue;
    center+=pose.hand[h][5+5*d]*strength;
    total+=strength;result.lock[d]=max(result.lock[d],strength);
   }
   if(total>0)result.contact[d]=center*(1.f/total);
  }
  return result;
 }
};
