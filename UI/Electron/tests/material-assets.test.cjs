const {test}=require('node:test');
const assert=require('node:assert/strict');
const {Assets,textureBmp}=require('../desktop/assets.cjs');
function fixture(){
 const calls=[],material={preset:'brick',tint:[.25,.5,.75]};
 const bridge={request:async (method,p)=>{calls.push([method,p]);return p.command==='resolve'?{id:'material-id',kind:'material',material}:[];}};
 const levels={action:async(command,args)=>{calls.push(['world',{command,args}]);return {entities:[]};}};
 return {assets:new Assets({},bridge,levels,null,null,null),calls,material};
}
test('retired material authoring is rejected before native IPC',async()=>{
 const {assets,calls,material}=fixture();
 for(const command of ['material','updateMaterial','importMaterialX','exportMaterialX','compileMaterialGraph','compileShaderGraph'])
  await assert.rejects(assets.action(command,{material}),/retired/);
 assert.equal(calls.length,0);
});
test('material assignment is a single World transaction using only resolved values',async()=>{
 const {assets,calls}=fixture();await assets.action('assign',{id:'material-id',entity:42,material:{preset:'injected'}});
 assert.deepEqual(calls[1],['world',{command:'batch',args:{edits:[{command:'component',args:{id:42,key:'mesh',action:'update',values:{previewMaterial:'brick',tint:[.25,.5,.75,1],texture:'',materialAsset:'material-id'}}}]}}]);
 await assert.rejects(assets.action('instantiate',{id:'material-id'}),/cannot be instantiated/);
 assert.equal(calls.filter(([m])=>m==='world').length,1);
});
test('failed material assignment does not leave the asset manager busy',async()=>{
 const {assets}=fixture();const request=assets.bridge.request;assets.bridge.request=async()=>{throw Error('invalid descriptor')};
 await assert.rejects(assets.action('assign',{id:'material-id',entity:42}),/invalid descriptor/);
 assets.bridge.request=request;await assets.action('assign',{id:'material-id',entity:42});
});

test('texture import uses trusted picker, ignores cancelled selection and refuses renderer paths',async()=>{
 const {assets,calls}=fixture();assets.dialog={showOpenDialog:async()=>({canceled:true,filePaths:[]})};
 assert.equal(await assets.action('importTexture',{folder:''}),null);assert.equal(calls.length,0);
 await assert.rejects(assets.action('importTexture',{folder:'',source:'malicious.png'}),/Invalid texture import/);
 assets.dialog={showOpenDialog:async()=>({canceled:false,filePaths:['sample.png']})};
 await assets.action('importTexture',{folder:'Textures'});
 assert.equal(calls[0][1].command,'importTexture');assert.equal(calls[0][1].args.folder,'Textures');assert.ok(require('node:path').isAbsolute(calls[0][1].args.source));
});
test('texture thumbnail is an actual bounded BMP with BGR storage',()=>{
 const bmp=Buffer.from(textureBmp('ff8020'.repeat(4096)).split(',')[1],'base64');
 assert.equal(bmp.toString('ascii',0,2),'BM');assert.equal(bmp.readUInt32LE(18),64);assert.deepEqual([...bmp.subarray(54,57)],[32,128,255]);
 assert.throws(()=>textureBmp('abc'),/Invalid/);
});
test('imported material assignment forwards stable resolved texture reference',async()=>{
 const {assets,calls,material}=fixture();material.preset='none';material.texture='1ee5caf0-35c0-4484-8133-ba4329b532c4:1';
 await assets.action('assign',{id:'material-id',entity:42,texture:'../bad.png'});
 assert.equal(calls[1][1].args.edits[0].args.values.texture,material.texture);
});

test('MaterialX creation returns newly registered card and listing without reopening a folder',async()=>{
 const {assets,calls}=fixture();const created={id:'native-id',kind:'materialx',path:'Materials/NewMaterial.mtlx',name:'NewMaterial.mtlx'};
 assets.bridge.request=async(method,p)=>{calls.push([method,p]);return {id:created.id,items:[created]}};
 assert.deepEqual(await assets.action('createMaterialX',{folder:'Materials'}),{id:created.id,items:[created]});
 assert.deepEqual(calls,[['assets',{command:'createMaterialX',args:{folder:'Materials'}}]]);
 await assert.rejects(assets.action('createMaterialX',{folder:'',source:'outside.mtlx'}),/Invalid MaterialX destination/);
 assets.bridge.request=async()=>({id:'missing',items:[created]});
 await assert.rejects(assets.action('createMaterialX',{folder:''}),/Invalid MaterialX creation result/);
 assert.equal(assets.operationBusy,false);
});
test('MaterialX authoring requests forward only allowed project IDs and XML documents',async()=>{
 const {assets,calls}=fixture();const id='native-id',xml='<materialx version="1.39"/>';
 for(const [command,args] of [['materialxCatalog',{offset:0,count:16}],['materialxRead',{id}],['materialxGenerate',{id,xml}],['materialxSave',{id,xml,expectedXml:xml}]]){
  await assets.action(command,args);assert.deepEqual(calls.at(-1),['assets',{command,args}]);
 }
 const count=calls.length;
 await assert.rejects(assets.action('materialxGenerate',{id,source:'arbitrary GLSL'}),/Invalid MaterialX request/);
 await assert.rejects(assets.action('materialxSave',{id,xml}),/Invalid MaterialX save/);
 await assert.rejects(assets.action('materialxRead',{path:'outside.mtlx'}),/Invalid MaterialX request/);
 assert.equal(calls.length,count);assert.equal(assets.operationBusy,false);
});

test('MaterialX assignment validates native report and stores only a stable link, preserving local appearance',async()=>{
 const {assets,calls}=fixture();let supported=true;
 assets.bridge.request=async(method,p)=>{calls.push([method,p]);return p.command==='resolve'?{id:'mx-id',kind:'materialx'}:{previewCompatibility:{opaqueStandardSurface:supported,reason:'Transparent surface'}}};
 await assets.action('assign',{id:'mx-id',entity:42,materialAsset:'injected',texture:'outside'});
 assert.deepEqual(calls.map(c=>c[1].command),['resolve','materialxGenerate','batch']);
 assert.deepEqual(calls[2][1].args.edits[0].args.values,{materialAsset:'mx-id'});
 supported=false;await assert.rejects(assets.action('assign',{id:'mx-id',entity:42}),/Transparent surface/);
 await assert.rejects(assets.action('instantiate',{id:'mx-id'}),/cannot be instantiated/);
 assert.equal(calls.filter(([m])=>m==='world').length,1);
 assert.equal(assets.operationBusy,false);
});
