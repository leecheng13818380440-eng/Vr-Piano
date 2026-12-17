// Reference-based planar tracker. All image buffers stay in this page.
// Estimate the inter-frame translation, then a projective correction to
// the original four-point projective calibration. Never learn moving hands.
class Chest {
 constructor(gray,width,height,plane,count){
  this.w=width;this.h=height;this.origin=plane.map(([x,y])=>[x*width,y*height]);
  this.pose=this.origin;this.key=Math.hypot(...this.delta(this.pose[1],this.pose[0]))/count;
  this.lost=0;
  const map=projector(this.origin), samples=[];
  for(let j=0;j<=40;j++)for(let k=0;k<count*6;k++){
   const u=(k+.5)/(count*6),v=j/40;
   const [x,y]=map(u,v);
   if(x<4||x>=width-4||y<4||y>=height-4)continue;
   const val=this.at(gray,x,y);
   samples.push({u,v,x,y,val});
  }
  const sorted=samples.map(s=>s.val).sort((a,b)=>a-b);
  this.range=sorted[Math.floor(sorted.length*.86)]-sorted[Math.floor(sorted.length*.13)];
  if(!(this.range>42)||this.key<6)throw Error('黑白键对比不足或琴键太小，请靠近并改善光线');
  this.mid=(sorted[Math.floor(sorted.length*.86)]+sorted[Math.floor(sorted.length*.13)])/2;
  this.samples=samples;
  // Keep spare features on the outer keys and just above the rear edge.
  // These patches often remain visible when both palms cover the key fronts.
  this.bands=Array.from({length:30},()=>[]);
  for(let j=-3;j<=30;j++)for(let k=-24;k<count*6+24;k++){
   const u=(k+.5)/(count*6),v=j/40;
   const col=Math.floor(u*10)+2;
   if(col<0||col>=15)continue;
   const [x,y]=map(u,v);
   if(x<5||x>=width-5||y<5||y>=height-5)continue;
   const val=this.at(gray,x,y);
   this.bands[2*col+(j>12?1:0)].push({x,y,u,v,val});
  }
  // A balanced set of bright and dark points for fast motion search.
  this.probes=samples.filter((p,i)=>i%7===0&&p.v>.06&&p.v<.82&&Math.abs(p.val-this.mid)>this.range*.23);
  if(this.probes.length<50)throw Error('请框入更多清晰的黑白键');
 }
 delta(a,b){return [a[0]-b[0],a[1]-b[1]]}
 at(im,x,y){
  const i=Math.floor(x),j=Math.floor(y),p=i+j*this.w,s=x-i,t=y-j;
  return (im[p]*(1-s)+im[p+1]*s)*(1-t)+(im[p+this.w]*(1-s)+im[p+this.w+1]*s)*t;
 }
 search(im,base){
  const project=projector(base),w=this.w,h=this.h;
  const pts=this.probes.map(p=>[...project(p.u,p.v),p.val]);
  let best=Infinity,tx=0,ty=0;
  const step=Math.max(2,Math.round(this.key*.21)),radius=Math.min(8,Math.floor(44/step))*step;
  for(let dy=-radius;dy<=radius;dy+=step)for(let dx=-radius;dx<=radius;dx+=step){
   let diff=0;
   for(const [x,y,val] of pts){
    const a=Math.round(x+dx),b=Math.round(y+dy);
    diff+=a<0||a>=w||b<0||b>=h?1:Math.min(1,Math.abs(im[a+b*w]-val)/this.range);
   }
   const loss=diff/pts.length+.013*Math.hypot(dx,dy)/this.key;
   if(loss<best){best=loss;tx=dx;ty=dy}
  }
  return base.map(([x,y])=>[x+tx,y+ty]);
 }
 static solve(A){
  const n=A.length;
  for(let i=0;i<n;i++){
   const pivot=A[i][i];if(pivot<.000001)return null;
   for(let k=n;k>=i;k--)A[i][k]/=pivot;
   for(let j=0;j<n;j++)if(j!==i){
    const f=A[j][i];for(let k=i;k<=n;k++)A[j][k]-=f*A[i][k];
   }
  }
  return A.map(r=>r[n]);
 }
 refine(im,pose,samples=this.samples){
  const w=this.w,h=this.h;
  for(const rad of [4,3,2,1,1]){
   // Fit perspective only with full coverage. A partial hand mask
   // leaves the far edge poorly constrained, so keep that update affine.
   const n=samples===this.samples?8:6;
   const project=projector(pose),A=Array.from({length:n},()=>new Float64Array(n+1));
   for(let i=0;i<n;i++)A[i][i]=i<6?1000:3000;
   const row=new Float64Array(n+1);
   const [cx,cy]=project(.5,.5),size=this.key*4;
   for(const p of samples){
    const [x,y]=project(p.u,p.v);
    if(x<=rad||x>=w-1-rad||y<=rad||y>=h-1-rad)continue;
    const dx=(this.at(im,x+rad,y)-this.at(im,x-rad,y))/(2*rad);
    const dy=(this.at(im,x,y+rad)-this.at(im,x,y-rad))/(2*rad);
    if(Math.abs(dx)+Math.abs(dy)<5)continue;
    const err=p.val-this.at(im,x,y),weight=1/(1+(err/(28+rad*19))**2);
    const u=(x-cx)/size,v=(y-cy)/size;
    row[0]=dx;row[1]=dx*u;row[2]=dx*v;
    row[3]=dy;row[4]=dy*u;row[5]=dy*v;
    if(n===8){
     const radial=dx*u+dy*v;
     row[6]=-radial*u;row[7]=-radial*v;
    }
    row[n]=err;
    for(let j=0;j<n;j++)for(let k=0;k<=n;k++)A[j][k]+=row[j]*row[k]*weight;
   }
   const sol=Chest.solve(A);if(!sol)return null;
   pose=pose.map(([x,y])=>{
    const u=(x-cx)/size,v=(y-cy)/size;
    const z=n===8?sol[6]*u+sol[7]*v:0;
    const step=(k,q)=>Math.max(-rad,Math.min(rad,(sol[k]+sol[k+1]*u+sol[k+2]*v-q*z)/(1+z/size)));
    return [x+step(0,u),y+step(3,v)];
   });
  }
  return pose;
 }
 quality(im,pose){
  const proj=projector(pose),bins=Array.from({length:6},()=>[0,0,0,0]);
  for(const p of this.samples){
   if(Math.abs(p.val-this.mid)<this.range*.23||p.v<.05)continue;
   const [x,y]=proj(p.u,p.v),bin=bins[Math.floor(p.u*6)],color=p.val<this.mid?0:1;
   bin[color]++;
   if(x>=0&&y>=0&&x<this.w-1&&y<this.h-1&&Math.abs(this.at(im,x,y)-p.val)<this.range*.34)bin[color+2]++;
  }
  const good=bins.map(([d,l,a,b])=>d>8&&l>8&&a/d>.68&&b/l>.71);
  return (good[0]||good[1])&&(good[4]||good[5])?good.filter(Boolean).length:0;
 }
 // Only use patches that still contain the original light AND dark pattern.
 // Require support on both sides and some vertical contrast to constrain drift.
 visible(im,pose){
  const map=projector(pose),keep=[],cols=new Set();
  let vertical=0;
  for(let i=0;i<this.bands.length;i++){
   const band=this.bands[i];
   let dark=0,light=0,matchedD=0,matchedL=0,edges=0;
   for(const p of band){
    if(Math.abs(p.val-this.mid)<.21*this.range)continue;
    const [x,y]=map(p.u,p.v),black=p.val<this.mid;
    if(black)dark++;else light++;
    if(x<1||x>=this.w-2||y<4||y>=this.h-5)continue;
    if(Math.abs(this.at(im,x,y)-p.val)>.31*this.range)continue;
    if(black)matchedD++;else matchedL++;
    if(Math.abs(this.at(im,x,y-3)-this.at(im,x,y+3))>this.range*.4)edges++;
   }
   if(dark<9||light<9||matchedD<dark*.72||matchedL<light*.74)continue;
   keep.push(...band);cols.add(i>>1);vertical+=edges;
  }
  if(cols.size<4||Math.min(...cols)>5||Math.max(...cols)<8||
     Math.max(...cols)-Math.min(...cols)<6||vertical<9)return null;
  return keep;
 }
 update(im){
  const previous=this.pose,base=this.lost>6?this.origin:previous;
  try{
   let next=this.refine(im,this.search(im,base));
   let partial=false;
   if(!next||this.quality(im,next)<4){
    const visible=this.visible(im,previous)||next&&this.visible(im,next);
    if(!visible)throw Error();
    next=this.refine(im,previous,visible);
    if(!next||!this.visible(im,next))throw Error();
    partial=true;
   }
   if(!next)throw Error();
   for(let i=0;i<4;i++){
    const j=(i+1)%4;
    const ratio=Math.hypot(...this.delta(next[i],next[j]))/Math.hypot(...this.delta(this.origin[i],this.origin[j]));
    if(!(ratio>.72&&ratio<1.38))throw Error();
   }
   // Reject severe shearing even if several repeated black keys happen to match.
   const top=this.delta(next[1],next[0]),side=this.delta(next[3],next[0]);
   if(top[0]*side[1]-top[1]*side[0]<.35*Math.hypot(...top)*Math.hypot(...side))throw Error();
   const score=this.quality(im,next);
   if(!partial&&score<4)throw Error();
   const motion=Math.max(...next.map((p,i)=>Math.hypot(...this.delta(p,previous[i]))));
   if(partial&&motion>Math.min(14,this.key*.5))throw Error();
   const blend=motion<1.5?.32:.97;
   this.pose=next.map((p,i)=>p.map((v,j)=>previous[i][j]+blend*(v-previous[i][j])));
   this.lost=0;
   return {score,partial,plane:this.pose.map(([x,y])=>[x/this.w,y/this.h])};
  }catch{this.lost++;return null}
 }
}
