'use strict';
const assert=require('node:assert/strict');
// The native bridge returns bottom-up BGR24 BMP. The preview background is
// linear RGB, with zero exposure and an sRGB output attachment. All accepted
// backgrounds are below the post shader's .65 highlight shoulder.
function measurePreviewPixels(bmp,side,background){
  assert.ok(Buffer.isBuffer(bmp)&&Number.isInteger(side)&&side>=32&&side%4===0&&bmp.length===54+side*side*3,'Unexpected preview BMP extent');
  assert.ok(Number.isFinite(background)&&background>=0&&background<=.3,'Unexpected preview clear value');
  const expected=Math.round(255*(background<=.0031308?12.92*background:1.055*Math.pow(background,1/2.4)-.055));
  const px=bmp.subarray(54),total=side*side;
  const rgb=(x,y)=>{const i=(y*side+x)*3;return [px[i+2],px[i+1],px[i]];};
  const delta=(p)=>Math.max(...p.map(v=>Math.abs(v-expected)));
  let foreground=0,backgroundCount=0;
  for(let i=0;i<px.length;i+=3){
    const d=Math.max(Math.abs(px[i]-expected),Math.abs(px[i+1]-expected),Math.abs(px[i+2]-expected));
    if(d>=12)++foreground;
    if(d<=3)++backgroundCount;
  }
  const samples=[],mid=side/2;
  for(let y=mid-4;y<=mid+4;++y)for(let x=mid-4;x<=mid+4;++x)samples.push(rgb(x,y));
  const center=[0,1,2].map(c=>samples.map(p=>p[c]).sort((a,b)=>a-b)[40]);
  const corners=[[4,4],[side-5,4],[4,side-5],[side-5,side-5]].map(([x,y])=>rgb(x,y));
  return {expectedBackground:expected,center,corners,foreground,backgroundCount,total,
    centerForeground:samples.filter(p=>delta(p)>=12).length,
    centerLit:samples.filter(p=>Math.min(...p)>=expected+40).length};
}
function requireVisiblePreview(m){
  const detail=JSON.stringify(m);
  assert.ok(m.foreground>=Math.ceil(m.total*.01),`Preview must contain a visible object (>=1% foreground): ${detail}`);
  assert.ok(m.backgroundCount>=Math.ceil(m.total*.01),`Preview must contain the expected sRGB background (>=1%): ${detail}`);
}
function requireCenteredLitCube(m){
  requireVisiblePreview(m);
  const detail=JSON.stringify(m);
  assert.ok(m.foreground>=Math.ceil(m.total*.05)&&m.foreground<=m.total*.85,`Default cube must cover 5–85% of the frame: ${detail}`);
  assert.ok(m.centerLit>=73,`Expected lit object at preview center (>=90% bright center samples): ${detail}`);
  assert.ok(m.corners.every(p=>p.every(v=>Math.abs(v-m.expectedBackground)<=3)),`Default cube must leave all four corners clear: ${detail}`);
}
module.exports={measurePreviewPixels,requireVisiblePreview,requireCenteredLitCube};
