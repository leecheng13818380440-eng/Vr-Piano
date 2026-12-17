const assert=require('node:assert/strict'),fs=require('node:fs');
const src=fs.readFileSync(__dirname+'/core.js','utf8');
const file=fs.openSync(process.argv[2],'r');
const clip=Buffer.alloc(6523604);
assert.equal(fs.readSync(file,clip),clip.length);fs.closeSync(file);
const {groupNotes,projector,valid,Judge,whites,center}=new Function(src+';return {groupNotes,projector,valid,Judge,whites,center}')();
assert.equal(whites.length,43);
assert.equal(center(60),19.5);
const plane=[[.22,.2],[.85,.28],[.97,.76],[.07,.8]];
assert(valid(plane));assert(!valid([plane[0],plane[2],plane[1],plane[3]]));
const project=projector(plane);
[[0,0],[1,0],[1,1],[0,1]].forEach((p,i)=>project(...p).forEach((v,j)=>assert(Math.abs(v-plane[i][j])<1e-6)));
const groups=groupNotes(clip);
assert.equal(groups.length,874);
assert.equal(groups.flatMap(g=>g.keys).length,1473);
assert.deepEqual(groups[0].keys,[65,68]);
const judge=new Judge();
assert.equal(judge.input(61,true,0,[60]),'wrong');
judge.input(61,false,1);
judge.input(65,true,50,[65,68]);
assert.equal(judge.input(68,true,171,[65,68]),'late');
judge.held.clear();
for(const g of groups){
 const a=g.keys.map((n,i)=>judge.input(n,true,i*5,g.keys));
 assert.equal(a.at(-1),'ok');g.keys.forEach(n=>judge.input(n,false,60));
}
console.log('PASS 73 keys, perspective, 874 groups, 1473 attacks, wrong and late notes');

const {Segment,waterfallData}=new Function(src+';return {Segment,waterfallData}')();
const loop=new Segment();
assert(!loop.finish(1));
loop.start(10);assert(!loop.finish(9));assert(loop.finish(10));
assert(!loop.outside(10)&&loop.outside(11));
assert(loop.endFrame(groups)>groups[10].stop&&loop.endFrame(groups)<=groups[11].start);
loop.clear();assert.equal(loop.endFrame(groups),Infinity);
const attacks=waterfallData(clip,groups);
assert.equal(attacks.flat().length,1473);
attacks.forEach((list,i)=>list.forEach(note=>assert(note.end>groups[i].stop)));
console.log('PASS loop boundaries and waterfall durations');
