'use strict';
const {test}=require('node:test');const assert=require('node:assert/strict');
const {graphProbeRegions,measureGraphProbe,matchesGraphProbe}=require('./hwnd-graph-qa.cjs');
const view={width:160,height:100},crop={width:320,height:200};
const bounds=[[65,35,95,65],[20,10,40,30],[120,70,140,90]];
const outlines={limited:false,outlines:bounds.map(([l,t,r,b],i)=>({id:i+1,edges:[[[l,t],[r,t]],[[r,t],[r,b]],[[r,b],[l,b]],[[l,b],[l,t]]]}))};
const regions=graphProbeRegions(outlines,[1,2,3],view,crop);
const make=(colors,background=[30,30,30])=>{
  const pixels=Buffer.alloc(crop.width*crop.height*4);
  for(let y=0;y<crop.height;y++)for(let x=0;x<crop.width;x++){
    const n=bounds.findIndex(([l,t,r,b])=>x>=l*2&&x<r*2&&y>=t*2&&y<b*2);
    const [r,g,b]=n<0?background:colors[n];pixels.set([b,g,r,255],(y*crop.width+x)*4);
  }
  return {crop,pixels};
};
const gray=[225,229,234],red=[255,0,0],blue=[0,0,255];
const measure=colors=>measureGraphProbe(make(colors),regions);
const baseline=measure([gray,gray,gray]);
test('unlit graph probe accepts correctly projected red, blue and restored red even with only three unique colors',()=>{
  assert.deepEqual(regions[0],{id:1,left:145,right:175,top:85,bottom:115});
  assert.ok(matchesGraphProbe(baseline,'neutral'));
  const image=make([red,gray,gray]);const colors=new Set();for(let i=0;i<image.pixels.length;i+=4)colors.add(image.pixels.readUInt32LE(i)&0xffffff);
  assert.equal(colors.size,3);assert.ok(colors.size<=60,'Reproduce the previous false rejection by global color count');
  const r=measureGraphProbe(image,regions),b=measure([blue,gray,gray]);
  assert.ok(matchesGraphProbe(r,'red',baseline));assert.ok(matchesGraphProbe(b,'blue',baseline));assert.ok(matchesGraphProbe(r,'red',baseline));
  assert.deepEqual(b[0].rgb,blue);
});
test('graph probe rejects unchanged, missing, swapped channels, wrong object, flat screen and altered reference cubes',()=>{
  for(const colors of [[gray,gray,gray],[[0,0,0],gray,gray],[blue,gray,gray],[gray,red,gray],[red,red,red],[red,[180,180,180],gray]])assert.equal(matchesGraphProbe(measure(colors),'red',baseline),false);
  assert.equal(matchesGraphProbe(measure([red,gray,gray]),'blue',baseline),false);
  const blank=make([red,red,red],red);assert.equal(matchesGraphProbe(measureGraphProbe(blank,regions),'red',baseline),false);
  const tiny=make([gray,gray,gray]);tiny.pixels.set([0,0,255,255],(100*crop.width+160)*4);assert.equal(matchesGraphProbe(measureGraphProbe(tiny,regions),'red',baseline),false);
});
test('graph probe rejects missing, clipped, undersized and overlapping projected geometry',()=>{
  assert.throws(()=>graphProbeRegions({...outlines,limited:true},[1,2,3],view,crop));
  assert.throws(()=>graphProbeRegions(outlines,[1,2,4],view,crop));
  assert.throws(()=>graphProbeRegions(outlines,[1,1,3],view,crop));
  for(const edges of [[[[0,-2],[30,30]]],[[[65,35],[67,37]]]])assert.throws(()=>graphProbeRegions({...outlines,outlines:[{id:1,edges},...outlines.outlines.slice(1)]},[1,2,3],view,crop));
  assert.throws(()=>measureGraphProbe({crop,pixels:Buffer.alloc(12)},regions));
});
