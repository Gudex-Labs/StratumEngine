const {test}=require('node:test');
const assert=require('node:assert/strict');
const {Assets,textureBmp}=require('../desktop/assets.cjs');
function fixture(){
 const calls=[],material={preset:'brick',tint:[.25,.5,.75]};
 const bridge={request:async (method,p)=>{calls.push([method,p]);return p.command==='resolve'?{id:'material-id',kind:'material',material}:[];}};
 const levels={action:async(command,args)=>{calls.push(['world',{command,args}]);return {entities:[]};}};
 return {assets:new Assets({},bridge,levels,null,null,null),calls,material};
}
test('material creation and update use native asset commands',async()=>{
 const {assets,calls,material}=fixture();
 await assets.action('material',{name:'Brick',folder:'Materials',material});
 await assets.action('updateMaterial',{id:'material-id',material});
 assert.deepEqual(calls.map(([m,p])=>[m,p.command]),[['assets','material'],['assets','updateMaterial']]);
});
test('material assignment is a single World transaction using only resolved values',async()=>{
 const {assets,calls}=fixture();await assets.action('assign',{id:'material-id',entity:42,material:{preset:'injected'}});
 assert.deepEqual(calls[1],['world',{command:'batch',args:{edits:[{command:'component',args:{id:42,key:'mesh',action:'update',values:{previewMaterial:'brick',tint:[.25,.5,.75,1],texture:'',materialAsset:'material-id'}}}]}}]);
 await assert.rejects(assets.action('instantiate',{id:'material-id'}),/cannot be instantiated/);
 assert.equal(calls.filter(([m])=>m==='world').length,1);
});
test('failed material save/assignment does not leave the asset manager busy',async()=>{
 const {assets,material}=fixture();const request=assets.bridge.request;assets.bridge.request=async()=>{throw Error('invalid descriptor')};
 await assert.rejects(assets.action('material',{name:'Broken',material}),/invalid descriptor/);
 assets.bridge.request=request;await assets.action('material',{name:'Fixed',material});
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
