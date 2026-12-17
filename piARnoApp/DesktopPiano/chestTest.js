const fs=require('node:fs'),assert=require('node:assert/strict');
const {Chest,projector,findKeyboard,keyboardProjection,checkGeometry,correctionReady,octaveCheck}=new Function(['core.js','chest.js','keyboard.js'].map(f=>fs.readFileSync(__dirname+'/'+f,'utf8')).join('\n')+';return {Chest,projector,findKeyboard,keyboardProjection,checkGeometry,correctionReady,octaveCheck}')();
const width=640,height=360;
for(const count of [15,22,29,43]){
 const plane=[[60,100],[580,100],[580,230],[60,230]].map(([x,y])=>[x/width,y/height]);
 function scene(dx,dy,angle=0,zoom=1,cover=0){
  const g=new Uint8Array(width*height);
  for(let y=0;y<height;y++)for(let x=0;x<width;x++){
   const u=(x-320-dx+(y-165-dy)*angle)/zoom+320,v=(y-165-dy-(x-320-dx)*angle)/zoom+165;
   const key=(u-60)*count/520,b=Math.round(key);
   const dark=(b%7!==0&&b%7!==3&&Math.abs(b-key)<.27&&v<184);
   g[y*width+x]=Math.abs(x-320)<cover?118:key<0||key>count||v<100||v>=230?35:dark?22:Math.abs(b-key)<.035?69:224;
  }
  return g;
 }
 const ref=scene(0,0),t=new Chest(ref,width,height,plane,count);
 const [lo,hi]={15:[48,72],22:[48,84],29:[36,84],43:[28,100]}[count];
 const image=new Uint8Array(width*height).fill(35);
 assert.equal(findKeyboard(image,width,height,lo,hi),null);
 const gap=520/count;
 for(let i=0;i<count;i++){
  const x=60+i*gap;
  for(let y=100;y<100+gap*4;y++){
   const u=(i+(count===43?2:0))%7;
   image.fill(224,y*width+Math.round(x),y*width+Math.round(x+gap));
   if(i&&u&&u!==3&&y<100+gap*2.5)image.fill(22,y*width+Math.round(x-gap*.26),y*width+Math.round(x+gap*.26));
  }
 }
 const auto=findKeyboard(image,width,height,lo,hi);
 assert(auto&&Math.abs(auto[0][0]*width-60)<3&&Math.abs(auto[2][1]*height-100-gap*4)<3,'auto '+count);
 // The case edge below the key surface has stronger contrast.
 for(let i=0;i<=count;i++){
  const x=Math.round(60+i*gap);
  for(let y=Math.ceil(101+gap*2.5);y<100+gap*4;y++)image[y*width+x]=40;
 }
 const end=Math.ceil(100+gap*4);
 image.fill(192,end*width,(end+8)*width);
 const keyed=findKeyboard(image,width,height,lo,hi);
 assert(keyed?.seams&&Math.abs(keyed[3][1]*height-end)<3);
 const drift=keyed.map(([x,y])=>[x+gap*.12/width,y]);
 const stable=checkGeometry(keyed,keyed,keyed,width,height,lo,hi);
 const shifted=checkGeometry(keyed,drift,keyed,width,height,lo,hi);
 assert(stable.max<.04&&shifted.median>.10);
 assert(!correctionReady(stable,shifted,hi-lo+1));
 assert(correctionReady(shifted,shifted,hi-lo+1));
 assert(!checkGeometry(keyed,drift,null,width,height,lo,hi));
 const screen=keyed.map(([x,y])=>[x*width+11,y*height-5]);
 const layout=keyboardProjection(keyed,screen,count);
 for(let j=0;j<=count;j++)assert(Math.abs(layout.point(j,1)[0]-(71+j*gap))<2);
 for(const [i,key] of keyed.keys){
  const tip=layout.keyPoint(i,.66);
  assert(Math.abs(tip[0]-key.tip[0]*width-11)<.01);
  assert(Math.abs(tip[1]-key.tip[1]*height+5)<.01);
  assert.equal(layout.outline(i,true).length,4);
 }
 for(const [x,y,a,z,c] of [[0,0,0,1,0],[9,-4,.007,1.006,0],[17,3,.016,1.012,44],[21,8,.024,1.018,0]]){
  const result=t.update(scene(x,y,a,z,c));assert(result,'lost at '+count+' '+x);
  const p=projector(result.plane)(.5,.5);
  const err=Math.hypot(p[0]*width-320-x,p[1]*height-165-y);
  console.log(count,x,result.score,err.toFixed(2));assert(err<3);
 }
 // Gradual sideways camera tilt: near and far ends change size unequally.
 const tilted=new Chest(ref,width,height,plane,count);
 for(let j=1;j<=8;j++){
  const im=new Uint8Array(ref.length),k=.000035*j;
  for(let y=0;y<height;y++)for(let x=0;x<width;x++){
   const z=1-k*(x-320),u=320+(x-320)/z,v=165+(y-165)/z;
   if(u>=0&&u<width-1&&v>=0&&v<height-1)im[y*width+x]=tilted.at(ref,u,v);
  }
  const res=tilted.update(im);assert(res);
  for(const [i,[x,y]] of tilted.origin.entries()){
   const z=1+k*(x-320),[a,b]=tilted.pose[i];
   assert(Math.hypot(a-320-(x-320)/z,b-165-(y-165)/z)<gap*.18);
  }
 }
 for(const hands of [[[170,420]],[[100,285],[340,525]],[[145,495]]]){
  const held=new Chest(ref,width,height,plane,count);
  for(let frame=0;frame<8;frame++){
   const im=scene(frame,frame/2);
   for(const [l,r] of hands)for(let v=148;v<255;v++)im.fill(144,v*width+l,v*width+r);
   const out=held.update(im);
   assert(out,'hands '+count+' '+frame);
   const q=projector(out.plane)(.5,.5);
   assert(Math.hypot(q[0]*width-320-frame,q[1]*height-165-frame/2)<4,'drift '+count);
  }
  assert(held.update(ref));
 }
 assert(!t.update(new Uint8Array(width*height).fill(127)));
 for(let k=0;k<8;k++)assert(!t.update(scene(0,0,0,1,300)));
 assert(t.update(ref));
}

const target=[60,64,57];
assert.equal(octaveCheck(target,target,48,72),0);
assert.equal(octaveCheck(target,[72,76,69],48,72),12);
assert.equal(octaveCheck(target,[72,76,68],48,72),null);
assert.equal(octaveCheck(target,[72,76,69],28,100),null);
