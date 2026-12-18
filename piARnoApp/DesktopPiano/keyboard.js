// Detect the repeating 2+3 black-key pattern. Coordinates are relative to the
// selected white keys, independent of the number of off-screen octaves.
function findKeyboard(gray,w,h,low,high,expectedX=.5,facing=false,contrastLevel=.31,verifyEnds=false){
 const count=whites.indexOf(high)-whites.indexOf(low)+1;
 const pattern=notes.filter(n=>n>low&&n<high&&black(n)).map(n=>center(n)-whites.indexOf(low));
 // At the oblique angle, the outer black keys merge into the case.
 // Match the inner five octaves, retaining absolute white-key indices.
 if(facing){pattern.splice(-2);pattern.splice(0,3)}
 const median=v=>v.sort((a,b)=>a-b)[v.length>>1];
 // Bridge thin reflections across dark keys without merging white key gaps.
 const mask=gray.slice();
 for(let i=1;i<gray.length-1;i++)mask[i]=Math.min(gray[i],Math.max(gray[i-1],gray[i+1]));
 const pixel=(x,y)=>mask[Math.round(y)*w+Math.round(x)];
 const candidates=[];
 for(let y=Math.floor(h*(facing?.1:.26));y<h*.83;y+=Math.max(4,Math.floor(h/36))){
  const samples=[];for(let x=0;x<w;x+=3)samples.push(pixel(x,y));
  samples.sort((a,b)=>a-b);
  const dark=samples[Math.floor(samples.length*(facing?.3:.18))],bright=samples[Math.floor(samples.length*.8)];
  if(bright-dark<42)continue;
  const threshold=dark+(bright-dark)*(facing?contrastLevel:.48);
  const runs=[];
  for(let x=0;x<w;){
   if(pixel(x,y)>threshold){x++;continue}
   const l=x++;while(x<w&&pixel(x,y)<=threshold)x++;
   if(l&&x<w&&x-l>=3&&x-l<w/count*.86)runs.push({x:(x+l-1)/2,size:x-l});
  }
  // A sleeve can split the row. Fit a common pitch across both visible
  // banks, retaining absolute indices instead of closing the occluded gap.
  if(facing&&runs.length>=18){
   let best=null;
   // A covered low C#/D# pair leaves the following F# as the first anchor.
   const starts=verifyEnds?[pattern[0],pattern[2]]:[pattern[0]];
   for(const startU of starts)for(const a of runs.slice(0,7))for(const b of runs.slice(-7))for(const bend of [0,.25,-.25,.5,-.5,.75,-.75,1,-1]){
    const gap=(b.x-a.x)/(pattern.at(-1)-startU);
    if(gap*count<w*.54||gap*count>w*1.08||a.x-startU*gap<-.08*w||
       b.x+(count-pattern.at(-1))*gap>1.08*w)continue;
    const row=[];
    let residual=0,j=0;
    for(const u of pattern){
     const t=(u-startU)/(pattern.at(-1)-startU);
     const goal=a.x+(u-startU+4*t*(1-t)*bend)*gap;
     while(j+1<runs.length&&runs[j].x<goal-gap*.32)j++;
     const r=runs[j],err=Math.abs(r.x-goal)/gap;
     if(err>.32||r.size<gap*.29||r.size>gap*.96)continue;
     residual+=err;row.push({...r,u});
    }
    if(verifyEnds&&row.at(-1)?.u<36)continue;
    if(row.length<18||row.filter(p=>p.u<17).length<6||row.filter(p=>p.u>26).length<6)continue;
    const cost=.22+residual/row.length+(pattern.length-row.length)*.045+Math.abs((a.x+b.x)/2/w-.5)*.4;
    if(!best||cost<best.cost)best={row,y,threshold,gap,cost};
   }
   if(best)candidates.push(best);
  }
  for(let start=0;start+pattern.length<=runs.length;start++){
   const row=runs.slice(start,start+pattern.length);
   const gap=(row.at(-1).x-row[0].x)/(pattern.at(-1)-pattern[0]);
   if(gap<7||gap*count<w*.33||row.some(p=>p.size<gap*.29||p.size>gap*(facing?.96:.8)))continue;
   const steps=row.slice(1).map((p,i)=>(p.x-row[i].x)/(pattern[i+1]-pattern[i])/gap);
   if(steps.some(k=>k<.72||k>1.29))continue;
   const dist=Math.abs((row[0].x+row.at(-1).x)/2-w*expectedX)/w;
   candidates.push({row,y,threshold,gap,cost:dist+steps.reduce((a,k)=>a+Math.abs(k-1),0)/steps.length+Math.abs(y/h-.56)*.05});
  }
 }
 for(const {row,y,threshold,gap} of candidates.sort((a,b)=>a.cost-b.cost).slice(0,8)){
  const lines=[];
  for(let i=0;i<row.length;i++){
   const ends=[];
   for(const dir of [-1,1]){
    let x=row[i].x,v=y;
    while(v+dir>=0&&v+dir<h){
     const j=v+dir;
     if(pixel(x,j)>threshold)break;
     let l=Math.round(x),r=l;
     while(l>0&&pixel(l-1,j)<=threshold&&x-l<gap)l--;
     while(r<w-1&&pixel(r+1,j)<=threshold&&r-x<gap)r++;
     if(r-l+1<gap*.23||r-l+1>gap*(facing?1.05:.89)||Math.abs((l+r)/2-x)>gap*.23)break;
     x=(l+r)/2;v=j;
    }
    ends.push([x,v]);
   }
   const [[a,b],[c,d]]=ends;
   if(d-b<gap*1.45||d-b>gap*5.3||Math.abs(c-a)>(d-b)*(facing?1.25:.55))continue;
   lines.push({size:row[i].size,u:row[i].u??pattern[i],top:b,tip:d,x:v=>row[i].x+(v-y)*(c-a)/(d-b)});
  }
  if(lines.length<(facing?18:pattern.length*.8))continue;
  // Fit each edge against key position. Median slopes reject glare and key seams.
  function fit(rows,get){
   const slopes=[];
   for(const a of rows)for(const b of rows)if(b.u-a.u>count*.25)slopes.push((get(b)-get(a))/(b.u-a.u));
   const m=median(slopes),b=median(rows.map(r=>get(r)-m*r.u));
   return u=>b+m*u;
  }
  const top=fit(lines,p=>p.top),tip=fit(lines,p=>p.tip);
  const consistent=lines.filter(p=>Math.abs(p.top-top(p.u))<gap*.34&&Math.abs(p.tip-tip(p.u))<gap*.34);
  if(verifyEnds&&consistent.at(-1)?.u<36)continue;
  if(consistent.length<(facing?18:pattern.length*.75))continue;
  const front=[];
  for(const p of consistent){
   const depth=tip(p.u)-top(p.u);
   const min=Math.ceil(tip(p.u)+depth*(facing?.14:.24)),max=Math.min(h-3,tip(p.u)+depth*(facing?1.15:.92));
   let score=0,edge=0;
   for(let v=min;v<max;v++){
    const x=p.x(v);
    if(x<gap*.4||x>=w-gap*.4)continue;
    let contrast=0;
    for(const s of [-.32,.32])contrast+=pixel(x+s*gap,v-2)-pixel(x+s*gap,v+1);
    // Stop at the first sustained drop from the top surface to the
    // vertical key face. The case below often casts a much deeper shadow.
    if(contrast>score){score=contrast;edge=v}
    if(score>44&&v-edge>=2)break;
   }
   if(score>44)front.push({u:p.u,edge});
  }
  if(front.length<pattern.length*.55)continue;
  const bottom=fit(front,p=>p.edge);
  if(front.filter(p=>Math.abs(bottom(p.u)-p.edge)<gap*.26).length<pattern.length*.5)continue;
  function edgePoint(edge,u){
   // Local extrapolation near either end handles oblique perspectives.
   const near=consistent.filter(p=>u?p.u>count*.46:p.u<count*.54);
   const x=fit(facing&&near.length<11?consistent:near,p=>p.x(edge(p.u)))(u);
   return [x/w,edge(u)/h];
  }
  const plane=[edgePoint(top,0),edgePoint(top,count),edgePoint(bottom,count),edgePoint(bottom,0)];
  if(plane.some(p=>p.some(v=>!Number.isFinite(v)||v<(facing?-.06:-.012)||v>(facing?1.06:1.012)))||!valid(plane))continue;
  // Sample the exposed white-key gaps below the black tips. Reject
  // isolated shadows and use a smooth global estimate for missing gaps.
  const seams=[];
  for(let i=0;i<=count;i++){
   const hits=[],end=bottom(i),depth=end-tip(i);
   for(let j=1;j<=9;j++){
    const v=Math.round(end-depth*j/11),t=(v-top(i))/(end-top(i));
    const a=plane[0][0]*(1-t)+plane[3][0]*t,b=plane[1][0]*(1-t)+plane[2][0]*t;
    const predicted=w*(a+(b-a)*i/count),r=Math.max(2,Math.round(gap*.14));
    let best=13,at;
    for(let x=Math.round(predicted-gap*.47);x<=predicted+gap*.47;x++){
     if(x<r||x>=w-r)continue;
     const k=v*w+x;
     const score=Math.min(gray[k-r],gray[k+r])-gray[k]-20*Math.abs(x-predicted)/gap;
     if(score>best){best=score;at=x}
    }
    if(at!==undefined)hits.push({u:j,x:at});
   }
   if(hits.length<6)continue;
   const slope=median(hits.slice(0,-3).map((p,k)=>(hits[k+3].x-p.x)/(hits[k+3].u-p.u)));
   const x=median(hits.map(p=>p.x-p.u*slope));
   if(hits.filter(p=>Math.abs(p.x-x-p.u*slope)<1.5).length>=6)seams.push({u:i,x});
  }
  if(seams.length>=count*.55){
   const base=fit(seams,p=>p.x);
   const good=seams.filter(p=>Math.abs(p.x-base(p.u))<gap*.26);
   if(good.length>=count*.5){
    const positions=Array.from({length:count+1},(_,i)=>{
     const nearby=good.filter(p=>Math.abs(p.u-i)<=3);
     const local=base(i)+(nearby.length?median(nearby.map(p=>p.x-base(p.u))):0);
     const observed=good.find(p=>p.u===i);
     return (observed?observed.x*.75+local*.25:local)/w;
    });
    if(positions.every((x,i)=>x>=0&&x<=1&&(!i||Math.abs((x-positions[i-1])*w-gap)<gap*.32))){
     plane[3][0]=positions[0];plane[2][0]=positions[count];
     plane.observed=new Map(good.map(p=>[p.u,p.x/w]));
     plane.seams=positions.map(x=>(x-positions[0])/(positions[count]-positions[0]));
    }
   }
  }
  // Keep black-key measurements in reference coordinates so they move
  // with the tracked pose without learning from fingers during playback.
  plane.keys=new Map(consistent.map(p=>[Math.round(p.u),{
   rear:[p.x(top(p.u))/w,top(p.u)/h],tip:[p.x(p.tip)/w,p.tip/h],width:p.size/w
  }]));
  if(facing){
   plane.measured=new Set(plane.keys.keys());
   // Complete occluded black keys using the fitted rows, including both ends.
   const rearX=fit(consistent,p=>p.x(top(p.u))),tipX=fit(consistent,p=>p.x(tip(p.u)));
   const width=median(consistent.map(p=>p.size))/w;
   for(const n of notes.filter(black)){
    const u=center(n),k=Math.round(u);
    if(!plane.keys.has(k))plane.keys.set(k,{rear:[rearX(u)/w,top(u)/h],tip:[tipX(u)/w,tip(u)/h],width});
   }
  }
  return plane;
 }
 return null;
}

// Map each measured point through the same perspective transform as the tracker.
function keyboardProjection(ref,screen,count){
 const [A,B,C,D]=ref;
 const from=projector(ref).inverse,to=projector(screen);
 const transfer=([x,y])=>to(...from(x,y));
 const mix=(p,q,t)=>[p[0]+(q[0]-p[0])*t,p[1]+(q[1]-p[1])*t];
 const edges=new Map();
 for(const [i,key] of ref.keys){
  const corners=[key.rear,key.tip].flatMap(([x,y])=>[-.5,.5].map(s=>transfer([x+s*key.width,y])));
  edges.set(i,[corners[0],corners[1],corners[3],corners[2]]);
 }
 function point(x,y){
  const i=Math.max(0,Math.min(count-1,Math.floor(x))),seams=ref.seams;
  const front=seams?seams[i]+(seams[i+1]-seams[i])*(x-i):x/count;
  return transfer(mix(mix(A,B,x/count),mix(D,C,front),y));
 }
 function keyPoint(x,y){
  const k=edges.get(Math.round(x));
  return k?mix(mix(k[0],k[1],.5),mix(k[3],k[2],.5),y/.66):point(x,y);
 }
 function outline(x,isBlack){
  if(isBlack)return edges.get(Math.round(x));
  const l=Math.floor(x),r=l+1,left=edges.get(l),right=edges.get(r);
  // Intersect the seam with the actual end of a raised key. A fixed
  // depth would leave triangular slivers between adjacent white keys.
  function seamAt(i,tip){
   const rear=point(i,0),front=point(i,1);
   return mix(rear,front,Math.max(.4,Math.min(.85,(tip[1]-rear[1])/(front[1]-rear[1]))));
  }
  return [left?left[1]:point(l,0),right?right[0]:point(r,0),
   ...(right?[right[3],seamAt(r,right[3])]:[]),point(r,1),point(l,1),
   ...(left?[seamAt(l,left[2]),left[2]]:[])];
 }
 return {point,keyPoint,outline};
}

// Residuals in white-key widths. Only measured seams count, never imputed ones.
function checkGeometry(ref,pose,fresh,w,h,lo,hi){
 if(!fresh?.observed)return null;
 const start=whites.indexOf(lo),count=whites.indexOf(hi)-start+1;
 const screen=p=>p.map(([x,y])=>[x*w,y*h]);
 const old=keyboardProjection(ref,screen(pose),count),now=keyboardProjection(fresh,screen(fresh),count);
 const gap=w*(fresh[2][0]-fresh[3][0])/count;
 const errors=new Map(),change=new Map();
 for(let n=lo;n<=hi;n++){
  const x=center(n)-start,i=Math.floor(x);
  let a,b;
  if(black(n)){
   if(!fresh.keys.has(Math.round(x)))continue;
   a=old.keyPoint(x,.66);b=now.keyPoint(x,.66);
  }else{
   if(!fresh.observed.has(i)||!fresh.observed.has(i+1))continue;
   a=old.point(x,1);b=now.point(x,1);
   b[0]=w*(fresh.observed.get(i)+fresh.observed.get(i+1))/2;
  }
  const dx=(b[0]-a[0])/gap,dy=(b[1]-a[1])/gap;
  errors.set(n,Math.hypot(dx,dy));change.set(n,[dx,dy]);
 }
 if(!change.size)return null;
 const sorted=[...errors.values()].sort((a,b)=>a-b);
 return {errors,median:sorted[sorted.length>>1],max:sorted.at(-1),change};
}
function correctionReady(prev,reading,total){
 if(!prev||!reading||reading.errors.size<total*.8||prev.errors.size<total*.8)return false;
 if(reading.max>.45||prev.max>.45||reading.median<.075||prev.median<.075)return false;
 let agree=0;
 for(const [n,e] of reading.errors){
  if(!prev.change.has(n)||e<.05)continue;
  const [x,y]=reading.change.get(n),p=prev.change.get(n);
  if(Math.hypot(x-p[0],y-p[1])<.07)agree++;
 }
 return agree>=total*.55;
}
// Follow the displayed keys, irrespective of their assumed octave.
function octaveCheck(targets,played,lo,hi){
 const delta=played[0]-targets[0];
 if(delta%12||lo+delta<28||hi+delta>100||played.some((n,i)=>n-targets[i]!==delta))return null;
 return delta;
}

// A moving window in absolute P-121 white-key coordinates. Keep the previous
// octave by matching the same physical black keys in the overlap.
function followRange(gray,w,h,ref,pose,lo,hi,attempt=0){
 const left=whites.indexOf(lo),right=whites.indexOf(hi),count=right-left+1;
 const plane=projector(pose);
 const at=(k,y)=>plane((k-left)/count,y);
 const safe=k=>[0,1].every(y=>{
  const [x,v]=at(k,y);return x>=.004&&x<=.996&&v>=0&&v<=1;
 });
 let a=left,b=right+1;
 while(a>0&&safe(a-1))a--;
 while(b<43&&safe(b+1))b++;
 while(a<b&&!safe(a))a++;
 while(b>a&&!safe(b))b--;
 if(a===left&&b===right+1)return null;
 // Retry an inner strip if perspective or partial edge crops spoiled a fit.
 if(attempt&&b-a>14){
  if(a>0)a++;
  if(b<43)b--;
 }
 if(b-a<10||Math.min(right+1,b)-Math.max(left,a)<7)return null;
 const x=(at(a,.4)[0]+at(b,.4)[0])/2;
 const next=findKeyboard(gray,w,h,whites[a],whites[b-1],x);
 if(!next||next.keys.size<5)return null;
 const old=keyboardProjection(ref,pose,count);
 const gap=(pose[1][0]-pose[0][0])/count;
 let shared=0,good=0;
 for(const [k,key] of next.keys){
  const j=a+k-left;
  if(!ref.keys.has(j))continue;
  const [u,v]=old.keyPoint(j,.66);
  shared++;
  if(Math.hypot(u-key.tip[0],(v-key.tip[1])*h/w)<gap*.34)good++;
 }
 if(good<4||good<shared*.8)return null;
 return {plane:next,lo:whites[a],hi:whites[b-1]};
}


// A tilted keyboard can have no horizontal scan line crossing every octave.
// Shear only the detection buffer, then return all landmarks in camera space.
function findFacingKeyboard(gray,w,h,pass=0,verifyEnds=false){
 for(const slope of [0,-.045,.045,-.09,.09,-.18,.18,-.27,.27]){
  let pixels=gray;
  if(slope){
   pixels=new Uint8Array(gray.length);
   for(let x=0;x<w;x++){
    const offset=Math.round((x-w/2)*slope);
    const start=Math.max(0,-offset),end=Math.min(h,h-offset);
    for(let i=start*w+x;i<end*w;i+=w)pixels[i]=gray[i+offset*w];
   }
  }
  const plane=findKeyboard(pixels,w,h,28,100,.5,true,[.31,.42,.24][pass],verifyEnds);
  if(!plane)continue;
  // Facing the player, the near (black-key root) edge must be wider.
  if(plane[1][0]-plane[0][0] <= plane[2][0]-plane[3][0])continue;
  function restore(q){q[1]+=(q[0]-.5)*slope*w/h}
  plane.forEach(restore);
  for(const key of plane.keys.values()){restore(key.rear);restore(key.tip)}
  if(plane.every(([x,y])=>y>=0&&y<=1)&&valid(plane))return plane;
 }
 return null;
}
