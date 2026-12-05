'use strict';
const {test}=require('node:test');
const assert=require('node:assert/strict');
const {assertAlbedoFixture}=require('./texture-fixture.cjs');
function image({swapped=false,topDown=false,transparent=false}={}){
  const bytes=Buffer.alloc(8+256*256*4);bytes.write('STRTEX01');
  for(let y=0;y<256;y++)for(let x=0;x<256;x++){
    const top=topDown?y<128:y>=128;
    const rgb=top?(x<128?[240,20,15]:[20,220,30]):(x<128?[15,40,240]:[245,210,20]);
    if(swapped)[rgb[0],rgb[2]]=[rgb[2],rgb[0]];
    bytes.set([...rgb,255],8+(y*256+x)*4);
  }
  if(transparent)bytes[11+4*123]=127;
  return bytes;
}
test('native texture fixture requires bottom-up RGBA and rejects swapped red/blue channels',()=>{
  assert.doesNotThrow(()=>assertAlbedoFixture(image(),'PNG',4));
  assert.throws(()=>assertAlbedoFixture(image({swapped:true}),'PNG',4),/channel order/);
  assert.throws(()=>assertAlbedoFixture(image({topDown:true}),'PNG',4),/vertical flip/);
});
test('native texture fixture rejects nonopaque, truncated, and corrupt resources',()=>{
  assert.throws(()=>assertAlbedoFixture(image({transparent:true}),'PNG',4),/opaque alpha/);
  assert.throws(()=>assertAlbedoFixture(image().subarray(0,-4),'PNG',4),/texture size/);
  const bad=image();bad.write('BADMAGIC');assert.throws(()=>assertAlbedoFixture(bad,'PNG',4),/signature/);
});
