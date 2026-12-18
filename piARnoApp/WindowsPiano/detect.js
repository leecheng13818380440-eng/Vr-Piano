// Model the deviations from a single homography in white-key units.
// The native mesh samples integer key boundaries at 44 columns. Raised
// black keys and the white fronts need different horizontal corrections.
function facingGrid(plane,gray){
 const project=projector(plane),median=a=>a.sort((x,y)=>x-y)[a.length>>1];
 const anchors=[];
 for(const k of plane.measured){
  const key=plane.keys.get(k);
  const rear=project.inverse(...key.rear)[0]*43-k;
  const tip=project.inverse(...key.tip)[0]*43-k;
  if(Math.abs(rear-tip)<.42)anchors.push({k,rear,tip});
 }
 if(anchors.length<16)return null;
 const at=(k,side)=>{
  // Physical black keys within a pair/triple lean away from each other.
  // Remove that systematic offset before interpolating under a hand.
  const shift=i=>[.12,0,-.14,0,.14,0,-.12][i%7];
  const near=anchors.slice().sort((a,b)=>Math.abs(a.k-k)-Math.abs(b.k-k)).slice(0,5);
  const baseline=median(near.map(a=>a[side]-shift(a.k)));
  const expected=baseline+(plane.keys.has(k)?shift(k):0);
  const hit=near.find(a=>a.k===k);
  return hit&&Math.abs(hit[side]-expected)<.24?hit[side]:expected;
 };
 const rear=[],tip=[],seams=[];
 for(let k=0;k<=43;k++){
  rear.push(at(k,'rear'));tip.push(at(k,'tip'));
  // Re-sample exposed seams around the corrected position. The original
  // seam indices may be a whole key off when perspective bends at the ends.
  if(k===0||k===43)continue;
  const expected=k+median(anchors.slice().sort((a,b)=>Math.abs(a.k-k)-Math.abs(b.k-k)).slice(0,5).map(a=>a.tip));
  const hits=[];
  for(let row=0;row<10;row++){
   const y=.72+.025*row,[u,v]=project(expected/43,y),j=Math.round(v*360);
   if(j<0||j>=360)continue;
   const width=640*(project((expected+1)/43,y)[0]-u),r=Math.max(2,Math.round(.18*width));
   let score=11,best;
   for(let x=Math.round(u*640-.42*width);x<=u*640+.42*width;x++){
    if(x<r||x>=640-r)continue;
    const i=j*640+x;
    const contrast=Math.min(gray[i-r],gray[i+r])-gray[i]-14*Math.abs(x-u*640)/width;
    if(contrast>score){score=contrast;best=x}
   }
   if(best!==undefined)hits.push(project.inverse(best/640,j/360)[0]*43-k);
  }
  if(hits.length>=5){
   const d=median(hits);
   if(hits.filter(h=>Math.abs(d-h)<.115).length>=5)seams.push({k,d});
  }
 }
 // A single smooth seam field for the white surface. Local linear fits
 // preserve the slope at the ends and bridge gaps under hands without steps.
 const front=tip.map((d,k)=>{
  const near=seams.slice().sort((a,b)=>Math.abs(a.k-k)-Math.abs(b.k-k)).slice(0,8);
  const fallback=median(tip.slice(Math.max(0,k-3),k+4));
  if(near.length<3||Math.abs(near[0].k-k)>7)return fallback;
  const slopes=[];
  for(const a of near)for(const b of near)if(b.k-a.k>=2)slopes.push((b.d-a.d)/(b.k-a.k));
  const slope=Math.max(-.055,Math.min(.055,median(slopes)));
  const base=median(near.map(a=>a.d+(k-a.k)*slope));
  const hit=near.find(a=>a.k===k);
  return hit&&Math.abs(hit.d-base)<.11 ? .45*hit.d+.55*base : base;
 });
 // Each black key is raised and slightly off its white seam. Finish that
 // warp at the measured lip, not halfway down the exposed white keys.
 const lip=median(anchors.map(({k})=>12*project.inverse(...plane.keys.get(k).tip)[1]));
 if(!(lip>6&&lip<9))return null;
 const boundary=Math.min(8.55,Math.max(6.6,lip+.08));
 const coords=[];
 for(let row=0;row<=20;row++){
  let previous;
  for(let k=0;k<=43;k++){
   const depth=row<=7?boundary*row/7:row===8?boundary+.48:
    row<12?boundary+.48+(12-boundary-.48)*(row-8)/4:row;
   const d=row<=7&&plane.keys.has(k)?rear[k]+(tip[k]-rear[k])*row/7:front[k];
   if(!Number.isFinite(d)||Math.abs(d)>1.25||k&&Math.abs(d-previous)>.53)return null;
   previous=d;
   coords.push(...project((k+d)/43,depth/12));
  }
 }
 return coords.every(Number.isFinite)&&validPianoPattern(coords,gray)?coords:null;
}

// Validate the rectified image independently of the fitted landmarks.
// A match one octave off can still fit 20+ black keys perfectly.
function validPianoPattern(grid,gray){
 // Allow only a narrow clipped margin. An octave shift would consume seven keys.
 if([0,7].some(r=>grid[88*r]<-.07||grid[88*r+86]>1.07))return false;
 const light=k=>{
  const samples=[];
  for(let row=2;row<=6;row++){
   const i=2*(44*row+k),x=Math.round(640*grid[i]),y=Math.round(360*grid[i+1]);
   if(x>=0&&x<640&&y>=0&&y<360)samples.push(gray[640*y+x]);
  }
  return samples.length>=4?samples.sort((a,b)=>a-b)[2]:NaN;
 };
 const levels=Array.from({length:44},(_,k)=>light(k));
 const gaps=[5,8,12,15,19,22,26,29,33,36,40];
 const clear=gaps.filter(k=>levels[k]-Math.max(levels[k-1],levels[k+1])>32);
 // The last two accidentals must both be dark relative to the E7 white face.
 if(!(levels[40]-Math.max(levels[41],levels[42])>32)||!clear.includes(40))return false;
 return clear.length>=7&&clear.filter(k=>k<=19).length>=2&&clear.filter(k=>k>=29).length>=3;
}


const frame=require('node:fs').readFileSync(0);
if(frame.length!==640*360)process.exit(2);
for(let i=0;i<3;i++){
 const plane=findFacingKeyboard(new Uint8Array(frame),640,360,i,true);
 if(!plane)continue;
 const coords=facingGrid(plane,frame);
 if(coords){
  process.stdout.write(Buffer.from(new Float32Array(coords).buffer));
  break;
 }
}
