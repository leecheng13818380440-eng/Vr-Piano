#pragma once
void animateScore(PianoLeap& clip,vector<moon::Shape> (&poses)[2],int endMs){
 // Animate the simulated hand separately so pose transitions cannot shorten notes.
 for(int h=0;h<2;++h){
  auto& seq=poses[h];if(seq.empty())continue;
  size_t i=0;
  for(size_t n=0;n<clip.frames.size();++n){
   float t=float(n*1000./clip.fps-650);
   while(i+1<seq.size()&&seq[i+1].ms<=t)++i;
   moon::Shape window[3]={seq[i],seq[min(i+1,seq.size()-1)],{}};
   window[2].ms=endMs;
   if(i+1==seq.size())window[1].ms=window[2].ms;
   PianoLeap::Frame pose{};
   moon::hand(pose,h,t,window);
   clip.frames[n].hand[h]=pose.hand[h];
  }
 }
 clip.restart();
}
// Private 4/4 scores. Header: bpm, measures, event count.
// Events: sixteenth offset, duration, MIDI pitch, finger (1..5 left, 6..10 right).
void loadLocalScore(PianoLeap& clip,const fs::path& path){
 ifstream in(path);
 int bpm,bars,count;
 if(!(in>>bpm>>bars>>count)||bpm<30||bpm>240||bars<1||bars>256||count<1||count>12000)
  throw runtime_error("Invalid practice score header");
 auto ms=[&](int t){return int(lround(15000.*t/bpm));};
 for(int t=0;t<=bars*16;++t)clip.sixteenths.push_back({.65+15.*t/bpm,4,4});
 clip.frames.resize(size_t((1.3+240.*bars/bpm)*clip.fps));
 vector<moon::Shape> poses[2];
 int last[128]={};
 for(int i=0;i<count;++i){
  int t,len,k,d;
  if(!(in>>t>>len>>k>>d)||t<0||t>=bars*16||len<1||len>bars*16-t||k<28||k>100||
     d<1||d>10||t<last[k])throw runtime_error("Invalid practice note");
  last[k]=t+len;
  int h=(d-1)/5,f=(d-1)%5;
  auto& seq=poses[h];
  if(!seq.empty()&&ms(t)<seq.back().ms)throw runtime_error("Unsorted practice notes");
  if(seq.empty()||seq.back().ms!=ms(t)){
   moon::Shape s{};s.ms=ms(t);
   if(!seq.empty())for(int j=0;j<5;++j)if(seq.back().release[j]>s.ms){
    s.key[j]=seq.back().key[j];s.release[j]=seq.back().release[j];
   }
   seq.push_back(s);
  }
  auto& s=seq.back();
  if(s.key[f])throw runtime_error("Overlapping practice fingers");
  s.key[f]=k;s.release[f]=ms(t+len);s.repeat|=1u<<f;
  int first=int(lround((.65+15.*t/bpm)*clip.fps));
  int end=int(lround((.65+15.*(t+len)/bpm)*clip.fps))-1;
  for(int n=first;n<end;n++){
   auto& frame=clip.frames[n];
   frame.keys.set(k);frame.finger[k]=BYTE(d);frame.mask[h]|=1u<<f;
  }
 }
 animateScore(clip,poses,ms(bars*16));
}
