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
const usb=await b.newPage();
usb.setDefaultTimeout(7500);
usb.on('pageerror',e=>errors.push(e.message));
await usb.route('http://127.0.0.1:18473/',r=>r.fulfill({path:process.argv[3]||'D:/piARnoBuild/PianoChest.html',contentType:'text/html'}));
await usb.addInitScript(()=>{
 const m=navigator.mediaDevices;
 window.labels=['Integrated Camera (5986:212b)'];
 window.opened=[];
 m.enumerateDevices=async()=>labels.map((label,i)=>({kind:'videoinput',deviceId:String(i),label}));
 m.getUserMedia=async o=>{
  const k=o.video.deviceId.exact;opened.push(k);
  const c=document.createElement('canvas'),g=c.getContext('2d');
  setInterval(()=>g.fillRect(0,0,20,20),50);
  const s=c.captureStream(10);
  Object.defineProperty(s.getVideoTracks()[0],'label',{value:labels[window.wrong?0:k]});
  return s;
 };
});
await usb.goto('http://127.0.0.1:18473/#usb');
await usb.waitForFunction(()=>waitingUSB&&!stream);
assert(await usb.evaluate(()=>!opened.length&&!video.srcObject));
await usb.evaluate(()=>{window.wrong=true;labels.push('icspring camera (32e6:9211)');navigator.mediaDevices.dispatchEvent(new Event('devicechange'))});
await usb.waitForFunction(()=>opened.length&&waitingUSB&&!video.srcObject);
await usb.evaluate(()=>{window.wrong=false;navigator.mediaDevices.dispatchEvent(new Event('devicechange'))});
await usb.waitForFunction(()=>video.readyState>=2&&$('camState').textContent.includes('icspring'));
assert(await usb.evaluate(()=>devices.options.length===1&&opened.every(id=>id==='1')&&!devices.innerText.includes('Integrated')));
assert(!errors.length,errors.join());console.log('PASS USB only, no fallback, reject mismatched track, automatic reconnect');
}finally{await b.close()}})().catch(e=>{console.error(e);process.exitCode=1})