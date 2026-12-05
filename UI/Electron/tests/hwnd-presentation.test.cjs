'use strict';
const {test}=require('node:test');
const assert=require('node:assert/strict');
const {descriptor,surface,editorSettings}=require('../desktop/hwnd-presentation.cjs');

test('HWND descriptor preserves all pointer bits and validates exact x64 buffer',()=>{
  const b=Buffer.alloc(8);
  b.writeBigUInt64LE(0xfedcba9876543210n);
  assert.equal(descriptor({getNativeWindowHandle:()=>b},123),'fedcba9876543210:123');
  assert.throws(()=>descriptor({getNativeWindowHandle:()=>Buffer.alloc(4)},123));
  assert.throws(()=>descriptor({getNativeWindowHandle:()=>Buffer.alloc(8)},123));
});

test('popup rectangles use the same DIP conversion as the native surface',()=>{
  const areas=surface({left:40,top:100,right:600,bottom:500,visible:true,
    occlusions:[{left:-10,top:85,right:140,bottom:180}]},1.25,[760,650],true,10);
  assert.equal(areas.visible,true);
  assert.deepEqual(areas.occlusions,[{left:0,top:106.25,right:175,bottom:225}]);
  assert.throws(()=>surface({left:0,top:0,right:400,bottom:400,visible:true,
    occlusions:[{left:0,top:0,right:10,bottom:Infinity}]},1,[700,650],true,11));
});

test('native editor settings accept supported inputs and reject invalid handles and view parameters',()=>{
  const base={projection:'perspective',selection:[524289],tool:'translate',space:'world',snap:50,
    brushMode:'face',brushIndex:2,speed:1,showStats:true,focus:[0,10,30],reset:0,focusRequest:1,modal:false,popup:false,fov:51};
  assert.deepEqual(editorSettings(base),base);
  assert.throws(()=>editorSettings({...base,selection:[-1]}));
  assert.throws(()=>editorSettings({...base,focus:[0,NaN,0]}));
  assert.throws(()=>editorSettings({...base,projection:'stereo'}));
});

test('surface uses zoom once in DIP, clips to the client and coalesces invisible bounds',()=>{
  assert.deepEqual(surface({left:10,top:20,right:800,bottom:600,visible:true},1.25,[750,600],true,4),
    {left:12.5,top:25,right:750,bottom:600,visible:true,generation:4});
  assert.equal(surface({left:10,top:20,right:60,bottom:80,visible:true},1,[750,600],false,5).visible,false);
  assert.throws(()=>surface({left:NaN,top:20,right:60,bottom:80,visible:true},1,[750,600],true,6));
});

test('editor settings preserve large generation-tagged selection handles',()=>{
 const base={projection:'top',selection:[2**32+1],tool:'select',space:'world',snap:0,brushMode:'object',brushIndex:0,speed:1,showStats:true,focus:null,reset:0,focusRequest:0,modal:false,popup:false,fov:51};
 assert.deepEqual(editorSettings(base),base);
 assert.throws(()=>editorSettings({...base,selection:[Number.MAX_SAFE_INTEGER+1]}));
});

test("rotation snap packet is optional, validated, and independent of translation",()=>{const base={projection:"top",selection:[],tool:"rotate",space:"world",snap:50,brushMode:"object",brushIndex:0,speed:1,showStats:true,focus:null,reset:0,focusRequest:0,modal:false,popup:false,fov:51};assert.deepEqual(editorSettings({...base,rotationStep:30}),{...base,rotationStep:30});assert.deepEqual(editorSettings(base),base);assert.throws(()=>editorSettings({...base,rotationStep:0}));assert.throws(()=>editorSettings({...base,rotationStep:NaN}));});

test("scale snap packet accepts only supported percentage increments",()=>{const base={projection:"top",selection:[],tool:"scale",space:"local",snap:50,brushMode:"object",brushIndex:0,speed:1,showStats:true,focus:null,reset:0,focusRequest:0,modal:false,popup:false,fov:51};assert.deepEqual(editorSettings({...base,scaleStep:25}),{...base,scaleStep:25});assert.deepEqual(editorSettings(base),base);assert.throws(()=>editorSettings({...base,scaleStep:0}));assert.throws(()=>editorSettings({...base,scaleStep:NaN}));});

test('game view packet is optional, boolean and preserves selection and tool',()=>{
 const base={projection:'perspective',selection:[42,43],tool:'scale',space:'local',snap:50,brushMode:'object',brushIndex:0,speed:1,showStats:true,focus:null,reset:0,focusRequest:0,modal:false,popup:false,fov:51};
 assert.deepEqual(editorSettings({...base,gameView:true}),{...base,gameView:true});
 assert.deepEqual(editorSettings({...base,gameView:false}),{...base,gameView:false});
 assert.deepEqual(editorSettings(base),base);
 assert.throws(()=>editorSettings({...base,gameView:'true'}));
});
