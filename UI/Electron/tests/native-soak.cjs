'use strict';
// Opt-in integration QA. Run against the actual Windows native bridge, not a fixture.
const assert=require('node:assert/strict');
const path=require('node:path');
const {performance}=require('node:perf_hooks');
const {Bridge}=require('./diagnostic-bridge.cjs');
async function run(){
 const exe=path.resolve(process.argv[2]||'../../out/windows-msvc/bin/Release/StratumEditorGpuTest.exe');
 const sizes=[[640,360],[800,450],[960,540]];
 const modes=['lit','unlit','wireframe'];
 const results=[];
 for(let cycle=0;cycle<3;cycle++){
  const bridge=new Bridge(exe,[],{cwd:path.dirname(exe)});
  const start=performance.now();let last=0,peakMs=0;
  try{
   const ready=await bridge.ready;assert.equal(ready.version,'0.1.0-editor.hwnd.8');assert.equal(ready.protocol,1);
   for(let i=0;i<40;i++){
    const [width,height]=sizes[i%sizes.length], angle=i*.15;
    const params={width,height,mode:modes[i%modes.length],ortho:i%7===0,camera:{eye:[-680*Math.cos(angle),-680*Math.sin(angle),305],target:[0,0,58],orthoHalfHeight:305}};
    const t=performance.now();
    const [frame,status]=await Promise.all([bridge.request('frame',params),bridge.request('status')]);
    peakMs=Math.max(peakMs,performance.now()-t);
    assert.equal(frame.width,width);assert.equal(frame.height,height);assert.equal(frame.rgba.length,width*height*4);
    assert.ok(frame.stats.frames>last);last=frame.stats.frames;assert.ok(frame.stats.draws>0);
    assert.equal(frame.stats.errors,0);assert.equal(frame.stats.debugHigh,0);assert.equal(status.errors,0);
   }
   assert.equal(bridge.pending.size,0,'No unconsumed RPC replies');
   const ms=performance.now()-start;results.push({cycle:cycle+1,frames:40,elapsedMs:Math.round(ms),peakFrameAndStatusMs:Math.round(peakMs)});
  }finally{await bridge.close()}
  assert.equal(bridge.child.exitCode,0,'Bridge must exit normally after shutdown');
 }
 console.log(JSON.stringify({test:'native-soak',frames:120,results,note:'RPC timings include startup and varying sizes; not Electron display FPS'},null,2));
 console.log('PASS 3 native lifecycles, 120 frames, concurrent status requests, resize and shutdown');
}
run().catch(e=>{console.error(e);process.exitCode=1});
