'use strict';
const {test}=require('node:test');
const assert=require('node:assert/strict');
const {measurePreviewPixels,requireVisiblePreview,requireCenteredLitCube}=require('./material-preview-qa.cjs');
const side=384;
function frame({background=[48,48,48],object=[184,184,183],region=[96,96,288,288]}={}){
  const b=Buffer.alloc(54+side*side*3);
  b.write('BM');b.writeUInt32LE(b.length,2);b.writeUInt32LE(54,10);b.writeUInt32LE(40,14);b.writeInt32LE(side,18);b.writeInt32LE(side,22);b.writeUInt16LE(1,26);b.writeUInt16LE(24,28);
  for(let y=0;y<side;++y)for(let x=0;x<side;++x){
    const rgb=region&&x>=region[0]&&x<region[2]&&y>=region[1]&&y<region[3]?object:background;
    const i=54+(y*side+x)*3;b[i]=rgb[2];b[i+1]=rgb[1];b[i+2]=rgb[0];
  }return b;
}
test('neutral lit material passes coverage and center illumination without requiring chroma',()=>{
  // Current preview.frag at -Y face with the QA light direction yields nearly
  // equal RGB channels; the old max-min>3 check would reject this valid image.
  const m=measurePreviewPixels(frame(),side,.03);
  assert.deepEqual(m.center,[184,184,183]);assert.equal(m.expectedBackground,48);
  assert.equal(m.foreground,side*side/4);assert.equal(m.centerLit,81);
  assert.ok(Math.max(...m.center)-Math.min(...m.center)<=3);
  assert.doesNotThrow(()=>requireCenteredLitCube(m));
});
test('preview QA rejects blank, wrong-clear, tiny, dark and off-center default cube frames',()=>{
  const measure=(o)=>measurePreviewPixels(frame(o),side,.03);
  for(const o of [{region:null},{region:null,background:[184,184,183]},{region:[192,192,193,193]},{object:[55,55,55]},{region:[20,20,140,140]},{region:[0,0,384,384]}]){
    assert.throws(()=>requireCenteredLitCube(measure(o)));
  }
  // Orbit/pan/plane may legitimately move the object away from the center.
  assert.doesNotThrow(()=>requireVisiblePreview(measure({region:[20,20,140,140]})));
});
test('preview QA decodes BGR24 center correctly and verifies changed sRGB clear',()=>{
  const red=measurePreviewPixels(frame({object:[190,12,15]}),side,.03);
  assert.deepEqual(red.center,[190,12,15]);assert.equal(red.centerForeground,81);
  const blue=measurePreviewPixels(frame({object:[15,12,190]}),side,.03);
  assert.deepEqual(blue.center,[15,12,190]);
  const changed=measurePreviewPixels(frame({background:[124,124,124]}),side,.2);
  assert.equal(changed.expectedBackground,124);assert.doesNotThrow(()=>requireVisiblePreview(changed));
  assert.throws(()=>requireVisiblePreview(measurePreviewPixels(frame({background:[48,48,48]}),side,.2)));
  assert.throws(()=>measurePreviewPixels(Buffer.alloc(54),side,.03));
});
