const fs=require('node:fs'),assert=require('node:assert/strict');
const {Chest,findKeyboard,followRange,whites,black,center,notes}=new Function(['core','chest','keyboard'].map(f=>fs.readFileSync(__dirname+'/'+f+'.js','utf8')).join('\n')+';return {Chest,findKeyboard,followRange,whites,black,center,notes}')();
const w=640,h=360;
function render(offset,gap=26){
 const g=new Uint8Array(w*h).fill(32);
 for(let y=100;y<100+gap*5;y++){
  for(let i=0;i<43;i++){
   const a=Math.round(offset+i*gap);
   if(a>=w||a+gap<=0)continue;
   g.fill(225,y*w+Math.max(0,a),y*w+Math.min(w,a+gap-1));
  }
  if(y>=100+gap*3)continue;
  for(const n of notes.filter(black)){
   const x=offset+center(n)*gap;
   if(x+gap*.28<0||x-gap*.28>=w)continue;
   g.fill(12,y*w+Math.max(0,Math.round(x-gap*.28)),y*w+Math.min(w,Math.round(x+gap*.28)));
  }
 }
 return g;
}
const fixed=render(42,13);
assert(findKeyboard(fixed,w,h,28,100));
let offset=320-center(60)*26,lo=48,hi=72;
let ref=findKeyboard(render(offset),w,h,lo,hi);
assert(ref);let tracker=new Chest(render(offset),w,h,ref,15);
for(const goal of [18,w-43*26-18,320-center(60)*26]){
 for(;;){
  const delta=Math.max(-14,Math.min(14,goal-offset));
  offset+=delta;

  const im=render(offset);
  const result=tracker.update(im);assert(result,"lost at "+offset);
  const pose=result.plane;
  const match=followRange(im,w,h,ref,pose,lo,hi);
  if(match){
   ({lo,hi,plane:ref}=match);tracker=new Chest(im,w,h,ref,whites.indexOf(hi)-whites.indexOf(lo)+1);
   const err=Math.abs(ref[0][0]*w-offset-whites.indexOf(lo)*26);
   assert(err<5,'octave drift '+err);
  }
  if(offset===goal)break;
 }
 console.log(goal,lo,hi);
 if(goal===18)assert.equal(lo,28);
 else if(goal< -400)assert.equal(hi,100);
 else assert(lo<=48&&hi>=72);
}
