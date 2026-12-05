'use strict';
const fs=require('node:fs/promises');
const path=require('node:path');
const os=require('node:os');
const {execFile}=require('node:child_process');
const {promisify}=require('node:util');
const {createHash}=require('node:crypto');
const run=promisify(execFile);
const maxSource=32768,maxBinary=262144;
// This is a bounded structural reader, not a SPIR-V semantic validator.
// The real compiler must succeed before its output is inspected.
function spirvStats(bytes){
 if(!Buffer.isBuffer(bytes)||bytes.length<24||bytes.length>maxBinary||bytes.length%4||bytes.readUInt32LE(0)!==0x07230203||bytes.readUInt32LE(12)===0||bytes.readUInt32LE(16)!==0)throw Error('Invalid SPIR-V header');
 const version=bytes.readUInt32LE(4);if(version<0x10000||version>0x10600||(version&255)!==0)throw Error('Invalid SPIR-V version');
 let count=0;for(let offset=20;offset<bytes.length;){const words=bytes.readUInt32LE(offset)>>>16;if(!words||offset+words*4>bytes.length)throw Error('Invalid SPIR-V instruction length');offset+=words*4;++count;}
 return {bytes:bytes.length,instructions:count,version:`${(version>>>16)&255}.${(version>>>8)&255}`};
}
async function sdkCompiler(){
 // The path comes only from the trusted desktop environment, never IPC or a graph.
 const sdk=process.env.VULKAN_SDK;
 if(!sdk||!path.isAbsolute(sdk))throw Error('Vulkan SDK is not configured. Set VULKAN_SDK and restart the editor.');
 const executable=path.join(sdk,'Bin','glslc.exe');
 const stat=await fs.stat(executable).catch(()=>null);
 if(!stat?.isFile())throw Error('Vulkan SDK glslc.exe is unavailable.');
 return {executable,identity:JSON.stringify([executable,stat.size,stat.mtimeMs])};
}
class ShaderValidator {
 constructor({compiler=sdkCompiler,execute=run}={}){this.compiler=compiler;this.execute=execute;this.cache=new Map();this.busy=false;}
 async build(shader){
  if(this.busy)throw Error('Shader compiler already running');
  this.busy=true;let temp;
  try{
   if(shader?.version!==1||![shader.openGL,shader.vulkan].every(s=>typeof s==='string'&&s.startsWith('#version 450 core\n')&&s.length<=maxSource))throw Error('Invalid native shader source');
   const compiler=await this.compiler();
   const key=createHash('sha256').update(JSON.stringify([1,compiler.identity,shader.openGL,shader.vulkan])).digest('hex');
   if(this.cache.has(key)){const result=this.cache.get(key);this.cache.delete(key);this.cache.set(key,result);return {...result,cached:true};}
   temp=await fs.mkdtemp(path.join(os.tmpdir(),'stratum-shader-'));
   const result={key,cached:false,openGL:null,vulkan:null};
   for(const [backend,target] of [['openGL','opengl'],['vulkan','vulkan1.1']]){
    const source=path.join(temp,`${backend}.frag`),output=path.join(temp,`${backend}.spv`);
    await fs.writeFile(source,shader[backend],{encoding:'utf8',flag:'wx'});
    try{await this.execute(compiler.executable,[`--target-env=${target}`,'-fshader-stage=fragment','-O',source,'-o',output],{cwd:temp,windowsHide:true,shell:false,timeout:10000,maxBuffer:65536});}
    catch(e){throw Error(`${backend} shader compilation failed: ${String(e?.stderr||e?.message||e).slice(0,4000)}`);}
    const stat=await fs.stat(output);if(!stat.isFile()||stat.size>maxBinary)throw Error('Invalid compiler output size');
    result[backend]=spirvStats(await fs.readFile(output));
   }
   // Cache only complete successes, bounded to eight shader pairs in memory.
   if(this.cache.size>=8)this.cache.delete(this.cache.keys().next().value);this.cache.set(key,result);
   return result;
  }finally{try{if(temp)await fs.rm(temp,{recursive:true,force:true});}finally{this.busy=false;}}
 }
}
module.exports={ShaderValidator,spirvStats};
