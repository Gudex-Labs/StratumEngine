'use strict';
const assert=require('node:assert/strict');
function distribution(values){
 const sorted=values.filter(x=>typeof x==='number'&&Number.isFinite(x)&&x>=0).sort((a,b)=>a-b);
 if(!sorted.length)return null;
 const q=p=>sorted[Math.ceil(p*sorted.length)-1];return {n:sorted.length,p50:q(.5),p95:q(.95)};
}
function summarizeSwaps(rows){
 assert.equal(rows.length,1000,'Expected exactly 1000 native benchmark samples');
 const intervals=[];
 for(let i=0;i<rows.length;i++){
  const r=rows[i];assert.equal(r.errors,0);assert.equal(r.debugHigh,0);assert.equal(r.framebufferReadBytes,0);
  assert.ok(Number.isFinite(r.atMs)&&r.atMs>=0);assert.ok(r.draws>0);
  if(i){assert.equal(r.presented,rows[i-1].presented+1,'Native swap sequence gap');assert.ok(r.atMs>rows[i-1].atMs);intervals.push(r.atMs-rows[i-1].atMs);}
 }
 const first=rows[0],last=rows.at(-1);
 for(const row of rows){assert.equal(row.width,first.width);assert.equal(row.height,first.height);assert.equal(row.mode,first.mode);}
 const tags=new Set();const tagged=rows.filter(r=>Number.isSafeInteger(r.gpuTag)&&!tags.has(r.gpuTag)&&tags.add(r.gpuTag));
 return {samples:rows.length,extent:[first.width,first.height],drawable:[first.drawableWidth,first.drawableHeight],draws:last.draws,triangles:last.triangles,
  elapsedMs:last.atMs-first.atMs,swapsPerSecond:999000/(last.atMs-first.atMs),
  ms:{interval:distribution(intervals),frameLoop:distribution(rows.map(r=>r.frameMs)),submit:distribution(rows.map(r=>r.submitMs)),swap:distribution(rows.map(r=>r.swapMs)),gpuTagged:distribution(tagged.map(r=>r.gpuMs)),gpuReported:distribution(rows.map(r=>r.gpuMs))},
  firstStorageBytes:first.storageBytes??null,lastStorageBytes:last.storageBytes??null,firstResourceCount:first.resourceCount??null,lastResourceCount:last.resourceCount??null,
  droppedGpuQueries:last.gpuDroppedQueries??null,framebufferReadBytes:0,compositorDroppedFrames:null,inputToPhotonMs:null,vramBytes:null};
}
module.exports={distribution,summarizeSwaps};
