// Appended to the same detection code as the desktop camera page at build time.
// One anonymous pipe per calibration. No camera images written to disk.
const frame=require('node:fs').readFileSync(0);
if(frame.length!==640*360)process.exit(2);
for(let i=0;i<3;i++){
 const plane=findFacingKeyboard(new Uint8Array(frame),640,360,i);
 if(!plane)continue;
 const projectCamera=projector(plane);
 const coords=[];
 for(let row=0;row<=20;row++)for(let k=0;k<=43;k++)
  coords.push(...projectCamera(k/43,row/12));
 if(coords.every(Number.isFinite)){
  process.stdout.write(Buffer.from(new Float32Array(coords).buffer));
  break;
 }
}
