'use strict';
const {test}=require('node:test');const assert=require('node:assert/strict');
const fs=require('node:fs');const path=require('node:path');
const root=path.join(__dirname,'..');const read=p=>fs.readFileSync(path.join(root,p),'utf8');
test('retired Material Editor has no window, IPC handler, renderer entry or graph editing source',()=>{
 for(const p of ['material-editor.html','desktop/material-editor.cjs','desktop/material-editor-preload.cjs','src/MaterialEditor.tsx','src/material-editor.css','src/material-graph-ops.mjs','src/material-graph-ops.d.mts','src/material-workspace.mjs','src/material-workspace.d.mts'])assert.equal(fs.existsSync(path.join(root,p)),false,p);
 assert.doesNotMatch(read('vite.config.mjs'),/material-editor\.html/);
 assert.doesNotMatch(read('desktop/main.cjs'),/stratum:material-editor|MaterialEditorWindow/);
 assert.doesNotMatch(read('src/ContentBrowser.tsx'),/action\('openMaterialEditor'|action\('importMaterialX'|action\('exportMaterialX'/);
});
test('texture authoring survives removal of old material window',()=>{
 assert.match(read('vite.config.mjs'),/texture-editor\.html/);
 assert.match(read('desktop/main.cjs'),/stratum:texture-editor/);
 assert.match(read('src/TextureEditor.tsx'),/latest-runner\.mjs/);
 assert.match(read('src/ContentBrowser.tsx'),/openTextureEditor/);
});
