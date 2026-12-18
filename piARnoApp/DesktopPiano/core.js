'use strict';
const fps=60000/1001;let last=16308;
const notes=Array.from({length:73},(_,i)=>28+i);
const black=n=>[1,3,6,8,10].includes(n%12);
const whites=notes.filter(n=>!black(n));
const names='C C♯ D D♯ E F F♯ G G♯ A A♯ B'.split(' ');
const pitch=n=>names[n%12]+(Math.floor(n/12)-1);
function center(n){
 const i=whites.indexOf(n);
 return i>=0?i+.5:whites.indexOf(n-1)+1+([0,-.06,0,.06,0,0,-.08,0,0,0,.08,0][n%12]);
}
function groupNotes(bytes){
 const groups=[];
 for(let i=0;i<=last;i++){
  const k=4+400*i+312-21;
  for(const n of notes)if(bytes[k+n]&&(!i||!bytes[k+n-400])){
   let g=groups.at(-1);
   if(!g||i-g.start>2||g.keys.includes(n)||g.keys.some(j=>!bytes[k+j])){
    g={start:i,stop:i,keys:[]};groups.push(g);
   }
   g.keys.push(n);g.stop=i;
  }
 }
 for(const g of groups)g.keys.sort((a,b)=>a-b);
 return groups;
}
// Unit square to camera plane, corners in back-left, back-right, front-right, front-left order.
function projector([a,b,c,d]){
 const e=b[0]-c[0], f=d[0]-c[0], g=a[0]-b[0]+c[0]-d[0];
 const h=b[1]-c[1], i=d[1]-c[1], j=a[1]-b[1]+c[1]-d[1];
 const den=e*i-f*h;
 if(Math.abs(den)<1e-6)throw Error('请选择完整琴键区域');
 const u=(g*i-j*f)/den,v=(e*j-h*g)/den;
 const map=(x,y)=>{
  const w=1+u*x+v*y;
  return [0,1].map(k=>(a[k]+((1+u)*b[k]-a[k])*x+((1+v)*d[k]-a[k])*y)/w);
 };
 // CSS matrix3d uses column-major homogeneous coordinates.
 map.css=(width,height,anchor)=>{
  // Normalize depth on the keys even if the horizon crosses a corner.
  const depth=1+u*anchor[0]/width+v*anchor[1]/height;
  return 'matrix3d('+[
  ((1+u)*b[0]-a[0])/width,((1+u)*b[1]-a[1])/width,0,u/width,
  ((1+v)*d[0]-a[0])/height,((1+v)*d[1]-a[1])/height,0,v/height,
  0,0,1,0,a[0],a[1],0,1
  ].map(value=>value/depth).join(',')+')';
 };
 map.inverse=(x,y)=>{
  const X=x-a[0],Y=y-a[1];
  const A=(1+u)*b[0]-a[0]-u*x,B=(1+v)*d[0]-a[0]-v*x;
  const C=(1+u)*b[1]-a[1]-u*y,D=(1+v)*d[1]-a[1]-v*y;
  const det=A*D-B*C;
  return [(X*D-Y*B)/det,(A*Y-C*X)/det];
 };
 return map;
}
function valid(pts){
 if(pts.length!==4)return false;
 const cross=pts.map(([x,y],k)=>{
  const b=pts[(k+1)%4],c=pts[(k+2)%4];
  return (b[0]-x)*(c[1]-y)-(b[1]-y)*(c[0]-x);
 });
 return cross.every(v=>v>.009)||cross.every(v=>v<-.009);
}
class Judge {
 constructor(){this.held=new Map()}
 input(n,on,time,required){
  if(!on){this.held.delete(n);return ''}
  if(this.held.has(n))return '';
  this.held.set(n,time);
  if(!required)return '';
  if(!required.includes(n))return 'wrong';
  if(required.some(k=>!this.held.has(k)))return 'partial';
  if([...this.held.keys()].some(k=>!required.includes(k)))return 'extra';
  return required.every(k=>time-this.held.get(k)<=120)?'ok':'late';
 }
}

// The loop ends after the last selected attack, before the next one.
class Segment {
 constructor(){this.clear()}
 clear(){this.a=this.b=null}
 start(index){this.a=index;this.b=null}
 finish(index){
  if(this.a===null||index<this.a)return false;
  this.b=index;return true;
 }
 outside(index){return this.b!==null&&(index<this.a||index>this.b)}
 endFrame(groups){
  if(this.b===null)return Infinity;
  const g=groups[this.b],next=groups[this.b+1];
  return next?Math.min(g.stop+fps*.65,next.start):last;
 }
}
function waterfallData(bytes,groups){
 return groups.map(g=>g.keys.map(n=>{
  let end=g.stop+1;
  while(end<=last&&bytes[4+400*end+312+n-21])end++;
  return {n,end,f:bytes[4+400*g.stop+312+n-21]};
 }));
}

// Keep each sustained note with its attack hand. Missing finger tags are
// assigned by captured fingertip position, without fabricating a finger number.
function splitHands(bytes,all){
 const view=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
 const owner=new Uint8Array((last+1)*73);
 const tracks={both:all,left:[],right:[]};
 for(const g of all){
  const parts=[[],[]];
  for(const n of g.keys){
   const offset=i=>4+i*400+312+n-21;
   let start=g.stop;
   while(start>g.start&&bytes[offset(start-1)])start--;
   const f=bytes[offset(start)];
   let side=f<=5?0:1;
   if(f>10){
    let best=Infinity;
    for(let hand=0;hand<2;hand++)for(let j=5;j<=25;j+=5){
     const x=center(60)+view.getInt16(4+start*400+156*hand+j*6,true)/236;
     const d=Math.abs(center(n)-x);
     if(d<best){side=hand;best=d}
    }
   }
   parts[side].push(n);
   for(let i=start;i<=last&&bytes[offset(i)];i++)owner[i*73+n-28]=side+1;
  }
  for(const [side,key] of ['left','right'].entries()){
   if(parts[side].length)tracks[key].push({...g,keys:parts[side]});
  }
 }
 for(const key of Object.keys(tracks)){
  const groups=tracks[key];
  tracks[key]={groups,bars:waterfallData(bytes,groups)};
 }
 return {tracks,owner};
}
