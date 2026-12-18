const {chromium}=require('playwright'),assert=require('node:assert/strict');
(async()=>{
 const browser=await chromium.launch({channel:'msedge',headless:true});
 try{
  const p=await browser.newPage(),errors=[];
  p.on('pageerror',e=>errors.push(e.message));
  await p.goto('file:///D:/piARnoBuild/PianoChest.html');
  await p.waitForSelector('#hands');
  const result=await p.evaluate(()=>{
   const check=(ok,label)=>{if(!ok)throw Error(label)};
   port={name:'Test MIDI',close(){}};
   mode(true);
   const counts=[],attacks=new Set();
   for(const key of ['left','right','both']){
    choosePart(key);seek(0);setPlay(true);
    const total=groups.length;
    for(let j=0;j<total;j++){
     const g=groups[j];frame=g.stop;
     check(playing&&group===j,'stuck at '+key+j);
     if(j<3){
      draw(frame);check(!$('cue').hidden&&$('cue').textContent.includes('下一组'),'preview');
     }
     for(const n of g.keys){
      check(finger(n,frame),'missing note');
      const id=g.stop+'/'+n;
      if(key==='both')check(attacks.delete(id),'missing attack');
      else{check(!attacks.has(id),'duplicate');attacks.add(id)}
      listen({data:[144,n,90],timeStamp:j*500});
     }
     for(const n of g.keys)listen({data:[128,n,0],timeStamp:j*500+100});
    }
    check(!playing&&correct===total&&!misses,'score');counts.push(total);
   }
   check(!attacks.size,'extra notes');
   seek(groups[30].stop);$('a').click();seek(groups[65].stop);$('b').click();
   choosePart('left');check(groups[segment.a].stop>=loopStart&&groups[segment.b].stop<=loopEnd,'AB');
   choosePart('both');check(segment.a===30&&segment.b===65,'AB restore');
   $('clear').click();
   const i=groups.findIndex(g=>!tracks.left.groups.some(l=>l.stop===g.stop));
   seek(groups[i].stop);$('a').click();$('b').click();choosePart('left');
   check(part==='both','empty AB');
   $('clear').click();mode(false);choosePart('right');seek(groups[0].stop);setPlay(true);
   check(voices.size>0&&[...voices.keys()].every(n=>finger(n,frame)),'demo');
   setPlay(false);return counts;
  });
  assert.deepEqual(result,[580,484,874]);assert.deepEqual(errors,[]);
  console.log('PASS hands, MIDI, preview, AB and audio',result);
 }finally{await browser.close()}
})()
