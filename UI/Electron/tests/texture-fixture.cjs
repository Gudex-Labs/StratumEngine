'use strict';
const assert=require('node:assert/strict');
const side=256;
// Coordinates here are in the original image's top-down orientation, not storage order.
const quadrants=[
  {name:'upper-left red',x:64,y:64,rgb:[240,20,15]},
  {name:'upper-right green',x:192,y:64,rgb:[20,220,30]},
  {name:'lower-left blue',x:64,y:192,rgb:[15,40,240]},
  {name:'lower-right yellow',x:192,y:192,rgb:[245,210,20]},
];
function assertAlbedoFixture(bytes,label,tolerance){
  const magic=bytes.toString('ascii',0,8);
  assert.ok(magic==='STRTEX01'||magic==='STRTEX02',`${label}: texture signature`);
  const header=magic==='STRTEX02'?20:8;
  const width=header===20?bytes.readUInt32LE(8):side,height=header===20?bytes.readUInt32LE(12):side;
  assert.equal(bytes.length,header+width*height*4,`${label}: texture size`);
  if(header===20)assert.equal(bytes.readUInt32LE(16),1,`${label}: sRGB format`);
  // Preserve the old corner check as well as interior samples away from borders.
  for(const q of quadrants){
    const cornerX=q.x<side/2?0:width-1,cornerY=q.y<side/2?0:height-1;
    for(const [x,y] of [[Math.floor(q.x*width/side),Math.floor(q.y*height/side)],[cornerX,cornerY]]){
      const offset=header+((height-1-y)*width+x)*4;
      const actual=[...bytes.subarray(offset,offset+4)];
      assert.ok(q.rgb.every((v,c)=>Math.abs(actual[c]-v)<=tolerance),
        `${label}: ${q.name} at (${x},${y}) expected RGB ${q.rgb} ±${tolerance}, got RGBA ${actual} (check WIC channel order and vertical flip)`);
    }
  }
  for(let i=header+3;i<bytes.length;i+=4){
    if(bytes[i]!==255)assert.fail(`${label}: expected opaque alpha at pixel ${(i-header-3)/4}, got ${bytes[i]}`);
  }
}
module.exports={assertAlbedoFixture};
