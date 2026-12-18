const {chromium}=require('playwright'),assert=require('node:assert/strict');
(async()=>{
 const b=await chromium.launch({channel:'msedge',headless:true});
 try{
 const p=await b.newPage({viewport:{width:1510,height:980}}),errors=[];
 p.on('pageerror',e=>{errors.push(e.message);console.log(e.message)});
 await p.goto(process.argv[2]||'file:///D:/piARnoBuild/PianoChest.html',{timeout:90000});
 await p.waitForFunction(()=>typeof pages!=='undefined'&&pages.length>0,null,{timeout:8000});
 console.log(await p.evaluate(async()=>{
  const check=(v,label)=>{if(!v)throw Error(label+' '+work)};
  const ids=Object.keys(library);check(ids.length===99,'missing');
  let total=0;
  $('sheetToggle').click();
  for(const id of ids){
   await selectWork(id);check(work===id&&groups.length&&pages.length,'bad work');
   if(id>=1000&&id<2000)check(groups.length>=18,'short lesson');
   total+=groups.length;
   for(const j of [0,groups.length-1]){
    seek(groups[j].stop);draw(Math.floor(frame));
   }
  }
  return [ids.length,total];
 }));
 await p.evaluate(async()=>{
  await selectWork('-2');port={name:'Test',close(){}};mode(true);
  setFlow(true);setPlay(true);
  const strike=n=>{listen({data:[144,n,95],timeStamp:100});listen({data:[128,n,0],timeStamp:110})};
  frame=groups[0].stop;groups[0].keys.forEach(strike);
  frame=groups[1].stop;advanceFlow();strike(99);
  frame=groups[3].stop;advanceFlow();
  if(!correct||!misses||!omissions||group!==3||!errors.has(1))throw Error('flow');
  $('drill').click();if(flow||segment.b!==3||segment.a!==0)throw Error('drill');
  $('clear').click();await selectWork('81');if(errors.size)throw Error('cross-work');
  await selectWork('-2');if(!errors.has(1))throw Error('saved errors');
  $('resume').click();if(group!==3)throw Error('resume');
  const pos=frame;$('audition').click();
  if(practice||!playing)throw Error('audition');
  frame+=12;$('audition').click();
  if(!practice||playing||frame!==pos||group!==3)throw Error('return');
  $('free').click();if(!freeMode||triad([60,64,67])!==' · C')throw Error('free');
  await selectWork('81');if(freeMode)throw Error('exit free');
  mode(true);$('sight').click();
  if(!sightReading()||$('sheet').hidden)throw Error('sight');
  $('sight').click();
  for(const key of ['left','right']){
   choosePart(key);seek(groups[0].stop);
   if(!groups[0].keys.every(n=>finger(n,frame)))throw Error('hand');
   draw(Math.floor(frame));
  }
 });
 if(process.env.DESK_CHECK)await p.screenshot({path:process.env.DESK_CHECK});
 assert.deepEqual(errors,[]);console.log('PASS flow, errors, progress, drill');
 }finally{await b.close()}
})();
