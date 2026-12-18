// Library entries: title, description, tier, hand mask, beat, origin, phrases, frames, notation.
const [library,symbols]=JSON.parse($('library').textContent);
const moonBytes=bytes;
let graded=0,pulseRestore=null;
function sightReading(){return practice&&$('sight').checked}
$('sight').onchange=()=>{
 if($('sight').checked){$('sheetToggle').checked=true;$('sheet').hidden=false}
 msg($('sight').checked?'跟练时仅看谱，不显示提示。':'已恢复跟练提示。');
};
let freeMode=false,returnPoint=null,clean=0,dirty=false;
function triad(keys){
 const pitchClasses=new Set(keys.map(k=>k%12));
 if(pitchClasses.size!==3)return '';
 for(const r of pitchClasses)for(const d of [3,4]){
  if(pitchClasses.has((r+d)%12)&&pitchClasses.has((r+7)%12))return ' · '+names[r]+(d===3?'m':'');
 }
 return '';
}
function cancelAudition(){
 returnPoint=null;$('audition').textContent='看示范';$('audition').hidden=!practice;
}
$('free').onclick=()=>{
 mode(false);freeMode=true;$('free').classList.add('on');$('demo').classList.remove('on');
 $('play').textContent='回到跟练';msg('自由弹 · 可查看按键和三和弦名称。');if(!port)connect();
};
$('audition').onclick=()=>{
 setPlay(false);
 if(returnPoint){
  ({frame,group,correct,misses,omissions,graded,dirty,clean}=returnPoint);
  practice=true;cancelAudition();setPlay(false);hits.clear();
  msg('已回到跟练位置，点开始跟练。');
 }else{
  returnPoint={frame,group,correct,misses,omissions,graded,dirty,clean};
  practice=false;loopingUntil=0;
  $('audition').textContent='返回跟练';frame=Math.max(0,frame-fps*.55,segment.a===null?0:groups[segment.a].start);
  setPlay(true);
 }
 $('demo').classList.toggle('on',!practice);$('practice').classList.toggle('on',practice);
};
$('beat').onchange=()=>{if($('beat').checked)audioInit()};
function clickBeat(before,after){
 if(!$('beat').checked||!audio||after<=before)return;
 const beat=library[work][4]*fps,origin=library[work][5]*fps;
 const tick=Math.floor((after-origin)/beat);
 if(Math.floor((before-origin)/beat)===tick)return;
 const osc=audio.createOscillator(),gain=audio.createGain();
 osc.frequency.value=tick%4?880:1260;gain.gain.value=.095;
 gain.gain.exponentialRampToValueAtTime(.0001,audio.currentTime+.05);
 osc.connect(gain).connect(audio.destination);osc.start();osc.stop(audio.currentTime+.06);
}
$('history').onclick=()=>{
 setPlay(false);const list=$('entries');list.replaceChildren();
 const rows=[];
 for(const [id,entry] of Object.entries(library))for(const key of ['left','right','both']){
  try{
   const item=JSON.parse(localStorage.getItem('desk.v2.'+id+'.'+key));
   if(item?.time)rows.push({id,entry,key,item});
  }catch{}
 }
 for(const {id,entry,key,item} of rows.sort((a,b)=>b.item.time-a.item.time)){
  const button=document.createElement('button'),detail=document.createElement('small');
  button.textContent=entry[0]+' · '+({left:'左手',right:'右手',both:'双手'})[key];
  detail.textContent=new Date(item.time).toLocaleString()+'　'+item.group+'/'+item.total+' 组　错段 '+item.errors.length+(item.best!=null?'　最佳 '+item.best+' 分':'');
  button.append(detail);list.append(button);
  button.onclick=async()=>{
   $('journal').close();await selectWork(id);choosePart(key);
   if(groups[item.group])seek(groups[item.group].stop);
   mode(true);
  };
 }
 if(!rows.length)list.textContent='开始跟练后，这里会保留每首曲子各手别的最近进度。';
 $('journal').showModal();
};
let work='81',pages=[],flow=false,omissions=0,drillIndex=0,rounds=0;
const hits=new Set(),errors=new Set();
let requestWork=0,lastPage=-1,lastSaved=-1;
const storageKey=()=> 'desk.v2.'+work+'.'+part;
function saved(){
 try{return JSON.parse(localStorage.getItem(storageKey()))||{}}catch{return {}}
}
function storeRun(force=false){
 if(!practice||!groups.length)return;
 if(segment.b===null&&!loopingUntil)lastSaved=Math.min(group,groups.length);
 try{
  const state=saved();
  if(lastSaved>=0)state.group=lastSaved;
  state.errors=[...errors];
  state.time=Date.now();state.total=groups.length;
  if(force&&group===groups.length&&segment.b===null&&graded===groups.length){
   state.best=Math.max(state.best||0,Math.round(100*clean/groups.length));
  }
  localStorage.setItem(storageKey(),JSON.stringify(state));
  resumeLabel();
 }catch{}
}
function loadRun(){
 const state=saved();lastSaved=state.group??-1;
 errors.clear();for(const i of state.errors||[])if(groups[i])errors.add(i);
 drillIndex=rounds=0;resumeLabel();updateErrors();
}
function resumeLabel(){
 $('resume').disabled=!(lastSaved>0&&lastSaved<groups.length);
 $('resume').textContent=$('resume').disabled?'续练':'续练 '+Math.floor(100*lastSaved/groups.length)+'%';
}
function updateErrors(){
 $('drill').disabled=!errors.size;
 $('drill').textContent=(drillIndex?'下一错段':'练错段')+' · '+errors.size;
 $('forget').hidden=!errors.size;
}
function markMiss(i){
 dirty=true;
 if(segment.b!==null||errors.has(i)||!groups[i])return;
 errors.add(i);updateErrors();storeRun();
}
function clearSegment(){
 segment.clear();loopStart=loopEnd=null;loopingUntil=rounds=0;refresh();
}
$('forget').onclick=()=>{errors.clear();drillIndex=0;updateErrors();
 try{localStorage.setItem(storageKey(),JSON.stringify({...saved(),errors:[]}))}catch{}
};
$('resume').onclick=()=>{
 const i=saved().group;
 if(!groups[i])return;
 clearSegment();mode(true);seek(groups[i].stop);msg('已回到第 '+(i+1)+' 组，点开始跟练。');
};
$('drill').onclick=()=>{
 if(!errors.size)return;
 const i=[...errors].sort((a,b)=>a-b)[drillIndex++%errors.size];
 setFlow(false);mode(true);
 segment.start(Math.max(0,i-2));segment.finish(Math.min(groups.length-1,i+2));
 loopStart=groups[segment.a].stop;loopEnd=groups[segment.b].stop;
 rewind();refresh();updateErrors();msg('第 '+(i+1)+' 组附近 · 严格循环，点开始跟练。');
};
function setFlow(value){
 flow=value;hits.clear();$('flow').value=flow?'flow':'strict';
}
$('flow').onchange=()=>{
 setFlow($('flow').value==='flow');mode(true);
 msg(flow?'连续演奏 · 自动往前走，记录错音和漏音。':'严格跟弹 · 按对当前组再前进。');
};
function finishGroup(){
 graded++;if(!dirty)clean++;dirty=false;hits.clear();group++;
 if(segment.b!==null&&group>segment.b){
  loopingUntil=performance.now()+600;rounds++;msg('第 '+rounds+' 轮结束，准备再弹。');
 }else if(group===groups.length){
  frame=last;setPlay(false);msg('本轮完成 · '+correct+' 组正确，漏音 '+omissions+'，错键 '+misses+'。');
 }else if(!flow)msg('弹对了 · 继续');
 storeRun(true);
}
function flowStrike(n,t){
 const g=groups[group];if(!g)return;
 const speed=fps*Number($('speed').value)/100;
 const earliest=Math.max(g.stop-.18*speed,group?(groups[group-1].stop+g.start)/2:0);
 if(frame>=earliest&&g.keys.includes(n)&&!hits.has(n))hits.add(n);
 else{misses++;error={n,t:performance.now()};markMiss(group)}
}
function advanceFlow(){
 const rate=fps*Number($('speed').value)/100;
 while(playing&&!loopingUntil&&group<groups.length){
  const g=groups[group],next=groups[group+1];
  if(frame<Math.min(last,g.stop+.16*rate,next?(g.stop+next.start)/2:Infinity))break;
  const missing=g.keys.length-hits.size;
  if(missing){omissions+=missing;markMiss(group)}else correct++;
  finishGroup();
 }
}
async function unpack(text){
 const compressed=Uint8Array.from(atob(text),c=>c.charCodeAt(0));
 const stream=new Blob([compressed]).stream().pipeThrough(new DecompressionStream('gzip'));
 return new Uint8Array(await new Response(stream).arrayBuffer());
}
async function selectWork(id){
 if(freeMode||returnPoint)mode(false);
 const ticket=++requestWork;
 const entry=library[id];setPlay(false);endAudit();cancelAudition();
 try{
  const next=id==='81'?moonBytes:await unpack(entry[7]);
  const score=JSON.parse(new TextDecoder().decode(await unpack(entry[8])));
  if(ticket!==requestWork)return;
  setPlay(false);
  if(pulseRestore){
   setFlow(pulseRestore.flow);$('speed').value=pulseRestore.speed;$('speed').oninput();
   $('beat').checked=pulseRestore.beat;pulseRestore=null;
  }
  last=(next.length-4)/400-1;
  bytes=next;data=new DataView(bytes.buffer);
  ({tracks,owner}=splitHands(bytes,groupNotes(bytes)));
  work=id;pages=score;lastPage=-1;lastCue='';
  part=entry[3]===1?'left':entry[3]===2?'right':'both';
  ({groups,bars}=tracks[part]);
  for(const button of $('hands').children){
   const k=button.dataset.part;
   button.disabled=!tracks[k].groups.length||(entry[3]!==3&&k!==part);
   button.setAttribute('aria-pressed',String(k===part));
  }
  $('seek').max=last;$('work').value=id;
  $('detail').textContent=entry[1];
  $('credit').textContent=id<0||id>=2000?'模拟指法 · 仅供个人练习':'真人动作 · FürElise 数据集及衍生课程';
  $('previous').textContent=entry[6].length?'上一句':'上一小节';
  $('next').textContent=entry[6].length?'下一句':'下一小节';
  clearSegment();seek(0);loadRun();refresh();
  if(['2010','2011','2012'].includes(id)){
   $('sheetToggle').checked=true;$('sheet').hidden=false;
  }
  if(id==='2010'){
   pulseRestore={flow,speed:$('speed').value,beat:$('beat').checked};
   setFlow(true);$('beat').checked=true;$('speed').value=100;$('rate').textContent='100%';
  }
  msg(entry[0]+' · '+groups.length+' 组　'+entry[1]);
 }catch(e){$('work').value=work;msg('载入失败 '+e.message);throw e}
}
for(const [tier,name] of ['名曲研习','真人课 · 初级','真人课 · 中级','真人课 · 高级','适配课 · 模拟手法','双手协调 · 模拟手法'].entries()){
 const section=document.createElement('optgroup');section.label=name;
 for(const [id,entry] of Object.entries(library)){
  if(entry[2]!==tier-1)continue;
  const label=(tier?String(Number(id)%1000+1).padStart(2,'0')+' ':'')+entry[0];
  section.append(new Option(label,id));
 }
 $('work').append(section);
}
$('work').value=work;
$('work').onchange=()=>selectWork($('work').value);
$('sheetToggle').onchange=()=>{$('sheet').hidden=!$('sheetToggle').checked;if($('sheet').hidden)$('sight').checked=false;lastPage=-1};
function jump(direction){
 const starts=library[work][6].length?library[work][6]:pages.map(p=>p[0][0]*fps);
 const pos=starts.findLastIndex(t=>t<=frame+.5);
 const dest=starts[Math.max(0,Math.min(starts.length-1,pos+direction))]||0;
 clearSegment();seek(Math.round(dest));
}
$('previous').onclick=()=>jump(-1);$('next').onclick=()=>jump(1);
function scoreFrame(){
 const time=frame/fps,idx=Math.max(0,pages.findLastIndex(p=>p[0][0]<=time)),page=pages[idx];
 if(!page)return;
 const ticks=page[0],beat=work==='-2'?(ticks[1]-ticks[0])*4:library[work][4];
 const label=(work==='-2'?'':'约 ')+Math.round(.6*Number($('speed').value)/beat)+' BPM · '+(idx+1)+'/'+pages.length+' 小节';
 if($('tempo').textContent!==label)$('tempo').textContent=label;
 if($('sheet').hidden)return;
 const pen=$('paper').getContext('2d');
 const mode=page.find(c=>c[0]===3&&c.length===3&&c!==ticks);
 const column=idx-mode[2],x0=-318+346*column+(column?18:45);
 if(lastPage!==idx){
  lastPage=idx;
  pen.setTransform(2,0,0,-2,790,270);pen.fillStyle='#fffdf7';pen.fillRect(-395,-135,790,270);
  pen.fillStyle=pen.strokeStyle='#181e28';
  for(let i=1;i<page.length;i++){
   const [op,x,y,u,v,width]=page[i];
   pen.beginPath();
   if(op===0){pen.moveTo(x,y);pen.lineTo(u,v);pen.lineWidth=width;pen.stroke()}
   else if(op===1){pen.ellipse(x,y,u,v,0,0,Math.PI*2);pen.fill()}
   else if(symbols[op]){
    const [xy,tri]=symbols[op];
    for(let j=0;j<tri.length;j++){
     const n=tri[j]*2;
     if(j%3)pen.lineTo(x+xy[n]*u,y+xy[n+1]*u);else pen.moveTo(x+xy[n]*u,y+xy[n+1]*u);
    }
    pen.fill();
   }
  }
 }
 const glow=$('scoreGlow').getContext('2d');
 glow.setTransform(2,0,0,-2,790,270);glow.clearRect(-395,-135,790,270);
 if(!sightReading()&&!freeMode)for(let j=1;j<page.length;j++){
  if(page[j][0]!==2)continue;
  const [,x,y,n,start,end]=page[j];
  if(time<start||time>=end||!finger(n,Math.floor(frame)))continue;
  glow.fillStyle=noteColor(finger(n,Math.floor(frame)))+'aa';
  glow.beginPath();glow.ellipse(x,y,9,7,0,0,2*Math.PI);glow.fill();
 }
 const tick=Math.min(ticks.length-2,Math.max(0,ticks.findLastIndex(t=>t<=time)));
 const ratio=(tick+Math.max(0,Math.min(1,(time-ticks[tick])/(ticks[tick+1]-ticks[tick]))))/(ticks.length-1);
 const right=mode[1]===1?374:28+column*346;
 $('cursor').style.left=(395+x0+ratio*(right-x0-4))/7.9+'%';
}
