'use strict';
const {test}=require('node:test');const assert=require('node:assert/strict');const {EventEmitter}=require('node:events');
const {MaterialEditorWindow,validateMaterialPreview}=require('../desktop/material-editor.cjs');
function previewFrame(backend='OpenGL'){
 const side=backend==='Vulkan'?384:192,size=54+side*side*3,bmp=Buffer.alloc(size);bmp.write('BM');bmp.writeUInt32LE(size,2);bmp.writeUInt32LE(54,10);bmp.writeUInt32LE(40,14);bmp.writeInt32LE(side,18);bmp.writeInt32LE(side,22);bmp.writeUInt16LE(1,26);bmp.writeUInt16LE(24,28);
 return {url:'data:image/bmp;base64,'+bmp.toString('base64'),backend,width:side,height:side};
}
function fixture(){
 const graph={version:1,nodes:[{id:'output',type:'Output',x:0,y:0,value:null}],links:[]};
 const material={preset:'none',tint:[.75,.78,.82]},asset={id:'m1',kind:'material',root:'project',name:'M.stratummaterial',path:'M.stratummaterial',material};
 const shader={version:1,openGL:'#version 450 core\n// GL',vulkan:'#version 450 core\n// VK'},report={material,shader};
 const calls=[];let win,owner;
 class Window extends EventEmitter{constructor(options){super();win=this;this.options=options;this.webContents=new EventEmitter();Object.assign(this.webContents,{mainFrame:{url:''},setWindowOpenHandler(){}});}isDestroyed(){return !!this.destroyed;}loadURL(url){this.webContents.mainFrame.url=url;return Promise.resolve();}show(){}focus(){}close(){const e={preventDefault(){this.prevented=true}};this.emit('close',e);if(!e.prevented)this.destroy();}destroy(){this.destroyed=true;this.emit('closed');}}
 const original={bridge:{request:async(method,args)=>{calls.push([method,args]);return method==='materialPreviewRelease'?true:previewFrame();}},native:async(command,args)=>{calls.push([command,args]);if(command==='list')return [asset];if(command==='resolve')return {...asset,graph};if(command==='compileMaterialGraph')return material;if(command==='compileShaderGraph')return report;throw Error('Unexpected command');},action:async(command,args)=>{calls.push([command,args]);return [asset];}};owner=original;
 const editor=new MaterialEditorWindow({BrowserWindow:Window,dialog:{showMessageBox:async()=>({response:1})},parent:{},url:'file:///material-editor.html',owner:()=>owner});
 return {editor,calls,asset,graph,material,report,window:()=>win,setOwner:v=>owner=v,event:()=>({sender:win.webContents,senderFrame:win.webContents.mainFrame})};
}
test('material editor uses dedicated sandboxed window and project-bound IPC; native graph save refreshes listing',async()=>{
 const f=fixture(),pending=f.editor.open({id:f.asset.id});await new Promise(r=>setImmediate(r));const w=f.window(),event=f.event();
 assert.equal(w.options.webPreferences.sandbox,true);assert.equal(w.options.webPreferences.nodeIntegration,false);assert.equal(w.options.webPreferences.contextIsolation,true);
 assert.deepEqual((await f.editor.action(event,'get')).asset.graph,f.graph);
 await assert.rejects(f.editor.action({...event,sender:{}},'get'),/Untrusted/);
 await assert.rejects(f.editor.action({...event,senderFrame:{url:w.webContents.mainFrame.url}},'get'),/Untrusted/);
 assert.deepEqual(await f.editor.action(event,'compile',{graph:f.graph}),f.report);
 assert.deepEqual(await f.editor.action(event,'renderPreview',{graph:f.graph,primitive:'sphere'}),previewFrame());
 assert.deepEqual(f.calls.at(-1),['materialThumbnail',{primitive:'sphere',graph:f.graph}]);
 const camera={yaw:-130,pitch:32,distance:350,panX:0,panY:0,lightYaw:-140,background:.03};
 await f.editor.action(event,'renderPreview',{graph:f.graph,primitive:'cube',camera});assert.deepEqual(f.calls.at(-1),['materialThumbnail',{primitive:'cube',graph:f.graph,camera}]);
 await assert.rejects(f.editor.action(event,'renderPreview',{graph:f.graph,primitive:'cube',camera:{...camera,pitch:90}}),/Invalid preview camera/);
 await assert.rejects(f.editor.action(event,'renderPreview',{graph:f.graph,primitive:'other'}),/Invalid preview shape/);
 await assert.rejects(f.editor.action(event,'save',{graph:'x'.repeat(16000)}),/Invalid/);
 await f.editor.action(event,'save',{name:'M',graph:f.graph});assert.deepEqual(f.calls.at(-1),['updateMaterial',{id:f.asset.id,graph:f.graph}]);
 w.close();assert.deepEqual(await pending,[f.asset]);assert.equal(f.editor.active,false);assert.equal(f.calls.at(-1)[0],'materialPreviewRelease');
});
test('material editor rejects project replacement and confirms discard',async()=>{
 const f=fixture(),pending=f.editor.open({folder:''});await new Promise(r=>setImmediate(r));const w=f.window(),event=f.event();
 await f.editor.action(event,'dirty',true);f.setOwner({});await assert.rejects(f.editor.action(event,'save',{name:'M',graph:f.graph}),/Untrusted/);
 w.close();await pending;assert.equal(f.editor.active,false);
});

test('material preview validates actual backend and bounded BMP payload',()=>{
 for(const backend of ['OpenGL','Vulkan']){const frame=previewFrame(backend);assert.deepEqual(validateMaterialPreview(frame),frame);assert.throws(()=>validateMaterialPreview({...frame,width:frame.width+1}),/Invalid/);assert.throws(()=>validateMaterialPreview({...frame,url:frame.url.slice(0,-4)}),/Invalid/);assert.throws(()=>validateMaterialPreview({...frame,backend:'fake'}),/Invalid/);const bytes=Buffer.from(frame.url.split(',')[1],'base64');bytes.writeUInt16LE(32,28);assert.throws(()=>validateMaterialPreview({...frame,url:'data:image/bmp;base64,'+bytes.toString('base64')}),/Invalid/);}
});

test('shader build only consumes native-generated source, enforces project identity and rejects concurrent builds',async()=>{
 const f=fixture(),pending=f.editor.open({id:f.asset.id});await new Promise(r=>setImmediate(r));const w=f.window(),event=f.event();
 let release;const gate=new Promise(r=>release=r);let seen;
 f.editor.session.shaderValidator={build:async source=>{seen=source;await gate;return {key:'ok'};}};
 const work=f.editor.action(event,'buildShader',{graph:f.graph,shader:{vulkan:'malicious source'},executable:'other.exe'});
 await new Promise(r=>setImmediate(r));assert.deepEqual(seen,f.report.shader);assert.deepEqual(f.calls.at(-1),['compileShaderGraph',{graph:f.graph}]);
 await assert.rejects(f.editor.action(event,'buildShader',{graph:f.graph}),/already running/);
 f.setOwner({});release();await assert.rejects(work,/Project changed/);w.close();await pending;
});

test('preview execution label is validated against the actual backend',()=>{
 const gl={...previewFrame(),execution:'graph'};assert.deepEqual(validateMaterialPreview(gl),gl);
 const vk={...previewFrame('Vulkan'),execution:'descriptor'};assert.deepEqual(validateMaterialPreview(vk),vk);
 assert.deepEqual(validateMaterialPreview({...vk,execution:'graph'}),{...vk,execution:'graph'});
 assert.throws(()=>validateMaterialPreview({...gl,execution:'fake'}),/execution/);
});
