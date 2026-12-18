// Local fixture: front camera screenshot, never committed.
const {chromium}=require('playwright'),fs=require('fs'),assert=require('assert');
(async()=>{
 const b=await chromium.launch({channel:'msedge',headless:true});
 try{
 const p=await b.newPage({viewport:{width:1320,height:900}});
 p.on('pageerror',e=>console.log(e.message));
 await p.route('http://127.0.0.1:18473/',r=>r.fulfill({path:process.env.FRONT_HTML||'D:/piARnoBuild/PianoChest.html',contentType:'text/html'}));
 await p.addInitScript(src=>{
 const m=navigator.mediaDevices;
 m.enumerateDevices=async()=>[{kind:'videoinput',deviceId:'new',label:'icspring camera (2993:0858)'}];
 m.getUserMedia=async()=>{
 const c=document.createElement('canvas');c.width=1280;c.height=720;const g=c.getContext('2d');
 const img=await createImageBitmap(new Blob([Uint8Array.from(atob(src.split(",")[1]),s=>s.charCodeAt(0))],{type:"image/png"}));
 const sleeve=img.width===2546,tilted=img.width===2742||sleeve;
 if(tilted){c.width=1920;c.height=1080;g.setTransform(-1,0,0,-1,c.width,c.height)}
 setInterval(()=>{g.drawImage(img,...(sleeve?[153,208]:tilted?[245,239]:[124,18]),2114,1190,0,0,c.width,c.height);if(window.cover)g.fillRect(300,380,700,240)},70);
 const s=c.captureStream(15);Object.defineProperty(s.getVideoTracks()[0],'label',{value:'icspring camera (2993:0858)'});return s};
 },'data:image/png;base64,'+fs.readFileSync(process.argv[2]).toString('base64'));
 await p.goto('http://127.0.0.1:18473/#front');
 await p.waitForFunction(()=>video.readyState>=2);
 await p.waitForFunction(()=>!!corners,null,{timeout:7500});
 if(process.env.SAVE_FRONT_GEOMETRY){
  const geometry=await p.evaluate(()=>({points:Array.from(corners),keys:[...reference.keys],seams:reference.seams}));
  fs.writeFileSync(process.env.SAVE_FRONT_GEOMETRY,JSON.stringify(geometry));
 }
 if(process.env.FRONT_PREVIEW)await p.locator('#stage').screenshot({path:process.env.FRONT_PREVIEW});
 assert(await p.evaluate(()=>corners[0][1]<.45&&corners[1][0]-corners[0][0]>corners[2][0]-corners[3][0]));
 assert(await p.evaluate(()=>front()&&rotated&&reference.keys.size===30&&
  notes.every((n,i)=>!i||notePoint(n,0)[0]>notePoint(n-1,0)[0])));
 for(const width of [1320,1920]){
  await p.setViewportSize({width,height:900});
  await p.waitForFunction(()=>w===cv.clientWidth);
  assert(await p.evaluate(()=>{
   const transform=new DOMMatrix(video.style.transform);
   return corners.every(([x,y],i)=>{
    const q=transform.transformPoint(new DOMPoint(rect.x+(1-x)*rect.W,rect.y+(1-y)*rect.H));
    const [a,b]=project(+(i===1||i===2),+(i>1));
    return q.w>0&&Math.hypot(q.x/q.w-a,q.y/q.w-b)<1;
   });
  }));
 }
 await p.evaluate(()=>{window.saved=corners;window.cover=true});
 await p.waitForTimeout(1100);assert(await p.evaluate(()=>saved===corners));
 if(await p.isVisible('#preset')){
  await p.click('#preset');
  assert(await p.evaluate(()=>fromPhoto&&corners&&layout&&reference.keys.size===30&&$('planeState').textContent.includes('待核对')));
  console.log('PASS preset');
 }
 await p.selectOption('#mountMode','fixed');assert(await p.evaluate(()=>!front()&&!rotated&&!video.style.transform));
 console.log('PASS front lock, switch');
 }finally{await b.close()}
})()
