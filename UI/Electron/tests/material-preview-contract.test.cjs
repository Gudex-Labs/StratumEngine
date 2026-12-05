'use strict';
const {test}=require('node:test');const assert=require('node:assert/strict');
const {validateMaterialPreview}=require('./material-preview-contract.cjs');
function previewFrame(backend='OpenGL'){
 const side=backend==='Vulkan'?384:192,size=54+side*side*3,bmp=Buffer.alloc(size);bmp.write('BM');bmp.writeUInt32LE(size,2);bmp.writeUInt32LE(54,10);bmp.writeUInt32LE(40,14);bmp.writeInt32LE(side,18);bmp.writeInt32LE(side,22);bmp.writeUInt16LE(1,26);bmp.writeUInt16LE(24,28);
 return {url:'data:image/bmp;base64,'+bmp.toString('base64'),backend,width:side,height:side};
}
test('material preview validates actual backend and bounded BMP payload',()=>{
 for(const backend of ['OpenGL','Vulkan']){const frame=previewFrame(backend);assert.deepEqual(validateMaterialPreview(frame),frame);assert.throws(()=>validateMaterialPreview({...frame,width:frame.width+1}),/Invalid/);assert.throws(()=>validateMaterialPreview({...frame,url:frame.url.slice(0,-4)}),/Invalid/);assert.throws(()=>validateMaterialPreview({...frame,backend:'fake'}),/Invalid/);const bytes=Buffer.from(frame.url.split(',')[1],'base64');bytes.writeUInt16LE(32,28);assert.throws(()=>validateMaterialPreview({...frame,url:'data:image/bmp;base64,'+bytes.toString('base64')}),/Invalid/);}
});

test('preview execution label is validated against the actual backend',()=>{
 const gl={...previewFrame(),execution:'materialx',compiled:1};assert.deepEqual(validateMaterialPreview(gl),gl);
 const vk={...previewFrame('Vulkan'),execution:'descriptor'};assert.deepEqual(validateMaterialPreview(vk),vk);
 assert.deepEqual(validateMaterialPreview({...vk,execution:'materialx',compiled:1}),{...vk,execution:'materialx',compiled:1});
 assert.throws(()=>validateMaterialPreview({...gl,execution:'fake'}),/execution/);
 assert.throws(()=>validateMaterialPreview({...gl,execution:'graph'}),/execution/);
 assert.throws(()=>validateMaterialPreview({...gl,compiled:2}),/compiled/);
 assert.throws(()=>validateMaterialPreview({...gl,compiled:undefined}),/compiled/);
});
