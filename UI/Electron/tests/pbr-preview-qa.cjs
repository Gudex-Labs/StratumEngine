'use strict';
const assert=require('node:assert/strict');
const {measurePreviewPixels,requireVisiblePreview}=require('./material-preview-qa.cjs');
function pbrGraph(values={},base=[.55,.3,.12]){
 const nodes=[{id:'base',type:'VectorParameter',x:0,y:0,value:base},{id:'out',type:'Output',x:500,y:0,value:null}];
 const links=[{from:'base',to:'out',pin:'Base Color'}];
 const defaults={'Metallic':0,'Specular':.5,'Roughness':.45,'Emissive Color':[0,0,0],'Ambient Occlusion':1};
 for(const [i,[pin,value]] of Object.entries({...defaults,...values}).entries()){
   const id='p'+i;nodes.push({id,type:Array.isArray(value)?'VectorParameter':'Constant',x:200,y:80+i*100,value});links.push({from:id,to:'out',pin});
 }
 return {version:1,nodes,links};
}
function changedPixels(a,b){assert.equal(a.length,b.length);let changed=0;for(let i=54;i<a.length;i+=3)if(Math.max(Math.abs(a[i]-b[i]),Math.abs(a[i+1]-b[i+1]),Math.abs(a[i+2]-b[i+2]))>=3)changed++;return changed;}
async function verifyPbrPreview(request,backend,side,camera){
 const validate=require('../desktop/material-editor.cjs').validateMaterialPreview;
 const render=async(graph)=>{const frame=validate(await request({graph,primitive:'sphere',camera}));assert.equal(frame.execution,'graph');assert.equal(frame.backend,backend);assert.equal(frame.width,side);const bmp=Buffer.from(frame.url.split(',')[1],'base64');const metrics=measurePreviewPixels(bmp,side,camera.background);requireVisiblePreview(metrics);return {bmp,metrics};};
 const base=await render(pbrGraph()),counts={};
 for(const [pin,value] of Object.entries({'Metallic':1,'Roughness':.9,'Specular':1,'Ambient Occlusion':0})){
   const variant=await render(pbrGraph({[pin]:value}));counts[pin]=changedPixels(base.bmp,variant.bmp);assert.ok(counts[pin]>=Math.max(20,side*side*.001),`${backend}: ${pin} must change surface pixels (${counts[pin]})`);
   if(pin==='Ambient Occlusion')assert.ok(variant.metrics.center.reduce((a,b)=>a+b,0)<base.metrics.center.reduce((a,b)=>a+b,0),`${backend}: AO must darken ambient contribution`);
 }
 const black=await render(pbrGraph({'Specular':0},[0,0,0]));const glow=await render(pbrGraph({'Specular':0,'Emissive Color':[.8,0,0]},[0,0,0]));
 assert.ok(glow.metrics.center[0]>black.metrics.center[0]+60&&glow.metrics.center[0]>glow.metrics.center[1]+60,`${backend}: emissive must light black base`);
 const restored=await render(pbrGraph());assert.equal(changedPixels(base.bmp,restored.bmp),0,`${backend}: PBR cache must restore pixels`);
 console.log(`PASS ${backend} PBR native preview: ${JSON.stringify(counts)}, emissive ${glow.metrics.center.join(',')}`);
 return counts;
}
function packedPbrGraph(albedo,data,channel='g'){
 const graph=pbrGraph({Metallic:.8});
 graph.version=2;
 graph.nodes[0]={...graph.nodes[0],type:'TextureSample',value:albedo};
 const roughness=graph.links.find(link=>link.pin==='Roughness');
 const node=graph.nodes.find(n=>n.id===roughness.from);
 Object.assign(node,{type:'TextureChannel',value:{texture:data,channel}});
 return graph;
}

async function verifyPackedPbrPreview(request,backend,albedo,data,camera){
 const validate=require('../desktop/material-editor.cjs').validateMaterialPreview;
 const render=async graph=>{
  const frame=validate(await request({primitive:'sphere',graph,camera}));
  assert.equal(frame.execution,'graph');assert.equal(frame.backend,backend);
  const bytes=Buffer.from(frame.url.split(',')[1],'base64');
  requireVisiblePreview(measurePreviewPixels(bytes,frame.width,camera.background));
  return bytes;
 };
 const first=await render(packedPbrGraph(albedo,data,'r'));
 const rougher=await render(packedPbrGraph(albedo,data,'g'));
 const changedAlbedo=await render(packedPbrGraph(data,data,'g'));
 const roughnessPixels=changedPixels(first,rougher),albedoPixels=changedPixels(rougher,changedAlbedo);
 assert.ok(roughnessPixels>30,`${backend}: second texture must affect roughness (${roughnessPixels} pixels)`);
 assert.ok(albedoPixels>100,`${backend}: first texture must affect the surface color (${albedoPixels} pixels)`);
 assert.equal(changedPixels(first,await render(packedPbrGraph(albedo,data,'r'))),0);
 console.log(`PASS ${backend} separate material texture slots: ${roughnessPixels} roughness pixels, ${albedoPixels} albedo pixels`);
 return {roughnessPixels,albedoPixels};
}
module.exports={pbrGraph,verifyPbrPreview,packedPbrGraph,verifyPackedPbrPreview};
