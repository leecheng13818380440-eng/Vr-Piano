// Detect the repeating 2+3 black-key pattern. Coordinates are relative to the
// selected white keys, independent of the number of off-screen octaves.
function findKeyboard(gray,w,h,low,high){
 const count=whites.indexOf(high)-whites.indexOf(low)+1;
 const pattern=notes.filter(n=>n>low&&n<high&&black(n)).map(n=>center(n)-whites.indexOf(low));
 const median=v=>v.sort((a,b)=>a-b)[v.length>>1];
 const pixel=(x,y)=>gray[Math.round(y)*w+Math.round(x)];
 const candidates=[];
 for(let y=Math.floor(h*.26);y<h*.83;y+=Math.max(4,Math.floor(h/36))){
  const samples=[];for(let x=0;x<w;x+=3)samples.push(pixel(x,y));
  samples.sort((a,b)=>a-b);
  const dark=samples[Math.floor(samples.length*.18)],bright=samples[Math.floor(samples.length*.8)];
  if(bright-dark<42)continue;
  const threshold=dark+(bright-dark)*.4;
  const runs=[];
  for(let x=0;x<w;){
   if(pixel(x,y)>threshold){x++;continue}
   const l=x++;while(x<w&&pixel(x,y)<=threshold)x++;
   if(l&&x<w&&x-l>=3&&x-l<w/count*.86)runs.push({x:(x+l-1)/2,size:x-l});
  }
  for(let start=0;start+pattern.length<=runs.length;start++){
   const row=runs.slice(start,start+pattern.length);
   const gap=(row.at(-1).x-row[0].x)/(pattern.at(-1)-pattern[0]);
   if(gap<7||gap*count<w*.33||row.some(p=>p.size<gap*.29||p.size>gap*.8))continue;
   const steps=row.slice(1).map((p,i)=>(p.x-row[i].x)/(pattern[i+1]-pattern[i])/gap);
   if(steps.some(k=>k<.72||k>1.29))continue;
   const dist=Math.abs((row[0].x+row.at(-1).x)/2-w/2)/w;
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
     if(r-l+1<gap*.23||r-l+1>gap*.89||Math.abs((l+r)/2-x)>gap*.23)break;
     x=(l+r)/2;v=j;
    }
    ends.push([x,v]);
   }
   const [[a,b],[c,d]]=ends;
   if(d-b<gap*1.45||d-b>gap*5.3||Math.abs(c-a)>(d-b)*.55)continue;
   lines.push({u:pattern[i],top:b,tip:d,x:v=>row[i].x+(v-y)*(c-a)/(d-b)});
  }
  if(lines.length<pattern.length*.8)continue;
  // Fit each edge against key position. Median slopes reject glare and key seams.
  function fit(rows,get){
   const slopes=[];
   for(const a of rows)for(const b of rows)if(b.u-a.u>count*.25)slopes.push((get(b)-get(a))/(b.u-a.u));
   const m=median(slopes),b=median(rows.map(r=>get(r)-m*r.u));
   return u=>b+m*u;
  }
  const top=fit(lines,p=>p.top),tip=fit(lines,p=>p.tip);
  const consistent=lines.filter(p=>Math.abs(p.top-top(p.u))<gap*.34&&Math.abs(p.tip-tip(p.u))<gap*.34);
  if(consistent.length<pattern.length*.75)continue;
  const front=[];
  for(const p of consistent){
   const depth=tip(p.u)-top(p.u);
   const min=Math.ceil(tip(p.u)+depth*.24),max=Math.min(h-3,tip(p.u)+depth*.92);
   let score=0,edge=0;
   for(let v=min;v<max;v++){
    const x=p.x(v);
    if(x<gap*.4||x>=w-gap*.4)continue;
    let contrast=0;
    for(const s of [-.32,.32])contrast+=pixel(x+s*gap,v-2)-pixel(x+s*gap,v+1);
    if(contrast>score){score=contrast;edge=v}
   }
   if(score>65)front.push({u:p.u,edge});
  }
  if(front.length<pattern.length*.55)continue;
  const bottom=fit(front,p=>p.edge);
  if(front.filter(p=>Math.abs(bottom(p.u)-p.edge)<gap*.26).length<pattern.length*.5)continue;
  function edgePoint(edge,u){
   // Local extrapolation near either end handles oblique perspectives.
   const near=consistent.filter(p=>u?p.u>count*.46:p.u<count*.54);
   const x=fit(near,p=>p.x(edge(p.u)))(u);
   return [x/w,edge(u)/h];
  }
  const plane=[edgePoint(top,0),edgePoint(top,count),edgePoint(bottom,count),edgePoint(bottom,0)];
  if(plane.some(p=>p.some(v=>!Number.isFinite(v)||v<-.012||v>1.012))||!valid(plane))continue;
  return plane;
 }
 return null;
}
