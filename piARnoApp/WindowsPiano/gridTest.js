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
 console.log('PASS',path.basename(file),plane.measured.size,'observed black keys');
}
