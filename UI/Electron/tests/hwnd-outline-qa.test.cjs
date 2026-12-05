'use strict';
const {test}=require('node:test');const assert=require('node:assert/strict');
const {outlineMasks,countOrange,hasBothOutlines}=require('./hwnd-outline-qa.cjs');
const view={width:100,height:100},crop={width:200,height:200};
const geometry={limited:false,outlines:[{id:1,edges:[[[40,20],[60,20]]]},{id:2,edges:[[[40,80],[60,80]]]}]};
const make=()=>({crop,pixels:Buffer.alloc(crop.width*crop.height*4)});
const paint=(image,x,y)=>{const i=(y*crop.width+x)*4;image.pixels.set([40,155,255,255],i);};
const stroke=(image,y)=>{for(let x=80;x<120;x++)paint(image,x,y);};
test('outline QA uses projected geometry at scaled desktop resolution, and requires both objects',()=>{
 const masks=outlineMasks(geometry,[1,2],view,crop),blank=make(),one=make(),both=make();
 stroke(one,40);stroke(both,40);stroke(both,160);
 const baseline=countOrange(blank,masks);
 assert.deepEqual(baseline,[0,0]);assert.deepEqual(countOrange(one,masks),[40,0]);
 assert.equal(hasBothOutlines(baseline,countOrange(one,masks)),false);
 assert.equal(hasBothOutlines(baseline,countOrange(both,masks)),true);
});
test('outline QA rejects unrelated orange pixels, unchanged baseline and missing native geometry',()=>{
 const masks=outlineMasks(geometry,[1,2],view,crop),unrelated=make(),baseline=make();
 stroke(unrelated,75);stroke(unrelated,125);stroke(baseline,40);stroke(baseline,160);
 assert.deepEqual(countOrange(unrelated,masks),[0,0]);
 const unchanged=countOrange(baseline,masks);assert.equal(hasBothOutlines(unchanged,unchanged),false);
 assert.throws(()=>outlineMasks({...geometry,limited:true},[1,2],view,crop),/budget/);
 assert.throws(()=>outlineMasks({...geometry,outlines:geometry.outlines.slice(0,1)},[1,2],view,crop),/No projected/);
});
