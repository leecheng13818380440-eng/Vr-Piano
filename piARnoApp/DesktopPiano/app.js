const layer=document.createElement('canvas'),brush=layer.getContext('2d');
const $=id=>document.getElementById(id), cv=$('c'), ctx=cv.getContext('2d'), video=$('video');
const data=new DataView(bytes.buffer), groups=groupNotes(bytes), judge=new Judge();
const segment=new Segment(), bars=waterfallData(bytes,groups);
let rotated=false, strikes=0, loopingUntil=0;
function refresh(){
 for(const [id,on,label] of [
  ['camState',!!stream,stream?simulated?'1　模拟画面':'1　取景 '+video.videoWidth+' × '+video.videoHeight:'1　摄像头未开启'],
  ['planeState',!!corners&&!Number.isInteger(align),align!==null?'2　正在对齐':corners?'2　已对齐':stream?'2　等待对齐':'2　虚拟键盘'],
  ['portState',!!port,port?'3　'+port.name:'3　等待钢琴']]){
   $(id).textContent=label;$(id).classList.toggle('ok',on);
 }
 $('rotate').hidden=!stream||simulated;$('undo').hidden=align===null||!points.length;
 $('a').textContent=segment.a===null?'A 起点':'A · 第 '+(segment.a+1)+' 组';
 $('b').textContent=segment.b===null?'B 终点':'B · 第 '+(segment.b+1)+' 组';
 $('b').disabled=$('clear').disabled=segment.a===null;
}
function indexAt(i){
 let l=0,r=groups.length;
 while(l<r){const m=(l+r)>>1;if(groups[m].stop<i)l=m+1;else r=m}
 return l;
}
function rewind(){
 group=segment.a??0;
 frame=group?Math.max(groups[group-1].stop+1,groups[group].stop-fps*.6):0;
 error=null;silence();loopingUntil=0;
}
function marker(){return Math.min(groups.length-1,indexAt(Math.floor(frame)))}
$('a').onclick=()=>{setPlay(false);segment.start(marker());refresh();msg('已设起点。拖动进度，点 B 终点。')};
$('b').onclick=()=>{
 setPlay(false);
 if(!segment.finish(marker()))return msg('终点需要在起点之后。');
 rewind();refresh();msg('已选好循环范围。点播放或开始跟练。');
};
$('clear').onclick=()=>{segment.clear();loopingUntil=0;refresh();msg('已取消循环。')};
$('speed').oninput=()=>{$('rate').textContent=$('speed').value+'%'};
let frame=0, group=0, playing=false, practice=false, error=null, correct=0, misses=0, now=0;
let stream=null, midi=null,port=null,align=null,points=[],corners=null,w=0,h=0,scale=1,rect,project;
$('wide').onclick=async()=>{
 try{if(document.fullscreenElement)await document.exitFullscreen();else await document.querySelector('main').requestFullscreen()}
 catch{msg('请用 F11 进入全屏。')}
};
document.onfullscreenchange=()=>{$('wide').textContent=document.fullscreenElement?'退出全屏':'全屏'};
const msg=t=>$('msg').textContent=t;
const fallback=[[.034,.41],[.966,.41],[.966,.72],[.034,.72]];
const pcm=new Int16Array(Uint8Array.from(atob('/*PCM*/'),c=>c.charCodeAt(0)).buffer);
let audio, samples=[], voices=new Map();
function audioInit(){
 if(!audio){
  audio=new AudioContext();
  for(let i=0;i<17;i++){
   let s=audio.createBuffer(1,52800,24000);
   s.copyToChannel(Float32Array.from(pcm.subarray(i*52800,(i+1)*52800),v=>v/110000),0);
   samples.push(s);
  }
 }
 audio.resume();
}
function release(n){
 const v=voices.get(n);if(!v)return;
 v.gain.gain.setTargetAtTime(0,audio.currentTime,.055);v.source.stop(audio.currentTime+.35);voices.delete(n);
}
function silence(){for(const n of voices.keys())release(n)}
function sound(i){
 if(!audio)return;
 for(let n=27;n<=100;n++){
  if(!bytes[4+i*400+312+n-21]){release(n);continue}
  if(voices.has(n))continue;
  const source=audio.createBufferSource(),gain=audio.createGain(),k=Math.min(16,Math.max(0,Math.round((n-42)/3)));
  source.buffer=samples[k];source.playbackRate.value=2**((n-42-3*k)/12);
  source.connect(gain).connect(audio.destination);source.start();voices.set(n,{source,gain});
 }
}
function setPlay(on){
 if(on&&stream&&!corners){msg('先对齐琴键，或关闭摄像头使用虚拟键盘。');return}
 if(on&&align!==null)return;
 if(on&&tracker&&!verified)return msg('请先恢复追踪。');
 if(on&&practice&&!port){msg('先连接钢琴并允许 MIDI 访问，再开始跟练。');return}
 if(on&&segment.outside(marker()))rewind();
 if(on&&!loopingUntil&&(frame>=last||(practice&&group===groups.length)))seek(0);
 playing=on;now=performance.now();$('play').textContent=on?'Ⅱ 暂停':practice?'▶ 开始跟练':'▶ 播放';
 if(!on)silence();else if(!practice){audioInit();sound(Math.floor(frame))}
}
function seek(i){
 setPlay(false);loopingUntil=0;frame=i;group=indexAt(i);
 if(group<0)group=groups.length;
 correct=misses=0;error=null;
}
function mode(p){
 practice=p;seek(Math.floor(frame));$('demo').classList.toggle('on',!p);$('practice').classList.toggle('on',p);
 msg(p?'跟练会停在目标键。和弦请在 120 毫秒内一起弹下。':'左手粉色，右手蓝色。金色键的指法暂不确定。');
 if(p&&!port)connect();
}
$('play').onclick=()=>setPlay(!playing);
$('reset').onclick=()=>{seek(0);rewind()};
$('demo').onclick=()=>mode(false);$('practice').onclick=()=>mode(true);
$('seek').oninput=e=>seek(+e.target.value);
document.onkeydown=e=>{if(e.code==='Space'&&!e.repeat&&!['SELECT','INPUT'].includes(e.target.tagName)){e.preventDefault();setPlay(!playing)}};
function listen({data:[s,n,v],timeStamp:t}){
 const op=s&240;if(op===176&&[120,123].includes(n)){judge.held.clear();return}
 if(op!==144&&op!==128)return;
 if(op===144&&v>0)$('lastNote').textContent='收到 '+pitch(n)+'　力度 '+v+'　共 '+(++strikes)+' 次';
 const current=groups[group], armed=!loopingUntil&&playing&&practice&&current&&frame>=current.stop;
 const state=judge.input(n,op===144&&v>0,t,armed?current.keys:null);
 if(state==='ok'){
  group++;correct++;error=null;
  if(segment.b!==null&&group>segment.b){loopingUntil=performance.now()+600;msg('本段完成，准备再弹一次。')}
  else if(group===groups.length){frame=last;setPlay(false);msg('全曲完成！可以拖动进度条再练一段。')}
  else msg('弹对了 · 继续');
 }else if(state==='wrong'){misses++;error={n,t:performance.now()};msg('刚才弹了 '+pitch(n)+'，请按亮起的琴键。')}
 else if(state==='extra'||state==='late')msg('松开琴键，再一起弹这个和弦。');
}
async function bind(){
 const input=[...midi.inputs.values()].find(p=>/Digital Piano|P-121|Yamaha/i.test(p.name)&&p.state==='connected');
 if(input&&input===port)return;
 if(port)port.onmidimessage=null;
 port=null;judge.held.clear();strikes=0;$('lastNote').textContent='按键检测　—';refresh();$('midi').classList.remove('live');$('midi').textContent='连接钢琴';
 if(practice)setPlay(false);
 if(!input){msg('未找到 P-121，请检查 USB TO HOST 连接。');return}
 await input.open();port=input;input.onmidimessage=listen;refresh();
 $('midi').classList.add('live');$('midi').textContent='● 钢琴已连接';msg('已连接 '+input.name+'，点击开始跟练。');
}
async function connect(){
 try{
  if(!midi)midi=await navigator.requestMIDIAccess({sysex:false});
  midi.onstatechange=()=>bind().catch(()=>msg('MIDI 端口忙，请先停止电脑上的 Wi-Fi 转发再重试。'));
  await bind();
 }catch{msg('请用 Edge 打开并允许 MIDI 访问，若端口忙，请先停止 Wi-Fi 转发。')}
}
$('midi').onclick=connect;
let simulated=false,animation=0;
let tracker=null,verified=false,refFrame=null,checkAt=0,lastVideo=-1;
const chest=()=>$('mountMode').value==='chest';
const snap=$('snap'),sample=document.createElement('canvas'),sampleCtx=sample.getContext('2d',{willReadFrequently:true});
const bounds=()=>chest()&&stream?$('span').value.split(',').map(Number):[28,100];
function status(t,warn=false){$('lock').textContent=t;$('lock').classList.toggle('warn',warn)}
function capture(){
 const width=640,height=Math.round(width*video.videoHeight/video.videoWidth);
 if(sample.width!==width||sample.height!==height){sample.width=width;sample.height=height}
 sampleCtx.setTransform(rotated?-1:1,0,0,rotated?-1:1,rotated?width:0,rotated?height:0);
 sampleCtx.drawImage(video,0,0,width,height);
 const src=sampleCtx.getImageData(0,0,width,height).data,gray=new Uint8Array(width*height);
 for(let i=0;i<gray.length;i++)gray[i]=(src[i*4]+2*src[i*4+1]+src[i*4+2])>>2;
 return gray;
}
function freeze(on){
 snap.hidden=!on;$('stage').classList.toggle('aim',on);
 if(!on){refFrame=null;return}
 refFrame=capture();snap.width=sample.width;snap.height=sample.height;
 snap.getContext('2d').drawImage(sample,0,0);
}
function resetTrack(){
 tracker=null;verified=false;freeze(false);
 $('span').hidden=!chest();$('simulate').hidden=!chest();
 status(chest()?'先移开双手，镜头向下，低音在左。点「对齐琴键」定格取景。':'固定机位 · 拍全 73 键，移动镜头后重新对齐。');
}
function track(t){
 if(!tracker||align!==null||!stream||t-checkAt<32)return;
 if(video.currentTime===lastVideo){
  if(t-checkAt>350&&verified){verified=false;setPlay(false);status('摄像头画面停顿，已暂停',true)}
  return;
 }
 checkAt=t;lastVideo=video.currentTime;
 const result=tracker.update(capture());
 if(!result){
  if(playing)setPlay(false);
  verified=false;status('追踪丢失 · 回到初始姿势，或重新对齐',true);
 }else{
  const recovered=!verified&&tracker.wasLost;
  verified=true;corners=result.plane;mapPlane();
  if(recovered)msg('已找回琴键。确认绿色按键位置后，再点击播放。');
  status((simulated?'模拟 · ':'')+'追踪中　'+result.score+'/6 区匹配　·　按中央 C 检查绿色高亮');
 }
 tracker.wasLost=!verified;
}
function resize(){
 const dpr=Math.min(2,devicePixelRatio||1);
 w=cv.clientWidth;h=cv.clientHeight;cv.width=w*dpr;cv.height=h*dpr;ctx.setTransform(dpr,0,0,dpr,0,0);
 layer.width=cv.width;layer.height=cv.height;brush.setTransform(dpr,0,0,dpr,0,0);
 const ratio=stream&&video.videoWidth?video.videoWidth/video.videoHeight:w/h;
 const W=Math.min(w,h*ratio),H=W/ratio;
 rect={x:(w-W)/2,y:(h-H)/2,W,H};
 mapPlane();
}
function mapPlane(){
 const [lo,hi]=bounds(),left=whites.indexOf(lo),count=whites.indexOf(hi)-left+1;
 const plane=projector((corners||fallback).map(([x,y])=>[rect.x+x*rect.W,rect.y+y*rect.H]));
 project=(x,y)=>plane((43*x-left)/count,y);
 scale=Math.max(4,Math.hypot(...project(.51,.6).map((n,i)=>n-project(.49,.6)[i]))/.86);
}
new ResizeObserver(resize).observe(cv);video.onloadedmetadata=resize;
function saveKey(){return 'p121-plane-'+stream.getVideoTracks()[0].getSettings().deviceId+'-'+video.videoWidth+'x'+video.videoHeight+(rotated?'-180':'')}
function stopCamera(){
 if(simulated){
  cancelAnimationFrame(animation);simulated=false;
  $('simulate').textContent='模拟晃动';$('span').disabled=$('mountMode').disabled=false;
  $('camera').textContent='开启摄像头';
 }
 resetTrack();
 if(stream)stream.getTracks().forEach(t=>t.stop());
 stream=null;video.srcObject=null;corners=null;align=null;points=[];
 $('align').disabled=true;$('align').textContent='对齐琴键';$('devices').hidden=true;$('camera').textContent='开启摄像头';
 rotated=false;video.style.transform='';$('stage').style.aspectRatio='';resize();refresh();
}
function loadPlane(){
 resetTrack();
 corners=null;align=null;points=[];
 video.style.transform=rotated?'rotate(180deg)':'';
 if(!chest())try{const saved=JSON.parse(localStorage.getItem(saveKey()));if(saved&&valid(saved))corners=saved}catch{}
 $('align').textContent=corners?'重新对齐':'对齐琴键';resize();refresh();
}
$('rotate').onclick=()=>{
 setPlay(false);rotated=!rotated;
 try{localStorage.setItem('angle-'+stream.getVideoTracks()[0].getSettings().deviceId,String(rotated))}catch{}
 loadPlane();msg(corners?'已恢复当前方向的对齐。':'请在当前方向重新对齐。');
};
$('undo').onclick=()=>{if(align>0){points.pop();align--;refresh()}};
$('mountMode').onchange=$('span').onchange=()=>{
 setPlay(false);if(stream)loadPlane();else resetTrack();
};
// A generated keyboard exercises the same camera, tracking and overlay pipeline.
$('simulate').onclick=async()=>{
 if(simulated){stopCamera();setPlay(false);msg('模拟已结束。点击开启摄像头试真琴。');return}
 setPlay(false);stopCamera();
 $('span').value='48,72';rotated=false;
 const demo=document.createElement('canvas'),pen=demo.getContext('2d');
 demo.width=960;demo.height=540;
 const start=performance.now();
 function paint(){
  const t=Math.max(0,(performance.now()-start-700)/1000);
  pen.fillStyle='#0c1522';pen.fillRect(0,0,960,540);
  pen.save();pen.translate(480+40*Math.sin(t*1.4),290+18*Math.sin(t*2));
  pen.rotate(.041*Math.sin(t));const z=1+.035*Math.sin(t);pen.scale(z,z);
  pen.fillStyle='#273446';pen.fillRect(-438,-124,876,248);
  for(let k=0;k<15;k++){pen.fillStyle='#e4eaf2';pen.fillRect(-404+k*54,-90,52,180)}
  for(let k=1;k<15;k++)if(k%7!==0&&k%7!==3){
   pen.fillStyle='#101524';pen.fillRect(-419+k*54,-90,28,116);
  }
  pen.restore();animation=requestAnimationFrame(paint);
 }
 paint();simulated=true;stream=demo.captureStream(30);video.srcObject=stream;
 $('span').disabled=$('mountMode').disabled=true;
 $('simulate').textContent='退出模拟';$('camera').textContent='切到真机';
 await video.play();if(!simulated)return;
 resize();
 const plane=[[75,200],[885,200],[885,380],[75,380]].map(([x,y])=>[x/960,y/540]);
 const gray=capture();tracker=new Chest(gray,sample.width,sample.height,plane,15);
 corners=plane;lastVideo=-1;verified=false;refresh();$('rotate').hidden=true;
 msg('模拟画面 · 可点播放看示范。切到真机后请重新对齐。');
};
async function camera(id){
 $('camera').disabled=true;
 stopCamera();setPlay(false);
 try{
  const open=id=>navigator.mediaDevices.getUserMedia({video:{width:{ideal:1920},height:{ideal:1080},...(id?{deviceId:{exact:id}}:{})},audio:false});
  let list=(await navigator.mediaDevices.enumerateDevices()).filter(d=>d.kind==='videoinput');
  stream=await open(id||list.find(d=>/OBSBOT/i.test(d.label))?.deviceId);
  list=(await navigator.mediaDevices.enumerateDevices()).filter(d=>d.kind==='videoinput');
  let best=list.find(d=>/OBSBOT/i.test(d.label));
  if(!id&&best&&stream.getVideoTracks()[0].getSettings().deviceId!==best.deviceId){
   stream.getTracks().forEach(t=>t.stop());stream=await open(best.deviceId);
  }
  video.srcObject=stream;await video.play();
  $('devices').replaceChildren(...list.map(d=>new Option(d.label,d.deviceId)));
  $('devices').value=stream.getVideoTracks()[0].getSettings().deviceId;
  $('devices').hidden=false;$('camera').textContent='关闭摄像头';$('align').disabled=false;
  stream.getVideoTracks()[0].onended=()=>{stopCamera();msg('摄像头已断开，可重新开启。')};
  try{rotated=localStorage.getItem('angle-'+$('devices').value)==='true'}catch{}
  loadPlane();
  $('stage').style.aspectRatio=video.videoWidth+'/'+video.videoHeight;resize();
  msg(chest()?'选择镜头中能拍全的音域，移开双手再定格。':corners?'已恢复对齐。移动镜头后请重新对齐。':'请拍全琴键，点击「对齐琴键」。');
 }catch{stopCamera();msg('请允许 Edge 使用摄像头，确认摄像头没有被其他软件占用。')}finally{$('camera').disabled=false}
}
$('camera').onclick=()=>stream&&!simulated?stopCamera():camera();$('devices').onchange=e=>camera(e.target.value);
$('align').onclick=()=>{
 setPlay(false);points=[];align=align===null?0:null;
 $('align').textContent=align===null?'对齐琴键':'取消对齐';
 freeze(chest()&&align!==null);refresh();if(align===null)return msg('已取消对齐。');
 msg('按实际音高找左右，后沿靠谱架，前沿靠琴凳。只框白键区域。');
};
cv.onclick=e=>{
 if(align===null)return;
 let x=(e.offsetX-rect.x)/rect.W,y=(e.offsetY-rect.y)/rect.H;
 if(x<0||x>1||y<0||y>1)return;
 points.push([x,y]);align++;refresh();
 if(align===4){
  if(!valid(points)){points=[];align=0;refresh();msg('四角顺序不正确，请重新点击。');return}
  if(chest()){
   const [lo,hi]=bounds();
   if(points[0][0]>=points[1][0]||points[0][1]>=points[3][1]){
    points=[];align=0;refresh();msg('低音放左边，琴凳在下方。需要时点旋转再对齐。');return;
   }
   try{
    const next=new Chest(refFrame,sample.width,sample.height,points,whites.indexOf(hi)-whites.indexOf(lo)+1);
    if(next.quality(refFrame,next.origin)<4)throw Error('未找到足够的黑白键，移开双手再试');
    tracker=next;verified=false;lastVideo=-1;
   }catch(e){points=[];align=0;refresh();msg(e.message+'。可取消后重新取景。');return}
   freeze(false);
  }
  corners=points;align=null;$('align').textContent='重新对齐';resize();
  if(!chest())try{localStorage.setItem(saveKey(),JSON.stringify(corners))}catch{}
  refresh();
  if(project(.5,1)[1]<project(.5,0)[1])return msg('琴键朝向颠倒。请旋转 180° 后重新对齐，便于显示瀑布流。');
  if(Math.min(project(0,0)[1],project(1,0)[1])<60)return msg('对齐成功。琴键上方空间有限，建议调整镜头给瀑布流留出空间。');
  msg('按画面中选定的两端白键和中央 C，检查绿色高亮是否跟手。');
 }
};
window.addEventListener('pagehide',()=>{stopCamera();silence();if(port)port.close()});
document.onvisibilitychange=()=>{if(document.hidden)setPlay(false)};
const colors=['#ff599a','#43cfff'];
function path(p,fill,stroke,width=1){
 ctx.beginPath();p.forEach(([x,y],i)=>i?ctx.lineTo(x,y):ctx.moveTo(x,y));
 if(fill){ctx.closePath();ctx.fillStyle=fill;ctx.fill()}
 if(stroke){ctx.lineWidth=width;ctx.strokeStyle=stroke;ctx.stroke()}
}
function text(t,[x,y],fg,size){
 ctx.font='bold '+size+'px Arial';ctx.textAlign='center';ctx.textBaseline='middle';ctx.fillStyle=fg;ctx.fillText(t,x,y);
}
function finger(n,i){return bytes[4+i*400+312+n-21]}
function hand(side,i,lit){
 const p=[];
 for(let j=0;j<26;j++){
  const addr=4+i*400+156*side+j*6;
  const x=center(60)+data.getInt16(addr,true)/236;
  const y=.5+data.getInt16(addr+4,true)/1360;
  const q=project(x/43,y);
  q[1]-=data.getInt16(addr+2,true)*scale*.001;
  p.push(q);
 }
 for(const [f,n] of lit){
  if(!f||f>10||Math.floor((f-1)/5)!==side)continue;
  const tip=5*((f-1)%5+1),x=center(n)/43;
  const originalZ=.5+data.getInt16(4+i*400+156*side+tip*6+4,true)/1360;
  const at=project(x,black(n)?Math.min(.59,Math.max(.12,originalZ)):Math.min(.95,Math.max(.7,originalZ)));
  for(let axis=0;axis<2;axis++){
   const shift=at[axis]-p[tip][axis];
   p[tip-1][axis]+=shift*.57;p[tip-2][axis]+=shift*.2;p[tip][axis]=at[axis];
  }
 }
 const col=colors[side],alpha=+$('opacity').value/100;
 brush.clearRect(0,0,w,h);brush.lineCap='round';brush.lineJoin='round';
 const line=(q,size,color)=>{
  brush.beginPath();brush.moveTo(...q[0]);
  for(let j=1;j<q.length-1;j++)brush.quadraticCurveTo(...q[j],(q[j][0]+q[j+1][0])/2,(q[j][1]+q[j+1][1])/2);
  brush.lineTo(...q.at(-1));brush.strokeStyle=color;brush.lineWidth=scale*size;brush.stroke();
 };
 const fill=brush.createLinearGradient(p[0][0],p[0][1]-scale*2,p[1][0],p[1][1]+scale*1.3);
 fill.addColorStop(0,col);fill.addColorStop(.75,col+'da');fill.addColorStop(1,col+'00');
 brush.fillStyle=fill;brush.beginPath();
 for(const j of [2,7,12,17,22])brush.lineTo(...p[j]);
 brush.lineTo(p[1][0]+(side?1:-1)*scale*.83,p[1][1]+scale);
 brush.lineTo(p[1][0]-(side?1:-1)*scale*.83,p[1][1]+scale);
 brush.closePath();brush.fill();
 for(let f=1;f<=5;f++)line(p.slice(5*f-3,5*f+1),f===1?.82:f===5?.57:.68,col);
 ctx.save();ctx.lineJoin='round';ctx.lineCap='round';ctx.globalAlpha=alpha*.69;ctx.drawImage(layer,0,0,w,h);ctx.globalAlpha=alpha;
 for(let f=1;f<=5;f++)if(lit.has(f+side*5)){
  const q=p.slice(5*f-3,5*f+1);
  path(q,null,'#fff',scale*.76);path(q,null,col,scale*.55);
 }
 ctx.restore();
}
function waterfall(){
 // Use the rear key edge as the strike line even on a tilted camera image.
 const start=indexAt(frame),horizon=2.4*fps;
 const [lo,hi]=bounds(),L=whites.indexOf(lo)/43,R=(whites.indexOf(hi)+1)/43;
 const top=Math.min(project(L,0)[1],project(R,0)[1]);
 const height=Math.min(h*.45,top-12);
 if(height<24||project(.5,1)[1]<project(.5,0)[1])return;
 ctx.save();ctx.lineCap='round';
 path([project(L,0),project(R,0)],null,'#b8fff4',2);
 for(let j=start;j<groups.length&&(segment.b===null||j<=segment.b)&&groups[j].stop-frame<horizon;j++){
  const g=groups[j],distance=(g.stop-frame)/horizon;
  const y=height*distance;
  ctx.globalAlpha=Math.min(1,(1-distance)*5);
  const at=n=>{const [x,v]=project(center(n)/43,0);return [x,v-y]};
  if(g.keys.length>1)path(g.keys.filter(n=>n>=lo&&n<=hi).map(at),null,'#ffd57b',j===start?2:1);
  for(const {n,end,f} of bars[j]){
   if(n<lo||n>hi)continue;
   const [x,v]=at(n),width=scale*(black(n)?.34:.51);
   const len=Math.min(height-y,Math.max(4,(end-g.stop)*height/horizon-2));
   ctx.fillStyle=f>10||!f?'#ffcd56':colors[f>5?1:0];
   ctx.beginPath();ctx.roundRect(x-width/2,v-len,width,len,Math.min(4,width/2));ctx.fill();
   if(len>15&&width>=10&&f>0&&f<=10)text(String((f-1)%5+1),[x,v-8],'#071825',11);
  }
 }
 ctx.restore();
}
function draw(i){
 ctx.clearRect(0,0,w,h);cv.style.cursor=align===null?'default':'crosshair';
 if(align!==null){
  const [lo,hi]=bounds();
  const labels=['左端 '+pitch(lo)+' 左后角','右端 '+pitch(hi)+' 右后角','右端 '+pitch(hi)+' 右前角','左端 '+pitch(lo)+' 左前角'];
  $('message').textContent=chest()?'已定格　'+(align+1)+'/4　点 '+labels[align]:(align+1)+'/4　点'+['最低白键左后角','最高白键右后角','最高白键右前角','最低白键左前角'][align];
  const pts=points.map(([x,y])=>[rect.x+x*rect.W,rect.y+y*rect.H]);
  path(pts,null,'#68ffcf',3);
  for(const [x,y] of pts){ctx.beginPath();ctx.arc(x,y,6,0,7);ctx.fillStyle='#68ffcf';ctx.fill()}
  return;
 }
 const target=practice&&!loopingUntil?groups[group]:null,wait=target&&frame>=target.stop;
 const active=practice?(wait?target.keys:[]):notes.filter(n=>finger(n,i));
 const lit=new Map(active.map(n=>[finger(n,i),n]));
 $('message').textContent=loopingUntil?'准备再弹一次':stream&&!corners?'请先点「对齐琴键」':frame>=last?'本轮完成':wait?'请弹　'+active.map(pitch).join('  +  '):practice?'下一组　'+(target?.keys||[]).map(pitch).join('  +  '):active.length?active.map(pitch).join('　'):'月光　·　真人示范';
 $('score').textContent=practice?'完成 '+correct+' 组　错键 '+misses+' 次':'';
 if(stream&&!corners)return;
 if(tracker&&!verified){$('message').textContent='定位中 · 暂时隐藏提示';return}
 const [lo,hi]=bounds();
 const expected=target?.keys||active;
 if(expected.some(n=>n<lo||n>hi))$('message').textContent+='　'+(expected.some(n=>n<lo)?'← 低音在框外 ':'')+(expected.some(n=>n>hi)?'高音在框外 →':'');
 ctx.save();ctx.beginPath();ctx.rect(rect.x,rect.y,rect.W,rect.H);ctx.clip();
 if($('falls').checked)waterfall();
 const pt=(x,y)=>project(x/43,y);
 for(const n of [...whites,...notes.filter(black)]){
  if(n<lo||n>hi)continue;
  const b=black(n),x=center(n),dx=b?.225:.482,depth=b?.66:1;
  const f=finger(n,i),on=active.includes(n),wrong=practice&&error?.n===n&&performance.now()-error.t<450;
  const ink=wrong?'#ff473b':judge.held.has(n)?'#52ebad':on?f>10||!f?'#ffcd56':colors[f>5?1:0]:stream?(b?'#07182f44':'#dbf3ff17'):(b?'#142034':'#dee7f1');
  path([pt(x-dx,0),pt(x+dx,0),pt(x+dx,depth),pt(x-dx,depth)],ink,stream?'#8de4f787':'#091522',1);
  if(!b&&n%12===0)text(pitch(n),pt(x,.916),stream?'white':'#34516a',Math.max(10,scale*.37));
 }
 for(const n of active){
  if(n<lo||n>hi)continue;
  const f=finger(n,i);if(!f||f>10)continue;
  const q=pt(center(n),0);q[1]-=scale*(black(n)?1.6:.68);
  ctx.beginPath();ctx.arc(...q,scale*.54,0,7);ctx.fillStyle=colors[f>5?1:0];ctx.fill();
  text(String((f-1)%5+1),q,'#081626',scale*.72);
 }
 if(playing||frame>0){
  const left=whites.indexOf(lo)/43,right=(whites.indexOf(hi)+1)/43;
  path([project(left,0),project(right,0),project(right,1),project(left,1)],null,null);
  if(tracker)ctx.clip();
  hand(0,i,lit);hand(1,i,lit);
 }
 ctx.restore();
}
function clock(i){const n=Math.floor(i/fps);return Math.floor(n/60)+':'+String(n%60).padStart(2,'0')}
function loop(t){
 track(t);
 if(playing&&loopingUntil&&t>=loopingUntil){rewind();if(!practice)sound(Math.floor(frame))}
 if(playing&&!loopingUntil){
  const before=Math.floor(frame);
  frame=Math.min(last,frame+Math.max(0,Math.min(100,t-now))*fps*(+$('speed').value)/100000);
  if(practice&&group<groups.length)frame=Math.min(frame,groups[group].stop);
  if(!practice){
   const end=segment.endFrame(groups);
   for(let j=before+1;j<=frame&&j<end;j++)sound(j);
   if(frame>=end){frame=groups[segment.b].stop;loopingUntil=t+400;silence()}
  }
  if(frame>=last&&!loopingUntil)setPlay(false);
 }
 now=t;$('seek').value=Math.floor(frame);$('time').textContent=clock(frame)+' / '+clock(last);
 draw(Math.floor(frame));requestAnimationFrame(loop);
}
resize();requestAnimationFrame(loop);
