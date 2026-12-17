const {chromium}=require('playwright'),assert=require('assert');
(async()=>{const b=await chromium.launch({channel:'msedge',headless:true,args:['--use-fake-device-for-media-stream=device-count=2','--use-fake-ui-for-media-stream']});
try{const p=await b.newPage();p.setDefaultTimeout(6500);const errors=[];p.on('pageerror',e=>errors.push(e.message));
await p.goto(process.argv[2] || 'file:///D:/piARnoBuild/PianoChest.html');
await p.evaluate(()=>{
 window.cams=['Integrated Camera','OBSBOT','icspring camera'];window.calls=[];
 const m=navigator.mediaDevices; m.enumerateDevices=async()=>calls.length?cams.map((label,i)=>({kind:'videoinput',deviceId:String(i),label})):[];
 m.getUserMedia=async opt=>{
  const id=opt.video.deviceId?.exact||'0';calls.push(id);
  const c=document.createElement('canvas');c.width=640;c.height=360;
  const g=c.getContext('2d');setInterval(()=>g.fillRect(0,0,30,30),70);
  const s=c.captureStream(15),t=s.getVideoTracks()[0];Object.defineProperty(t,'label',{value:cams[id]});return s;
 };
});
await p.click('#camera');await p.waitForFunction(()=>devices.value==='2'&&video.readyState>=2);
assert(await p.evaluate(()=>calls.join()==='0,2'&&$('mountMode').value==='fixed'));
await p.selectOption('#devices','0');await p.waitForFunction(()=>$('camState').textContent.includes('Integrated'));
await p.evaluate(()=>{cams=[];navigator.mediaDevices.dispatchEvent(new Event('devicechange'))});
await p.waitForFunction(()=>devices.options.length===1&&devices.options[0].text==='Integrated Camera');
await p.evaluate(()=>{cams=['Integrated Camera','icspring camera'];navigator.mediaDevices.dispatchEvent(new Event('devicechange'))});
await p.waitForFunction(()=>devices.options.length===2);await p.selectOption('#devices','1');
await p.waitForFunction(()=>$('camState').textContent.includes('icspring'));
await p.evaluate(()=>stream.getVideoTracks()[0].dispatchEvent(new Event('ended')));
await p.click('#camera');await p.waitForFunction(()=>devices.value==='1'&&!$('camera').disabled);assert(!errors.length,errors.join());console.log('PASS USB priority, label fallback, empty list, change, reconnect');
}finally{await b.close()}})().catch(e=>{console.error(e);process.exitCode=1})