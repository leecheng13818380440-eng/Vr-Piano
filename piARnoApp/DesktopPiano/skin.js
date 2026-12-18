// Local recorded surfaces. Keep only nearby seconds and never reuse another song's pose.
const drawSkin=(()=>{
 const labels='/*DIGITS*/',chunks=new Map(),pending=new Set();
 const surface=document.createElement('canvas'),paint=surface.getContext('2d');
 const pos=new Float32Array(7140),normal=new Float32Array(7140),shade=new Float32Array(9520);
 let pixels,zbuf;
 function request(song,index){
  const key=song+'/'+index;
  if(!chunks.has(key)&&!pending.has(key)&&pending.size<3){
   pending.add(key);
   fetch('/skin/'+key).then(r=>{if(!r.ok)throw Error(r.status);return r.arrayBuffer()}).then(raw=>{
    const count=(raw.byteLength/2-28452)/14280;
    if(!Number.isInteger(count)||count<1||count>61)throw Error('skin size');
    chunks.set(key,[0,1].map(side=>{
     const base=side*raw.byteLength/2;
     return {faces:new Uint16Array(raw,base,14226),xyz:new Int16Array(raw,base+28452,count*7140),count};
    }));
   }).catch(()=>chunks.set(key,null)).finally(()=>{
    pending.delete(key);
    if(chunks.size>5)chunks.delete(chunks.keys().next().value);
   });
  }
  return chunks.get(key);
 }
 function raster(faces,W,H){
  if(!pixels||surface.width!==W||surface.height!==H){
   surface.width=W;surface.height=H;pixels=paint.createImageData(W,H);zbuf=new Float32Array(W*H);
  }
  pixels.data.fill(0);zbuf.fill(-Infinity);
  for(let t=0;t<faces.length;t+=3){
   const a=faces[t]*3,b=faces[t+1]*3,c=faces[t+2]*3;
   const x=pos[a],y=pos[a+1],dx=pos[b]-x,dy=pos[b+1]-y,ex=pos[c]-x,ey=pos[c+1]-y;
   const det=dx*ey-ex*dy;if(Math.abs(det)<.001)continue;
   const x0=Math.max(0,Math.ceil(x+Math.min(0,dx,ex))),x1=Math.min(W-1,x+Math.max(0,dx,ex));
   const y0=Math.max(0,Math.ceil(y+Math.min(0,dy,ey))),y1=Math.min(H-1,y+Math.max(0,dy,ey));
   for(let j=y0;j<=y1;j++)for(let i=x0;i<=x1;i++){
    const u=((i-x)*ey-(j-y)*ex)/det,v=((j-y)*dx-(i-x)*dy)/det,r=1-u-v;
    if(Math.min(r,u,v)<-.0001)continue;
    const k=j*W+i,z=r*pos[a+2]+u*pos[b+2]+v*pos[c+2];
    if(z<=zbuf[k])continue;
    zbuf[k]=z;
    for(let l=0;l<4;l++)pixels.data[k*4+l]=r*shade[faces[t]*4+l]+u*shade[faces[t+1]*4+l]+v*shade[faces[t+2]*4+l];
   }
  }
  paint.putImageData(pixels,0,0);
 }
 return (side,i,lit)=>{
  if(location.protocol!=='http:'||work<=0||work>=1000)return false;
  const stride=work==='81'?1:3,time=i/stride,index=Math.floor(time/60),local=time-index*60;
  const chunk=request(work,index);
  if(local>35&&(index+1)*60*stride<=last)request(work,index+1);
  if(!chunk)return pending.has(work+'/'+index);
  const {faces,xyz,count}=chunk[side],f=Math.min(count-1,Math.floor(local)),g=Math.min(count-1,f+1);
  const mix=local-Math.floor(local);
  for(let k=0;k<7140;k++)pos[k]=(1-mix)*xyz[f*7140+k]+mix*xyz[g*7140+k];
  normal.fill(0);
  for(let t=0;t<faces.length;t+=3){
   const a=faces[t]*3,b=faces[t+1]*3,c=faces[t+2]*3;
   const x=pos[b]-pos[a],y=pos[b+1]-pos[a+1],z=pos[b+2]-pos[a+2];
   const X=pos[c]-pos[a],Y=pos[c+1]-pos[a+1],Z=pos[c+2]-pos[a+2];
   for(let j=t;j<t+3;j++){
    const k=faces[j]*3;normal[k]+=y*Z-z*Y;normal[k+1]+=z*X-x*Z;normal[k+2]+=x*Y-y*X;
   }
  }
  const tint=side?[119,192,252]:[248,173,204],accent=side?[0,125,255]:[255,40,121];
  const shifts=[null];
  for(const [j,tip] of [745,317,444,556,673].entries()){
   const n=lit.get(side*5+j+1);if(!n)continue;
   const k=tip*3,y=.5+pos[k+2]/1360;
   const at=notePoint(n,black(n)?Math.min(.59,Math.max(.12,y)):Math.min(.95,Math.max(.7,y)));
   const q=project((center(60)+pos[k]/236)/43,y);
   shifts[j+1]=[at[0]-q[0],at[1]-q[1]+pos[k+1]*scale*.001,pos[k],pos[k+1],pos[k+2]];
  }
  let left=w,top=h,right=0,bottom=0;
  for(let v=0;v<2380;v++){
   const k=3*v,d=+labels[side*2380+v],shift=shifts[d];
   const q=project((center(60)+pos[k]/236)/43,.5+pos[k+2]/1360);
   q[1]-=pos[k+1]*scale*.001;
   let cap=0;
   if(shift){
    const dist=Math.hypot(pos[k]-shift[2],pos[k+1]-shift[3],pos[k+2]-shift[4]);
    const t=Math.min(1,Math.max(0,(700-dist)/620));cap=t*t*(3-2*t);
    q[0]+=shift[0]*cap;q[1]+=shift[1]*cap;
   }
   const x=normal[k],y=normal[k+1],z=normal[k+2],len=Math.hypot(x,y,z)||1;
   const rim=(1-Math.abs((.97*y+.24*z)/len))**2;
   const light=.54+.54*Math.max(0,(-.46*x+.83*y-.31*z)/len);
   const pigment=shift ? .55+.45*cap:0;
   for(let j=0;j<3;j++)shade[4*v+j]=(tint[j]*light+18)*(1-pigment)+accent[j]*pigment+rim*86+cap*26;
   shade[4*v+3]=((d?180:149)+rim*68+cap*72)*(v<2316?1:[.95,.68,.22,0][(v-2316)>>4]);
   pos[k+2]=pos[k+1]+pos[k+2]*.24;pos[k]=q[0];pos[k+1]=q[1];
   left=Math.min(left,q[0]);right=Math.max(right,q[0]);top=Math.min(top,q[1]);bottom=Math.max(bottom,q[1]);
  }
  left=Math.max(0,Math.floor(left)-1);top=Math.max(0,Math.floor(top)-1);
  const W=Math.ceil((Math.min(w,right+1)-left)/32)*32,H=Math.ceil((Math.min(h,bottom+1)-top)/32)*32;
  if(!(W>0&&H>0))return true;
  for(let k=0;k<7140;k+=3){pos[k]-=left;pos[k+1]-=top}
  raster(faces,W,H);
  ctx.save();ctx.globalAlpha=+$('opacity').value/100;ctx.drawImage(surface,left,top);ctx.restore();
  return true;
 };
})();
