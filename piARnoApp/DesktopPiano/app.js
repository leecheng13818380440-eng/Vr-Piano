const layer=document.createElement('canvas'),brush=layer.getContext('2d');
const $=id=>document.getElementById(id), cv=$('c'), ctx=cv.getContext('2d'), video=$('video');
let data=new DataView(bytes.buffer), judge=new Judge();
const segment=new Segment();let {tracks,owner}=splitHands(bytes,groupNotes(bytes));
let part='both', {groups,bars}=tracks.both;
let loopStart=null,loopEnd=null;
let audit=null,reading=null,nextCheck=0,corrections=0;
const historyLog=[];
let lastEvent='',lastSample=-Infinity;
function logTracking(event,score=null){
 const time=performance.now();
 if(lastEvent===event&&time-lastSample<250)return;
 lastEvent=event;lastSample=time;
 historyLog.push({time:new Date().toISOString(),event,score,range:bounds(),held:judge.held.size,
  corners:corners?.map(p=>p.map(v=>+v.toFixed(5))),lost:tracker?.lost??0,
  maxKeys:reading?+reading.max.toFixed(3):null,corrections});
 if(historyLog.length>600)historyLog.shift();
 if($('diagnostics').open)showHistory();
}
function showHistory(){
 $('recent').textContent=historyLog.slice(-12).map(r=>r.time+' '+r.event+' 匹配 '+(r.score??'—')+' 失锁帧 '+r.lost+' 最大复测偏差 '+(r.maxKeys??'—')).join('\n');
}
$('diagnostics').ontoggle=showHistory;
$('exportTrack').onclick=()=>{
 const a=document.createElement('a');
 a.href=URL.createObjectURL(new Blob([JSON.stringify(historyLog)],{type:'application/json'}));
 a.download='piARno-track-'+Date.now()+'.json';a.click();
 setTimeout(()=>URL.revokeObjectURL(a.href),5000);
};
function clearReading(){
 reading=null;$('accuracy').textContent='';
}
function endAudit(){
 audit=null;
 $('verify').textContent='核对八度';$('sweep').textContent='逐键核对';
}
function beginAudit(full){
 if(audit){endAudit();msg('已退出核对。');return}
 if(!port||!verified||!corners)return msg('请先连接钢琴，等镜头识别到琴键。');
 setPlay(false);
 const [lo,hi]=bounds(),mid=12*Math.round((lo+hi)/24);
 const targets=full?notes.filter(n=>n>=lo&&n<=hi):[mid,mid+4,mid-3];
 audit={targets,played:[],full,warning:''};
 $(full?'sweep':'verify').textContent='结束核对';
 msg('请按蓝色标记正下方的实体键，每次只按一个，松开后再继续。');
}
$('verify').onclick=()=>beginAudit(false);
$('sweep').onclick=()=>beginAudit(true);
function auditNote(n){
 if(!verified||tracker?.lost||!corners||judge.held.size!==1)return;
 const {targets,played,full}=audit,expected=targets[played.length];
 if(full&&n!==expected){
  audit.warning='收到 '+pitch(n)+'，预期 '+pitch(expected)+' · 请重试';return;
 }
 played.push(n);audit.warning='';
 if(played.length!==targets.length)return;
 const [lo,hi]=bounds(),delta=octaveCheck(targets,played,lo,hi);
 endAudit();
 if(full)return msg('当前范围 '+played.length+' 键 MIDI 核对完成。画面偏差请查看上方复测值。');
 if(delta===null)return msg('三键结果不一致或超出琴键范围，保留原设置。请按蓝色标记重试。');
 if(delta){shift+=delta;clearReading();mapPlane();refresh()}
 msg((delta?'已修正 '+delta/12+' 个八度':'三键音高一致')+' · 当前 '+bounds().map(pitch).join(' – '));
}
function recheck(t,gray,stable){
 if(!stable||judge.held.size){
  nextCheck=t+320;
  reading=null;
  $('accuracy').textContent='等待露出键缝';
  return;
 }
 if(t<nextCheck)return;
 nextCheck=t+820;
 const [lo,hi]=bounds(),w=sample.width,h=sample.height;
 const fresh=findKeyboard(gray,w,h,lo,hi);
 const current=checkGeometry(reference,corners,fresh,w,h,lo,hi);
 if(!current){
  clearReading();$('accuracy').textContent='键缝不足 · 暂无复测值';return;
 }
 const prior=reading;
 reading=current;
 const fmt=v=>Math.round(v*100)+'%';
 $('accuracy').textContent='复测 '+current.errors.size+'/'+(hi-lo+1)+' 键 · 偏差中位/最大 '+fmt(current.median)+' / '+fmt(current.max)+' 白键宽';
 if(audit||fresh.keys.size<hi-lo+1-(whites.indexOf(hi)-whites.indexOf(lo)+1)||!correctionReady(prior,current,hi-lo+1))return;
 const next=new Chest(gray,w,h,fresh,whites.indexOf(hi)-whites.indexOf(lo)+1);
 if(next.quality(gray,next.origin)!==6)return;
 next.lastGood=t;reference=corners=fresh;tracker=chest()?next:null;
 mapPlane();reading=null;nextCheck=t+2000;
 $('accuracy').textContent='已自动纠偏 '+(++corrections)+' 次 · 等待复测';
}
let rotated=false, strikes=0, loopingUntil=0;
const savedFront=/*FRONT_GEOMETRY*/null;
let fromPhoto=false;
$('preset').onclick=()=>{
 if(!front()||!stream||!savedFront)return;
 setPlay(false);resetTrack();
 const plane=savedFront.points.map(p=>p.slice());
 plane.keys=new Map(savedFront.keys);plane.seams=savedFront.seams;
 reference=corners=plane;verified=true;fromPhoto=true;
 mapPlane();refresh();status('截图机位 · 请弹中央 C 和两端核对，镜头动过请重新识别',true);
 showRange();
};
function refresh(){
 $('preset').hidden=!front()||!stream||!savedFront;
 if(frontLaunch)document.title='piARno · 正面对拍 · 练习室'+(!front()?'':!stream?' · 等待相机':fromPhoto?' · 截图机位待核对':corners?' · 73 键已定位':' · 正在找琴键');
 for(const [id,on,label] of [
  ['camState',!!stream,stream?simulated?'1　模拟画面':'1　'+(stream.getVideoTracks()[0]?.label||'取景')+'　'+video.videoWidth+' × '+video.videoHeight:'1　摄像头未开启'],
  ['planeState',!!corners,fromPhoto?'2　截图机位待核对':corners?'2　已对齐':stream?'2　自动识别中':'2　虚拟键盘'],
  ['portState',!!port,port?'3　'+port.name:'3　等待钢琴']]){
   $(id).textContent=label;$(id).classList.toggle('ok',on);
 }
 $('verify').hidden=$('sweep').hidden=!corners||simulated;
 if(!corners||!port)endAudit();
 $('rotate').hidden=!stream||simulated||front();$('lower').hidden=$('higher').hidden=!corners||!chest();
 const [low,high]=bounds();
 $('rangeState').textContent=stream&&corners?pitch(low)+' – '+pitch(high)+' · '+(high-low+1)+' 键':'';
 $('align').textContent=needsCenter?'已回中央 C':'重新识别';
 $('lower').disabled=low-12<28;$('higher').disabled=high+12>100;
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
$('a').onclick=()=>{setPlay(false);segment.start(marker());loopStart=groups[segment.a].stop;loopEnd=null;refresh();msg('已设起点。拖动进度，点 B 终点。')};
$('b').onclick=()=>{
 setPlay(false);
 if(!segment.finish(marker()))return msg('终点需要在起点之后。');
 loopEnd=groups[segment.b].stop;rewind();refresh();msg('已选好循环范围。点播放或开始跟练。');
};
$('clear').onclick=()=>{segment.clear();loopStart=loopEnd=null;loopingUntil=0;refresh();msg('已取消循环。')};
$('speed').oninput=()=>{$('rate').textContent=$('speed').value+'%'};
let frame=0, group=0, playing=false, practice=false, error=null, correct=0, misses=0, now=0;
let stream=null, midi=null,port=null,corners=null,w=0,h=0,scale=1,rect,project;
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
 for(let n=28;n<=100;n++){
  if(!finger(n,i)){release(n);continue}
  if(voices.has(n))continue;
  const source=audio.createBufferSource(),gain=audio.createGain(),k=Math.min(16,Math.max(0,Math.round((n-42)/3)));
  source.buffer=samples[k];source.playbackRate.value=2**((n-42-3*k)/12);
  source.connect(gain).connect(audio.destination);source.start();voices.set(n,{source,gain});
 }
}
function setPlay(on){
 if(on&&audit)endAudit();
 if(on&&freeMode){mode(true);return}
 if(on&&$('beat').checked)audioInit();
 if(on&&stream&&!corners){msg('请等待自动识别，或关闭摄像头使用虚拟键盘。');return}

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
 correct=misses=omissions=graded=clean=0;dirty=false;hits.clear();error=null;
}
function choosePart(key){
 if(key===part)return;
 cancelAudition();
 const track=tracks[key];
 const a=loopStart===null?null:track.groups.findIndex(g=>g.stop>=loopStart);
 const b=loopEnd===null?null:track.groups.findLastIndex(g=>g.stop<=loopEnd);
 if(a===-1||(b!==null&&a>b))return msg('选定范围没有这一手的音，请扩大范围或清除循环。');
 endAudit();part=key;({groups,bars}=track);
 segment.a=a;segment.b=b;
 seek(Math.floor(frame));loadRun();refresh();
 for(const button of $('hands').children)button.setAttribute('aria-pressed',String(button.dataset.part===key));
 msg(({left:'左手',right:'右手',both:'双手'})[part]+' · 共 '+groups.length+' 组，已暂停。'+(practice?'按开始跟练。':'按播放听示范。'));
}
for(const button of $('hands').children)button.onclick=()=>choosePart(button.dataset.part);
function mode(p){
 freeMode=false;cancelAudition();
 $('free').classList.remove('on');$('audition').hidden=!p;
 practice=p;seek(Math.floor(frame));$('demo').classList.toggle('on',!p);$('practice').classList.toggle('on',p);
 msg(p&&flow?'连续演奏 · 错音和漏音会自动记录。':p?'跟练会停在目标键。和弦请在 120 毫秒内一起弹下。':'左手粉色，右手蓝色。金色键的指法暂不确定。');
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
 const repeated=judge.held.has(n);
 const state=judge.input(n,op===144&&v>0,t,armed&&!flow?current.keys:null);
 if(audit){if(!repeated&&op===144&&v>0)auditNote(n);return}
 if(flow&&playing&&practice&&!loopingUntil&&current&&!repeated&&op===144&&v>0){flowStrike(n,t);return}
 if(state==='ok'){
  correct++;error=null;finishGroup();
 }else if(state==='wrong'){misses++;markMiss(group);error={n,t:performance.now()};msg('刚才弹了 '+pitch(n)+'，请按亮起的琴键。')}
 else if(state==='extra'||state==='late'){markMiss(group);msg('松开琴键，再一起弹这个和弦。')}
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
let simulated=false,animation=0,savedSpan;
let windowNotes=[48,72],nextPan=0,panAttempt=0,needsCenter=false;
const autoRange=()=>chest()&&$('span').value==='auto';
let reference=null,layout=null;
let tracker=null,verified=false,candidate=null,shift=0,checkAt=0,lastVideo=-1;
const front=()=>$('mountMode').value==='front';
const chest=()=>$('mountMode').value==='chest';
const sample=document.createElement('canvas'),sampleCtx=sample.getContext('2d',{willReadFrequently:true});
const bounds=()=>chest()&&stream?(autoRange()?windowNotes:$('span').value.split(',').map(Number)).map(n=>n+shift):[28,100];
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
function resetTrack(){
 fromPhoto=false;
 endAudit();clearReading();corrections=0;
 windowNotes=[48,72];nextPan=0;panAttempt=0;needsCenter=false;
 reference=null;tracker=null;verified=false;candidate=null;shift=0;lastVideo=-1;checkAt=0;
 $('span').hidden=!chest();$('simulate').hidden=!chest();
 status(front()?'正面对拍 · 镜头朝向演奏者，露出全琴和白键前沿':chest()?'镜头朝下，中央 C 居中，低音在左。':'固定机位 · 请拍全 73 键');
}
function scan(t){
 if(t-checkAt<135||video.currentTime===lastVideo)return;
 checkAt=t;lastVideo=video.currentTime;
 const gray=capture();
 let [lo,hi]=bounds();
 const prev=candidate;
 let plane=null;
 if(autoRange()){
  plane=findKeyboard(gray,sample.width,sample.height,28,100);
  if(plane){lo=28;hi=100}
  else if(needsCenter){candidate=null;return}
 }
 plane??=front()?findFacingKeyboard(gray,sample.width,sample.height,Math.floor(t/900)%3):findKeyboard(gray,sample.width,sample.height,lo,hi);
 candidate=plane;
 if(!plane||!prev||plane.some(([x,y],i)=>Math.hypot(x-prev[i][0],y-prev[i][1])>.04))return;
 const next=front()?null:new Chest(gray,sample.width,sample.height,plane,whites.indexOf(hi)-whites.indexOf(lo)+1);
 if(!front()&&next.quality(gray,next.origin)<4)return;
 if(autoRange()){windowNotes=[lo,hi];shift=0;needsCenter=false}
 if(next)next.lastGood=t;
 reference=plane;tracker=chest()?next:null;verified=true;corners=plane;candidate=null;
 mapPlane();refresh();logTracking('定位');status(front()?'正面对拍已锁定 · 移动镜头后请重新识别':'已识别 · 请核对中央 C');
 showRange();
}
function showRange(){
 const [lo,hi]=bounds();
 if(autoRange())return msg('已定位 · 缓慢左右移动镜头，保留部分已识别琴键。首次使用可点「核对八度」。');
 msg('当前范围 '+pitch(lo)+' – '+pitch(hi)+'　连接钢琴后弹中央 C 核对绿色高亮。'+(chest()?'高亮偏左选低八度，偏右选高八度。':''));
}
function pan(t,gray,result){
 if(!autoRange()||audit||result.partial||t<nextPan)return false;
 nextPan=t+145;
 const [lo,hi]=bounds();
 const next=followRange(gray,sample.width,sample.height,reference,corners,lo,hi,panAttempt);
 if(!next){panAttempt=1-panAttempt;return false}
 if(next.lo===lo&&next.hi===hi)return false;
 const count=whites.indexOf(next.hi)-whites.indexOf(next.lo)+1;
 const fresh=new Chest(gray,sample.width,sample.height,next.plane,count);
 if(fresh.quality(gray,fresh.origin)!==6)return false;
 fresh.lastGood=t;tracker=fresh;reference=corners=next.plane;
 windowNotes=[next.lo,next.hi];shift=0;panAttempt=0;
 clearReading();nextCheck=t+450;mapPlane();refresh();logTracking('移动音区',6);
 return true;
}
function track(t){
 if(!stream||video.readyState<2)return;
 if(!corners){
  try{scan(t)}catch(e){candidate=null;status('正在重试 · '+e.message,true)}
  return;
 }
 if(front())return; // fixed pose, never refit to hands
 if(!tracker){
  if(t>=nextCheck&&video.currentTime!==lastVideo){
   lastVideo=video.currentTime;
   try{recheck(t,capture(),true)}catch{clearReading()}
  }
  return;
 }
 if(t-checkAt<32)return;
 if(video.currentTime===lastVideo){
  if(t-checkAt>350&&verified){logTracking('画面停顿');clearReading();verified=false;setPlay(false);status('摄像头画面停顿，已暂停',true)}
  return;
 }
 checkAt=t;lastVideo=video.currentTime;
 const gray=capture(),result=tracker.update(gray);
 if(!result){
  logTracking('失锁');clearReading();
  if(verified&&tracker.lost<=3&&t-tracker.lastGood<160){
   status('短暂遮挡 · 保持上次位置',true);return;
  }
  if(playing)setPlay(false);
  verified=false;status('追踪丢失 · 已暂停，正在重新定位',true);
  if(tracker.lost>=10){
   needsCenter=autoRange();
   tracker=null;corners=null;candidate=null;refresh();logTracking('重新搜索');
   msg(needsCenter?'请让中央 C 回到画面中间，再点上方「已回中央 C」。':'请移开双手，回到原来的取景位置。识别后点击播放继续。');return;
  }
 }else{
  tracker.lastGood=t;
  const recovered=!verified&&tracker.wasLost;
  verified=true;corners=result.plane;mapPlane();
  try{if(!pan(t,gray,result))recheck(t,gray,!result.partial&&result.score===6)}catch{clearReading()}
  logTracking(result.partial?'局部':'跟踪',result.score);
  if(recovered)msg('已找回琴键。确认绿色按键位置后，再点击播放。');
  status(result.partial?'局部遮挡 · 可见琴键追踪中':(simulated?'模拟 · ':'')+(reference.seams?'键缝追踪　':'追踪中　')+result.score+'/6 区匹配'+(autoRange()?' · 镜头左右移动切换音区':' · 按中央 C 检查绿色高亮'));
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
 video.style.transformOrigin='';
 video.style.transform=rotated?'rotate(180deg)':'';
 let screen=(corners||fallback).map(([x,y])=>[rect.x+x*rect.W,rect.y+y*rect.H]);
 if(front()&&corners){
  // Transform the video itself into the same plane used for MIDI and hands.
  const W=Math.min(w*.94,h*2.95),H=W*.15,L=(w-W)/2,T=h*.46;
  screen=[[L,T],[L+W,T],[L+W,T+H],[L,T+H]];
  const from=projector(corners).inverse,to=projector(screen);
  const quad=[[0,0],[w,0],[w,h],[0,h]].map(([x,y])=>
   to(...from(1-(x-rect.x)/rect.W,1-(y-rect.y)/rect.H)));
  video.style.transformOrigin='0 0';
  video.style.transform=projector(quad).css(w,h,[w/2,rect.y+(1-corners[0][1])*rect.H]);
 }
 layout=corners&&reference?keyboardProjection(reference,screen,count):null;
 const plane=projector(screen);
 project=layout?(x,y)=>layout.point(43*x-left,y):(x,y)=>plane((43*x-left)/count,y);
 scale=Math.max(4,Math.hypot(...project(.51,.6).map((n,i)=>n-project(.49,.6)[i]))/.86);
}
new ResizeObserver(resize).observe(cv);video.onloadedmetadata=resize;
function stopCamera(){
 if(simulated){
  cancelAnimationFrame(animation);simulated=false;$('span').value=savedSpan;
  $('simulate').textContent='模拟晃动';$('span').disabled=$('mountMode').disabled=false;
  $('camera').textContent='开启摄像头';
 }
 resetTrack();
 if(stream)stream.getTracks().forEach(t=>t.stop());
 stream=null;video.srcObject=null;corners=null;
 $('align').disabled=true;$('align').textContent='重新识别';$('camera').textContent='开启摄像头';
 rotated=false;video.style.transform='';$('stage').style.aspectRatio='';resize();refresh();
}
function loadPlane(){
 rotated=front();
 if(!front())try{rotated=localStorage.getItem('angle-'+devices.value)==='true'}catch{}
 resetTrack();
 corners=null;
 video.style.transform=rotated?'rotate(180deg)':'';
 $('align').disabled=false;resize();refresh();
 msg('自动识别中，请移开双手，拍全所选范围内的黑键和白键前沿。');
}
$('rotate').onclick=()=>{
 setPlay(false);rotated=!rotated;
 try{localStorage.setItem('angle-'+devices.value,String(rotated))}catch{}
 loadPlane();
};
for(const [id,step] of [['lower',-12],['higher',12]]){
 $(id).onclick=()=>{endAudit();clearReading();shift+=step;mapPlane();refresh();showRange()};
}
$('mountMode').onchange=$('span').onchange=()=>{
 setPlay(false);if(stream)loadPlane();else resetTrack();
};
// A generated keyboard exercises the same camera, tracking and overlay pipeline.
$('simulate').onclick=async()=>{
 if(simulated){stopCamera();setPlay(false);msg('模拟已结束。点击开启摄像头试真琴。');return}
 setPlay(false);stopCamera();
 savedSpan=$('span').value;$('span').value='48,72';rotated=false;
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
 loadPlane();
};
const devices=$('devices');
const frontLaunch=location.hash==='#front';
const usbOnly=location.hostname==='127.0.0.1'&&(frontLaunch||location.hash==='#usb');
const frontDevice=name=>/2993:0858/i.test(name);
const isDF=name=>/icspring|DF100|32e6:9211/i.test(name);
let waitingUSB=false;
function waitUSB(){
 waitingUSB=true;
 $('camera').textContent='重试外接摄像头';
 $('camState').textContent='1　等待外接摄像头';
 status('未检测到 icspring camera · 请检查 USB 连接',true);
 msg('外接摄像头尚未就绪。插好后将自动重试，也可以点「刷新设备」。');
}
function preferred(list){
 return (front()&&list.find(d=>frontDevice(d.label)))||list.find(d=>isDF(d.label))||!usbOnly&&list.find(d=>/OBSBOT/i.test(d.label));
}
async function inputs(){
 const all=await navigator.mediaDevices.enumerateDevices();
 return all.filter(d=>d.kind==='videoinput'&&d.deviceId);
}
function renderInputs(list){
 if(usbOnly)list=list.filter(d=>isDF(d.label));
 const track=!simulated&&stream?.getVideoTracks()[0];
 const id=track?.getSettings().deviceId;
 const active=track&&(list.find(d=>d.deviceId===id)||list.find(d=>track.label&&d.label===track.label));
 const options=list.map((d,i)=>new Option(d.label.trim()||'摄像头 '+(i+1),d.deviceId));
 if(!active)options.unshift(new Option(track?.label|| (track?'当前摄像头 · 名称不可用':usbOnly?'仅外接 · icspring camera':'自动选外接摄像头'),''));
 devices.replaceChildren(...options);
 devices.selectedIndex=active?list.indexOf(active):0;
 devices.disabled=!!track&&!list.length;
}
let requestNo=0;
async function refreshInputs(report=false,retry=false){
 const before=requestNo;
 try{
  const list=await inputs();
  if(before!==requestNo||$('camera').disabled)return;
  renderInputs(list);
  if(!stream&&(report||retry)&&waitingUSB&&preferred(list))return camera();
  if(!stream&&report&&usbOnly)return camera();
  if(report)msg(list.length?'找到 '+list.length+' 个视频设备，可在上方切换。':'开启摄像头并授权后，刷新设备查看列表。');
 }catch{if(report)msg('设备列表暂不可用，请检查摄像头连接。')}
}
async function camera(id){
 if($('camera').disabled)return;
 waitingUSB=false;
 $('camera').textContent='开启摄像头';
 ++requestNo;
 $('camera').disabled=devices.disabled=$('rescan').disabled=$('simulate').disabled=true;
 stopCamera();setPlay(false);
 try{
  const open=id=>navigator.mediaDevices.getUserMedia({video:{width:{ideal:1920},height:{ideal:1080},...(id?{deviceId:{exact:id}}:{})},audio:false});
  let list=await inputs().catch(()=>[]);
  const wanted=id||preferred(list)?.deviceId;
  // Edge may hide all device names until first permission. A permission
  // stream is never attached to the preview before we verify its source.
  if(!wanted&&list.some(d=>d.label))return waitUSB();
  stream=await open(wanted);
  list=await inputs().catch(()=>list);
  const best=preferred(list),initial=stream.getVideoTracks()[0];
  if(!id&&best&&initial.getSettings().deviceId!==best.deviceId&&initial.label!==best.label){
   initial.stop();stream=await open(best.deviceId);
  }
  const track=stream.getVideoTracks()[0];
  if(!isDF(track.label)&&(usbOnly||(!id&&!/OBSBOT/i.test(track.label)))){
   stopCamera();waitUSB();return;
  }
  video.srcObject=stream;await video.play();
  renderInputs(list);
  $('camera').textContent='关闭摄像头';$('align').disabled=false;
  track.onended=()=>{
   if(stream?.getVideoTracks()[0]!==track)return;
   setPlay(false);stopCamera();refreshInputs();
   if(isDF(track.label))waitUSB();
   else msg('摄像头已断开，重新插好后点击「开启摄像头」。');
  };
  if(isDF(track.label)&&!front())$('mountMode').value=frontDevice(track.label)?'front':'fixed';
  loadPlane();
  $('stage').style.aspectRatio=video.videoWidth+'/'+video.videoHeight;resize();
  if(!list.length)msg('当前使用 '+(track.label||'默认摄像头')+'，请点「刷新设备」重新读取列表。');
 }catch(e){
  stopCamera();
  if(e.name==='NotFoundError'||e.name==='OverconstrainedError')return waitUSB();
  msg(e.name==='NotAllowedError'?'请在 Edge 中允许摄像头访问。':e.name==='NotReadableError'?'无法读取摄像头，请关闭占用它的旧预览再试。':'摄像头打开失败，请刷新设备后重试。'+e.name);
 }finally{
  $('camera').disabled=$('rescan').disabled=$('simulate').disabled=false;
  if(!stream)devices.disabled=false;
  refreshInputs();
 }
}
$('camera').onclick=()=>{
 if(stream&&!simulated){waitingUSB=false;setPlay(false);stopCamera();refreshInputs()}
 else camera();
};
devices.onchange=()=>camera(devices.value);
$('rescan').onclick=()=>refreshInputs(true);
navigator.mediaDevices?.addEventListener('devicechange',()=>refreshInputs(false,true));
setInterval(()=>{if(waitingUSB&&!stream&&!document.hidden)refreshInputs(false,true)},2000);
refreshInputs();
if(usbOnly){
 $('mountMode').value=frontLaunch?'front':'fixed';
 if(frontLaunch)document.title='piARno · 正面对拍 · 练习室';
 resetTrack();
 camera();
}
$('align').onclick=()=>{setPlay(false);loadPlane()};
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
function finger(n,i){
 if(part!=='both'&&(n<28||owner[i*73+n-28]!== (part==='left'?1:2)))return 0;
 return bytes[4+i*400+312+n-21]}
function hand(side,i,lit){
 const start=4+i*400+156*side;if(!bytes.subarray(start,start+156).some(Boolean))return;
 if(drawSkin(side,i,lit))return;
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
  const at=notePoint(n,black(n)?Math.min(.59,Math.max(.12,originalZ)):Math.min(.95,Math.max(.7,originalZ)));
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
function notePoint(n,y){
 const x=center(n);
 if(!layout)return project(x/43,y);
 const k=x-whites.indexOf(bounds()[0]);
 if(black(n))return layout.keyPoint(k,y);
 if(y===0){
  const [a,b]=layout.outline(k,false);
  return [(a[0]+b[0])/2,(a[1]+b[1])/2];
 }
 return project(x/43,y);
}
function noteColor(f){
 return f>10||!f?'#ffcd56':colors[f>5?1:0];
}
function waterfall(){
 const start=practice?group:indexAt(frame),horizon=2.4*fps;
 const [lo,hi]=bounds(),L=whites.indexOf(lo)/43,R=(whites.indexOf(hi)+1)/43;
 const top=Math.min(project(L,0)[1],project(R,0)[1]);
 const height=Math.min(h*.45,top-(front()?0:rect.y)-12);
 const preview=new Map();
 if(height<24||project(.5,1)[1]<project(.5,0)[1])return preview;
 ctx.save();ctx.lineCap='round';
 const horizonStart=project(L,0),horizonEnd=project(R,0);
 for(let n=36;n<=96;n+=12)if(n>=lo&&n<=hi){
  const [x,v]=notePoint(n,0);
  path([[x,v-height],[x,v]],null,'#80ccff24',1);
 }
 const step=library[work][4]*fps;
 for(let ahead=((library[work][5]*fps-frame)%step+step)%step;ahead<horizon;ahead+=step){
  const offset=height*ahead/horizon;
  path([horizonStart,horizonEnd].map(([x,y])=>[x,y-offset]),null,'#dcf6ff26',1);
 }
 path([horizonStart,horizonEnd],null,'#8fe7f5aa',2);
 const waiting=practice&&!flow&&groups[start]&&frame>=groups[start].stop;
 const prepare=start+Number(!!waiting);
 const speed=Number($('speed').value)/100;
 for(let j=start;j<groups.length&&(segment.b===null||j<=segment.b)&&groups[j].stop-frame<horizon;j++){
  const g=groups[j],distance=Math.max(0,g.stop-frame)/horizon;
  const y=height*distance;
  ctx.globalAlpha=Math.min(1,(1-distance)*5);
  const at=n=>{const [x,v]=notePoint(n,0);return [x,v-y]};
  const visible=g.keys.filter(n=>n>=lo&&n<=hi);
  if(visible.length>1)path(visible.map(at),null,'#ffd57b',j===start?2:1);
  for(const {n,end,f} of bars[j]){
   if(n<lo||n>hi)continue;
   const [x,v]=at(n),width=scale*(black(n)?.34:.51),color=noteColor(f);
   const len=Math.min(height-y,Math.max(4,(end-g.stop)*height/horizon-2));
   const fade=ctx.createLinearGradient(x,v-len,x,v);
   fade.addColorStop(0,color+'70');fade.addColorStop(.8,color);fade.addColorStop(1,'#f1fffe');
   ctx.fillStyle=fade;
   ctx.beginPath();ctx.roundRect(x-width/2,v-len,width,len,Math.min(5,width/2));ctx.fill();
   if(f>0&&f<=10&&j<=start+2){
    const r=Math.max(6,Math.min(10,scale*.23));
    ctx.beginPath();ctx.arc(x,v-r,r,0,Math.PI*2);
    ctx.fillStyle=color;ctx.fill();ctx.strokeStyle='#fff';ctx.lineWidth=1;ctx.stroke();
    text(String((f-1)%5+1),[x,v-r],'#071825',r*1.5);
   }
   const ahead=distance*2.4/speed,lead=g.keys.length>1?2.3:2;
   const blocked=judge.held.has(n)||(waiting&&groups[start].keys.includes(n));
   const secondary=!waiting&&j===prepare+1&&ahead<1.45&&
    (g.stop-groups[start].stop)/fps/speed<=.7&&!groups[start].keys.includes(n);
   if((j===prepare||secondary)&&!blocked&&ahead<lead&&y>4){
    ctx.save();ctx.globalAlpha=secondary?.5:1;
    ctx.strokeStyle=g.keys.length>1?'#ffdb70':'#65ffe0';ctx.lineWidth=2;
    ctx.beginPath();ctx.arc(x,v+y,Math.max(5,width*.45),0,Math.PI*2);ctx.stroke();
    ctx.restore();
   }
   if(j===start&&distance<.05){
    ctx.beginPath();ctx.arc(x,v+y,Math.max(4,width*.4),0,Math.PI*2);
    ctx.strokeStyle=color;ctx.lineWidth=2;ctx.stroke();
   }
   if(stream&&j===prepare&&!blocked&&ahead<lead){
    const strength=Math.min(1,(lead-ahead)/.45);
    preview.set(n,{color,strength});
    // Fade the remaining gap into the same key as the note approaches.
    if(y>0){
     const beam=ctx.createLinearGradient(x,v,x,v+y);
     beam.addColorStop(0,color+'18');beam.addColorStop(1,color);
     ctx.save();ctx.globalAlpha=.14+.58*strength;ctx.fillStyle=beam;
     ctx.fillRect(x-width*.36,v,width*.72,y);ctx.restore();
    }
   }
  }
 }
 ctx.restore();
 return preview;
}
let lastCue='';
function showCue(){
 const start=practice?group:indexAt(frame);
 const end=segment.b??groups.length-1;
 const show=!sightReading()&&!freeMode&&$('hints').checked&&!audit&&!loopingUntil&&(!stream||corners)&&(!tracker||verified)&&start<=end&&
  (practice||playing)&&groups[start].stop-frame<=fps*2.4;
 $('cue').hidden=!show;$('message').hidden=!!show;
 if(!show)return;
 const due=practice&&frame>=groups[start].stop;
 const key=[part,start,end,due].join('/');
 if(key===lastCue)return;
 lastCue=key;
 const label=j=>bars[j].map(({n,f})=>f>10?'<strong>'+pitch(n)+'</strong>':
  '<span class="'+(f<=5?'pink':'blue')+'">'+(f<=5?'左':'右')+((f-1)%5+1)+' · '+pitch(n)+'</span>').join(' + ');
 $('cue').innerHTML='<b>'+(due?'请弹':'准备')+(bars[start].length>1?'齐奏':'')+'</b>'+label(start)+triad(groups[start].keys)+
  (start<end?'<small>下一组　'+label(start+1)+'</small>':'');
}
function draw(i){
 scoreFrame();showCue();
 ctx.clearRect(0,0,w,h);
 const target=practice&&!loopingUntil?groups[group]:null,wait=target&&frame>=target.stop;
 const active=freeMode||sightReading()?[]:practice?(wait?target.keys:[]):notes.filter(n=>finger(n,i));
 const lit=new Map(active.map(n=>[finger(n,i),n]));
 $('message').textContent=waitingUSB&&!stream&&!playing?'等待 icspring camera · 请检查 USB 连接':loopingUntil?'准备再弹一次':stream&&!corners?(needsCenter?'追踪中断 · 对准中央 C 后点「已回中央 C」':autoRange()?'中央 C 放在画面中间 · 露出两侧琴键和前沿':'自动识别中 · 请移开双手，露出琴键前沿'):frame>=last?'本轮完成':wait?'请弹　'+active.map(pitch).join('  +  '):practice?'下一组　'+(target?.keys||[]).map(pitch).join('  +  '):active.length?active.map(pitch).join('　'):library[work][0]+'　·　'+(work<0||work>=2000?'模拟示范':'真人示范');
 $('score').textContent=practice?'完成 '+correct+' 组　错键 '+misses+' 次　漏音 '+omissions+' 个':'';
 if(freeMode){
  const keys=[...judge.held.keys()].sort((a,b)=>a-b);
  $('message').textContent=keys.length?keys.map(pitch).join(' + ')+triad(keys):'自由弹 · 按下任意琴键';
 }
 if(stream&&!corners){
  if(front())$('message').textContent='尚未锁定 · 暂停弹奏，露出黑键和白键前沿';
  return;
 }
 if(tracker&&!verified){$('message').textContent='定位中 · 暂时隐藏提示';return}
 const [lo,hi]=bounds();
 const upcoming=groups[practice?group:indexAt(frame)];
 const previewGroup=upcoming&&upcoming.stop-frame<fps*1.4&&(segment.b===null||upcoming.stop<=groups[segment.b].stop);
 const expected=audit||loopingUntil?[]:[...active,...(previewGroup?upcoming.keys:[])];
 if(!freeMode&&expected.some(n=>n<lo||n>hi)){
  $('cue').hidden=true;$('message').hidden=false;
 }
 if(expected.some(n=>n<lo))$('message').textContent+='　← '+pitch(Math.min(...expected))+' 往左';
 if(expected.some(n=>n>hi))$('message').textContent+='　往右 '+pitch(Math.max(...expected))+' →';
 ctx.save();ctx.beginPath();
 if(front()&&corners){
  ctx.fillStyle='#0a1729';ctx.fillRect(0,0,w,h*.46);
  ctx.rect(0,0,w,h);
 }else ctx.rect(rect.x,rect.y,rect.W,rect.H);
 ctx.clip();
 if(front()&&corners&&!playing&&!audit){
  for(const n of [28,36,48,60,72,84,96,100]){
   const [x,y]=notePoint(n,0);
   const color=n===60?'#61ffcf':'#d3edff';
   path([[x,y-8],[x,y+5]],null,color,2);
   text(n===60?'中央 C4':pitch(n),[x,y-19],color,Math.max(11,Math.min(16,scale*.58)));
  }
 }
 const preview=!sightReading()&&!freeMode&&!audit&&!loopingUntil&&$('falls').checked?waterfall():null;
 const pt=(x,y)=>project(x/43,y);
 for(const n of [...whites,...notes.filter(black)]){
  if(n<lo||n>hi)continue;
  const b=black(n),x=center(n),dx=b?.225:.482,depth=b?.66:1;
  const f=finger(n,i),on=!audit&&active.includes(n),wrong=practice&&error?.n===n&&performance.now()-error.t<450;
  const held=judge.held.has(n),cue=preview?.get(n);
  if(stream&&!wrong&&!held&&!on&&!cue)continue;
  const ink=wrong?'#ff473b':held?'#52ebad':on?noteColor(f):cue?cue.color:b?'#142034':'#dee7f1';
  const poly=layout?.outline(x-whites.indexOf(lo),b)??[pt(x-dx,0),pt(x+dx,0),pt(x+dx,depth),pt(x-dx,depth)];
  if(stream){
   const [u,v]=notePoint(n,0),end=notePoint(n,depth);
   const glow=ctx.createLinearGradient(u,v,...end);
   glow.addColorStop(0,ink);glow.addColorStop(.15,ink+'dd');glow.addColorStop(1,ink+'65');
   ctx.globalAlpha=wrong||held||on ? .83 : .14+.4*cue.strength;
   path(poly,glow,null);
   ctx.globalAlpha=1;
   const [a,z]=poly;
   path([a,z],null,ink,Math.max(2,scale*.06));
  }else{
   path(poly,ink,'#091522',1);
   if(!b&&n%12===0)text(pitch(n),pt(x,.916),'#34516a',Math.max(10,scale*.37));
  }
 }
 // Keep MIDI feedback visible above fingers covering the key tops.
 if(stream)for(const n of judge.held.keys()){
  if(n<lo||n>hi)continue;
  const [x,y]=notePoint(n,0),r=Math.max(4,Math.min(scale*.18,14));
  ctx.beginPath();ctx.arc(x,y-r-3,r,0,Math.PI*2);
  ctx.fillStyle='#52ebad';ctx.fill();ctx.lineWidth=2;ctx.strokeStyle='#093e38';ctx.stroke();
 }
 if(audit){
  const {targets,played,warning}=audit,n=targets[played.length];
  const [x,y]=notePoint(n,0),size=Math.max(12,Math.min(38,scale*.4));
  path([[x-size,y-size*2],[x+size,y-size*2],[x,y-2]],'#00cfff','#fff',2);
  const poly=layout.outline(center(n)-whites.indexOf(lo),black(n));
  if(poly)path(poly,'#00cfff66','#00cfff',3);
  const e=reading?.errors.get(n);
  $('message').textContent=(played.length+1)+' / '+targets.length+'　'+(warning||'按蓝色标记下的琴键')+
   (e!=null?' · 复测偏差 '+Math.round(e*100)+'% 白键宽':'');
  ctx.restore();return;
 }
 for(const n of active){
  if(n<lo||n>hi)continue;
  const f=finger(n,i);if(!f||f>10||(!stream&&preview&&wait))continue;
  const q=notePoint(n,0);
  if(stream&&(preview?.has(n)||judge.held.has(n)))continue;
  if(stream){
   const r=Math.min(14,Math.max(6,scale*.18));
   ctx.beginPath();ctx.arc(q[0],q[1]-r-2,r,0,Math.PI*2);ctx.fillStyle=noteColor(f);ctx.fill();
   text(String((f-1)%5+1),[q[0],q[1]-r-2],'#071825',r*1.4);continue;
  }
  q[1]-=scale*(black(n)?1.6:.68);
  ctx.beginPath();ctx.arc(...q,scale*.54,0,7);ctx.fillStyle=colors[f>5?1:0];ctx.fill();
  text(String((f-1)%5+1),q,'#081626',scale*.72);
 }
 if(!sightReading()&&!freeMode&&(playing||frame>0)){
  const left=whites.indexOf(lo)/43,right=(whites.indexOf(hi)+1)/43;
  path([project(left,0),project(right,0),project(right,1),project(left,1)],null,null);
  if(tracker)ctx.clip();
  if(part!=='right')hand(0,i,lit);
  if(part!=='left')hand(1,i,lit);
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
  if(practice&&flow)advanceFlow();
  else if(practice&&group<groups.length)frame=Math.min(frame,groups[group].stop);
  if(!practice){
   const end=segment.endFrame(groups);
   for(let j=before+1;j<=frame&&j<end;j++)sound(j);
   if(frame>=end){frame=groups[segment.b].stop;loopingUntil=t+400;silence()}
  }
  clickBeat(before,frame);
  if(frame>=last&&!loopingUntil)setPlay(false);
 }
 now=t;$('seek').value=Math.floor(frame);$('time').textContent=clock(frame)+' / '+clock(last);
 draw(Math.floor(frame));requestAnimationFrame(loop);
}
/*PRACTICE*/
loadRun();
unpack(library[81][8]).then(raw=>{if(work==='81')pages=JSON.parse(new TextDecoder().decode(raw))});
resize();requestAnimationFrame(loop);
