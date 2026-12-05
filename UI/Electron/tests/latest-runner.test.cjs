'use strict';
const {test}=require('node:test');const assert=require('node:assert/strict');
const ops=import('../src/latest-runner.mjs');
test('preview queue is single-flight, coalesces pending requests and discards invalidated results',async()=>{
 const {latestRunner}=await ops,started=[],done=[],errors=[],resolvers=[];const flush=()=>new Promise(r=>setImmediate(r));
 const r=latestRunner(v=>{started.push(v);return new Promise(resolve=>resolvers.push(resolve));},v=>done.push(v),e=>errors.push(e));
 r.submit(1);r.submit(2);r.submit(3);assert.deepEqual(started,[1]);resolvers.shift()('one');await flush();assert.deepEqual(started,[1,3]);assert.deepEqual(done,['one']);
 r.invalidate();r.submit(4);resolvers.shift()('stale');await flush();assert.deepEqual(started,[1,3,4]);assert.deepEqual(done,['one']);r.close();resolvers.shift()('closed');await flush();assert.deepEqual(done,['one']);assert.deepEqual(errors,[]);
});
