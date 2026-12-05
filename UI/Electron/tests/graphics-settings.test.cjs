'use strict';
const {test}=require('node:test');const assert=require('node:assert/strict');const fs=require('node:fs');const os=require('node:os');const path=require('node:path');
const {GraphicsStore,initialApi,bridgePath,checkHandshake,GraphicsStartupError,startWithFallback,waitForPresentation,stopBridge,versions}=require('../desktop/graphics-settings.cjs');
const {Bridge}=require('../desktop/bridge.cjs');
test('graphics preferences persist atomically, default safely and reject invalid values',()=>{
 const dir=fs.mkdtempSync(path.join(os.tmpdir(),'stratum-graphics-'));try{const s=new GraphicsStore(dir);assert.deepEqual(s.read(),{api:'OpenGL',warning:''});s.write('Vulkan');assert.equal(new GraphicsStore(dir).read().api,'Vulkan');s.write('OpenGL');assert.equal(s.read().api,'OpenGL');assert.deepEqual(fs.readdirSync(dir),['graphics-settings-v1.json']);assert.throws(()=>s.write('Direct3D'),/Invalid/);assert.equal(s.read().api,'OpenGL');fs.writeFileSync(s.file,'{"schemaVersion":1,"api":"bogus"}');assert.equal(s.read().api,'OpenGL');assert.match(s.read().warning,/unreadable/);fs.writeFileSync(s.file,'{');assert.equal(s.read().api,'OpenGL');}finally{fs.rmSync(dir,{recursive:true,force:true});}
});
test('startup override is session-only and paths cannot select arbitrary executables',()=>{
 assert.equal(initialApi('Vulkan',undefined),'Vulkan');assert.equal(initialApi('Vulkan','OpenGL'),'OpenGL');assert.equal(initialApi('OpenGL','Vulkan'),'Vulkan');assert.equal(initialApi('Vulkan','unknown'),'Vulkan');assert.equal(path.basename(bridgePath('/root','Release','Vulkan')),'StratumEditorBridgeVulkan.exe');assert.throws(()=>bridgePath('/root','Release','../../test'),/Invalid/);
});
test('handshake requires exact API, version, native HWND and graphics ABI',()=>{
 const r={protocol:1,version:versions.Vulkan,backend:'hwnd',graphicsContract:1,graphicsApi:'Vulkan'};assert.equal(checkHandshake('Vulkan',r),r);for(const override of [{graphicsApi:'OpenGL'},{version:'old'},{backend:'binary'},{graphicsContract:2},{protocol:2}])assert.throws(()=>checkHandshake('Vulkan',{...r,...override}),/mismatch/);
});
test('Vulkan initialization failure falls back once; data errors and failed OpenGL do not retry',async()=>{
 const seen=[];const warn=[];assert.equal(await startWithFallback('Vulkan',async api=>{seen.push(api);if(api==='Vulkan')throw new GraphicsStartupError(new Error('driver'));return api;},async e=>warn.push(e.message)),'OpenGL');assert.deepEqual(seen,['Vulkan','OpenGL']);assert.deepEqual(warn,['driver']);
 seen.length=0;await assert.rejects(startWithFallback('Vulkan',async api=>{seen.push(api);throw new Error('broken project');},()=>assert.fail('unexpected fallback')),/broken project/);assert.deepEqual(seen,['Vulkan']);
 seen.length=0;await assert.rejects(startWithFallback('Vulkan',async api=>{seen.push(api);throw new GraphicsStartupError(new Error(api));},()=>{}),/OpenGL/);assert.deepEqual(seen,['Vulkan','OpenGL']);
});
test('first frame verification rejects stale frames and errors, accepts only matching presentation',async()=>{
 const stats={presented:3,width:96,height:96,errors:0};let count=0;const fake={request:async method=>{assert.equal(method,'hwndStatus');count++;return {stats,camera:{configuration:count===1?1:2,presented:count===2?2:3}};}};assert.equal(await waitForPresentation(fake,2,{attempts:3,pause:async()=>{}}),stats);assert.equal(count,3);await assert.rejects(waitForPresentation({request:async()=>({stats,camera:{configuration:1,presented:3}})},2,{attempts:2,pause:async()=>{}}),/timeout/);await assert.rejects(waitForPresentation({request:async()=>({stats:{...stats,errors:1},camera:{configuration:2,presented:3}})},2,{attempts:1}),/reported errors/);
});
test('native bridge stop waits for process exit before another backend can start',async()=>{
 const b=new Bridge(process.execPath,['-e',`const rl=require('node:readline').createInterface({input:process.stdin});console.log('STRATUM_RPC '+JSON.stringify({id:0,ok:true,result:{}}));rl.on('line',line=>{const q=JSON.parse(line);console.log('STRATUM_RPC '+JSON.stringify({id:q.id,ok:true,result:{}}));if(q.method==='shutdown'){rl.close();setTimeout(()=>process.exit(0),50);}});`]);await b.ready;await stopBridge(b);assert.notEqual(b.child.exitCode,null);assert.equal(b.closed,true);
});
