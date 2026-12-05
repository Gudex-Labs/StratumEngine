'use strict';
const {test}=require('node:test');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const path=require('node:path');
const root=path.resolve(__dirname,'../../..');
const manifest=name=>JSON.parse(fs.readFileSync(path.join(root,'modules',name,'manifest.json'),'utf8'));
test('RenderDemo explicitly requires the editor asset module which owns texture service v1',()=>{
  const demo=manifest('RenderDemo'),assets=manifest('Assets');
  assert.ok(demo.dependencies.some(d=>d.id===assets.id&&d.version===assets.version&&d.required===true),
    'Core only permits service queries from declared dependencies');
  assert.ok(assets.provides.some(s=>s.id==='stratum.assets.texture'&&s.version===1));
  assert.deepEqual(demo.profiles,['editor']);assert.deepEqual(assets.profiles,['editor']);
});
