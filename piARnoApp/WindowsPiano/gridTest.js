// Run with local 640 x 360 grayscale captures. No images are stored here.
const fs=require('node:fs'),assert=require('node:assert/strict'),path=require('node:path');
const source=['../DesktopPiano/core.js','../DesktopPiano/keyboard.js','detect.js']
 .map(f=>fs.readFileSync(path.join(__dirname,f),'utf8')).join('\n');
const calibrate=new Function('gray',source.split('const frame=require')[0]+`
 for(let pass=0;pass<3;pass++){
  const plane=findFacingKeyboard(gray,640,360,pass,true);
  if(!plane)continue;
  const grid=facingGrid(plane,gray);
  if(grid)return {grid,plane,project:projector(plane),validPianoPattern};
 }`);
assert(process.argv.length>2,'supply at least one raw 640x360 frame');
for(const file of process.argv.slice(2)){
 const gray=new Uint8Array(fs.readFileSync(file));
 assert.equal(gray.length,640*360);
 const {grid,plane,project,validPianoPattern}=calibrate(gray);
 for(const shift of [-7,-4,4,7]){
  const bad=grid.map((v,i)=>{
   const k=Math.floor(i/2)%44+shift;
   return k>=0&&k<=43?grid[i+2*shift]:-1;
  });
  assert(!validPianoPattern(bad,gray),'false lock '+shift);
 }
 assert.equal(grid.length,44*21*2);
 assert(plane.measured.size>=18);
 const x=(row,k)=>project.inverse(...grid.slice((row*44+k)*2,(row*44+k)*2+2))[0]*43;
 for(let row=0;row<=20;row++)for(let k=1;k<=43;k++)assert(x(row,k)>x(row,k-1));
 for(const k of plane.measured){
  for(const [row,side] of [[0,'rear'],[7,'tip']]){
   const seen=project.inverse(...plane.keys.get(k)[side])[0]*43;
   assert(Math.abs(x(row,k)-seen)<.25,'black key '+k+' '+side);
  }
 }
 // Locate dark seam valleys in the original camera frame, independently
 // of calibration. Measure lateral travel in fractions of a white key.
 const drift=[];
 for(let k=2;k<=41;k++){
  const errors=[];
  for(let row=8;row<=11;row++){
   const i=2*(44*row+k),cx=grid[i]*640,cy=grid[i+1]*360;
   const step=(grid[i+2]-grid[i-2])*320;
   for(let y=Math.ceil(cy-1);y<=cy+1;y++){
    const j=y*640;
    let best=15,center;
    for(let x=Math.round(cx)-4;x<=Math.round(cx)+4;x++){
     if(x<2||x>=638)continue;
     const n=j+x;
     const score=Math.min(gray[n-2],gray[n+2])-gray[n]-2*Math.abs(x-cx);
     if(score<=best)continue;
     const a=gray[n-1]-gray[n],b=gray[n+1]-gray[n];
     if(a<0||b<0||a+b===0)continue;
     best=score;center=x+.5*(a-b)/(a+b);
    }
    if(center!==undefined)errors.push({row,x:(center-cx)/step});
   }
  }
  if(!errors.some(p=>p.row===8)||!errors.some(p=>p.row===11)||errors.length<5)continue;
  const xs=errors.map(e=>e.x);
  drift.push(Math.max(...xs)-Math.min(...xs));
 }
 drift.sort((a,b)=>a-b);
 console.log(path.basename(file),drift.length,'visible seams, median travel',drift[drift.length>>1]?.toFixed(3));
 if(drift.length>=12)assert(drift[drift.length>>1]<.09,'curved white seams');
 for(let k=1;k<43;k++)for(let row=9;row<=12;row++)
  assert(Math.abs(x(row,k)-x(8,k))<1e-5,'white surface must be rectilinear');
 console.log('PASS',path.basename(file),plane.measured.size,'observed black keys');
}
