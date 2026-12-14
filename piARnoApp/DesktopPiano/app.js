const layer=document.createElement('canvas'),brush=layer.getContext('2d');
const $=id=>document.getElementById(id), cv=$('c'), ctx=cv.getContext('2d'), video=$('video');
const data=new DataView(bytes.buffer), groups=groupNotes(bytes), judge=new Judge();
let frame=0, group=0, playing=false, practice=false, error=null, correct=0, misses=0, now=0;
let stream=null, midi=null,port=null,align=null,points=[],corners=null,w=0,h=0,scale=1,rect,project;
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
 if(on&&practice&&!port){msg('先连接钢琴并允许 MIDI 访问，再开始跟练。');return}
 if(on&&(frame>=last||(practice&&group===groups.length)))seek(0);
 playing=on;now=performance.now();$('play').textContent=on?'Ⅱ 暂停':practice?'▶ 开始跟练':'▶ 播放';
 if(!on)silence();else if(!practice){audioInit();sound(Math.floor(frame))}
}
function seek(i){
 setPlay(false);frame=i;group=groups.findIndex(g=>g.stop>=i);
 if(group<0)group=groups.length;
 correct=misses=0;error=null;
}
function mode(p){
 practice=p;seek(0);$('demo').classList.toggle('on',!p);$('practice').classList.toggle('on',p);
 msg(p?'跟练会停在目标键。和弦请在 120 毫秒内一起弹下。':'左手粉色，右手蓝色。金色键的指法暂不确定。');
 if(p&&!port)connect();
}
$('play').onclick=()=>setPlay(!playing);
$('reset').onclick=()=>seek(0);
$('demo').onclick=()=>mode(false);$('practice').onclick=()=>mode(true);
$('seek').oninput=e=>seek(+e.target.value);
document.onkeydown=e=>{if(e.code==='Space'&&!e.repeat&&!['SELECT','INPUT'].includes(e.target.tagName)){e.preventDefault();setPlay(!playing)}};
function listen({data:[s,n,v],timeStamp:t}){
 const op=s&240;if(op===176&&[120,123].includes(n)){judge.held.clear();return}
 if(op!==144&&op!==128)return;
 const current=groups[group], armed=playing&&practice&&current&&frame>=current.stop;
 const state=judge.input(n,op===144&&v>0,t,armed?current.keys:null);
 if(state==='ok'){
  group++;correct++;error=null;
  if(group===groups.length){frame=last;setPlay(false);msg('全曲完成！可以拖动进度条再练一段。')}
  else msg('弹对了 · 继续');
 }else if(state==='wrong'){misses++;error={n,t:performance.now()};msg('刚才弹了 '+pitch(n)+'，请按亮起的琴键。')}
 else if(state==='extra'||state==='late')msg('松开琴键，再一起弹这个和弦。');
}
async function bind(){
 const input=[...midi.inputs.values()].find(p=>/Digital Piano|P-121|Yamaha/i.test(p.name)&&p.state==='connected');
 if(input&&input===port)return;
 if(port)port.onmidimessage=null;
 port=null;judge.held.clear();$('midi').classList.remove('live');$('midi').textContent='连接钢琴';
 if(!input){if(practice)setPlay(false);msg('未找到 P-121，请检查 USB TO HOST 连接。');return}
 await input.open();port=input;input.onmidimessage=listen;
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
function resize(){
 const dpr=Math.min(2,devicePixelRatio||1);
 w=cv.clientWidth;h=cv.clientHeight;cv.width=w*dpr;cv.height=h*dpr;ctx.setTransform(dpr,0,0,dpr,0,0);
 layer.width=cv.width;layer.height=cv.height;brush.setTransform(dpr,0,0,dpr,0,0);
 const ratio=stream&&video.videoWidth?video.videoWidth/video.videoHeight:w/h;
 const W=Math.min(w,h*ratio),H=W/ratio;
 rect={x:(w-W)/2,y:(h-H)/2,W,H};
 project=projector((corners||fallback).map(([x,y])=>[rect.x+x*W,rect.y+y*H]));
 scale=Math.max(4,Math.hypot(...project(.51,.6).map((n,i)=>n-project(.49,.6)[i]))/.86);
}
new ResizeObserver(resize).observe(cv);video.onloadedmetadata=resize;
function saveKey(){return 'p121-plane-'+stream.getVideoTracks()[0].getSettings().deviceId+'-'+video.videoWidth+'x'+video.videoHeight}
function stopCamera(){
 if(stream)stream.getTracks().forEach(t=>t.stop());
 stream=null;video.srcObject=null;corners=null;align=null;points=[];
 $('align').disabled=true;$('align').textContent='对齐琴键';$('devices').hidden=true;$('camera').textContent='开启摄像头';
 $('stage').style.aspectRatio='';resize();
}
async function camera(id){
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
  try{const saved=JSON.parse(localStorage.getItem(saveKey()));if(saved&&valid(saved))corners=saved}catch{}
  $('stage').style.aspectRatio=video.videoWidth+'/'+video.videoHeight;resize();
  msg(corners?'已恢复对齐。移动镜头后请重新对齐。':'请拍全琴键，点击「对齐琴键」。');
 }catch{stopCamera();msg('请允许 Edge 使用摄像头，确认摄像头没有被其他软件占用。')}
}
$('camera').onclick=()=>stream?stopCamera():camera();$('devices').onchange=e=>camera(e.target.value);
$('align').onclick=()=>{
 setPlay(false);points=[];align=align===null?null:0;
 $('align').textContent=align===null?'对齐琴键':'取消对齐';
 msg('按实际音高找左右，后沿靠谱架，前沿靠琴凳。只框白键区域。');
};
cv.onclick=e=>{
 if(align===null)return;
 let x=(e.offsetX-rect.x)/rect.W,y=(e.offsetY-rect.y)/rect.H;
 if(x<0||x>1||y<0||y>1)return;
 points.push([x,y]);align++;
 if(align===4){
  if(!valid(points)){points=[];align=0;msg('四角顺序不正确，请重新点击。');return}
  corners=points;align=null;$('align').textContent='重新对齐';resize();
  try{localStorage.setItem(saveKey(),JSON.stringify(corners))}catch{}
  msg('已对齐，检查中央 C 和两端。位置有偏差可重新对齐。');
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
function draw(i){
 ctx.clearRect(0,0,w,h);cv.style.cursor=align===null?'default':'crosshair';
 if(align!==null){
  $('message').textContent=(align+1)+'/4　点'+['最低白键左后角','最高白键右后角','最高白键右前角','最低白键左前角'][align];
  const pts=points.map(([x,y])=>[rect.x+x*rect.W,rect.y+y*rect.H]);
  path(pts,null,'#68ffcf',3);
  for(const [x,y] of pts){ctx.beginPath();ctx.arc(x,y,6,0,7);ctx.fillStyle='#68ffcf';ctx.fill()}
  return;
 }
 const target=practice?groups[group]:null,wait=target&&frame>=target.stop;
 const active=practice?(wait?target.keys:[]):notes.filter(n=>finger(n,i));
 const lit=new Map(active.map(n=>[finger(n,i),n]));
 $('message').textContent=stream&&!corners?'请先点「对齐琴键」':frame>=last?'本轮完成':wait?'请弹　'+active.map(pitch).join('  +  '):practice?'下一组　'+(target?.keys||[]).map(pitch).join('  +  '):active.length?active.map(pitch).join('　'):'月光　·　真人示范';
 $('score').textContent=practice?'完成 '+correct+' 组　错键 '+misses+' 次':'';
 if(stream&&!corners)return;
 const pt=(x,y)=>project(x/43,y);
 for(const n of [...whites,...notes.filter(black)]){
  const b=black(n),x=center(n),dx=b?.225:.482,depth=b?.66:1;
  const f=finger(n,i),on=active.includes(n),wrong=practice&&error?.n===n&&performance.now()-error.t<450;
  const ink=wrong?'#ff473b':judge.held.has(n)?'#52ebad':on?f>10||!f?'#ffcd56':colors[f>5?1:0]:stream?(b?'#07182f44':'#dbf3ff17'):(b?'#142034':'#dee7f1');
  path([pt(x-dx,0),pt(x+dx,0),pt(x+dx,depth),pt(x-dx,depth)],ink,stream?'#8de4f787':'#091522',1);
  if(!b&&n%12===0)text(pitch(n),pt(x,.916),stream?'white':'#34516a',Math.max(10,scale*.37));
 }
 for(const n of active){
  const f=finger(n,i);if(!f||f>10)continue;
  const q=pt(center(n),0);q[1]-=scale*(black(n)?1.6:.68);
  ctx.beginPath();ctx.arc(...q,scale*.54,0,7);ctx.fillStyle=colors[f>5?1:0];ctx.fill();
  text(String((f-1)%5+1),q,'#081626',scale*.72);
 }
 hand(0,i,lit);hand(1,i,lit);
}
function clock(i){const n=Math.floor(i/fps);return Math.floor(n/60)+':'+String(n%60).padStart(2,'0')}
function loop(t){
 if(playing){
  const before=Math.floor(frame);
  frame=Math.min(last,frame+Math.min(100,t-now)*fps*(+$('speed').value)/1000);
  if(practice&&group<groups.length)frame=Math.min(frame,groups[group].stop);
  if(!practice)for(let j=before+1;j<=frame;j++)sound(j);
  if(frame>=last)setPlay(false);
 }
 now=t;$('seek').value=Math.floor(frame);$('time').textContent=clock(frame)+' / '+clock(last);
 draw(Math.floor(frame));requestAnimationFrame(loop);
}
resize();requestAnimationFrame(loop);
