'use strict';
const {test}=require('node:test');const assert=require('node:assert/strict');
const fs=require('node:fs/promises');const {ShaderValidator,spirvStats}=require('../desktop/shader-validation.cjs');
// Minimal synthetic word stream for structural parser testing only. The real
// GLSL compiler is exercised by materials.shader_graph_sdk on Windows.
function fixture(){const b=Buffer.alloc(32);[0x07230203,0x00010300,0,10,0,0x00020001,1,0x00010000].forEach((w,i)=>b.writeUInt32LE(w,i*4));return b;}
const source={version:1,openGL:'#version 450 core\n// GL',vulkan:'#version 450 core\n// VK'};
test('SPIR-V structural statistics count words and reject corrupt or truncated streams',()=>{
 assert.deepEqual(spirvStats(fixture()),{bytes:32,instructions:2,version:'1.3'});
 for(const [offset,value] of [[0,0],[4,0],[12,0],[16,1],[20,0],[20,0x00050001]]){const b=fixture();b.writeUInt32LE(value,offset);assert.throws(()=>spirvStats(b),/Invalid SPIR-V/);}
 assert.throws(()=>spirvStats(fixture().subarray(0,27)),/Invalid/);
 assert.throws(()=>spirvStats(Buffer.alloc(262148)),/Invalid/);
});
test('SDK validation uses fixed targets, isolated temp files, and caches only complete source pairs',async()=>{
 const calls=[];let identity='sdk-v1';
 const compiler=async()=>({executable:'trusted-glslc',identity});
 const execute=async(exe,args,options)=>{assert.equal(exe,'trusted-glslc');assert.equal(options.shell,false);assert.equal(options.timeout,10000);assert.equal(args[1],'-fshader-stage=fragment');assert.equal(args[2],'-O');assert.equal(args[4],'-o');calls.push({args,options,source:await fs.readFile(args[3],'utf8')});await fs.writeFile(args[5],fixture());};
 const validator=new ShaderValidator({compiler,execute});const result=await validator.build(source);
 assert.equal(result.cached,false);assert.equal(result.openGL.instructions,2);assert.equal(result.vulkan.bytes,32);assert.equal(calls.length,2);assert.equal(calls[0].args[0],'--target-env=opengl');assert.equal(calls[1].args[0],'--target-env=vulkan1.1');assert.equal(calls[1].source,source.vulkan);
 await assert.rejects(fs.stat(calls[0].options.cwd),/ENOENT/);
 assert.equal((await validator.build(source)).cached,true);assert.equal(calls.length,2);
 assert.notEqual((await validator.build({...source,vulkan:source.vulkan+'\n// changed'})).key,result.key);assert.equal(calls.length,4);
 identity='sdk-v2';assert.notEqual((await validator.build(source)).key,result.key);assert.equal(calls.length,6);
 for(let i=0;i<9;i++)await validator.build({...source,openGL:source.openGL+'\n// '+i});assert.equal(validator.cache.size,8);
});
test('SDK compile failures do not become cache hits, delete temporary data and release busy state',async()=>{
 let fail=true,lastDir,release;const gate=new Promise(r=>release=r);
 const validator=new ShaderValidator({compiler:async()=>({executable:'trusted',identity:'sdk'}),execute:async(exe,args,options)=>{lastDir=options.cwd;if(fail){await gate;throw Object.assign(Error('failure'),{stderr:'compiler diagnostic'});}await fs.writeFile(args[5],fixture());}});
 const work=validator.build(source);await assert.rejects(validator.build(source),/already running/);release();await assert.rejects(work,/compiler diagnostic/);assert.equal(validator.cache.size,0);assert.equal(validator.busy,false);await assert.rejects(fs.stat(lastDir),/ENOENT/);
 fail=false;assert.equal((await validator.build(source)).cached,false);
 await assert.rejects(validator.build({...source,vulkan:'arbitrary'}),/Invalid native shader/);
});
