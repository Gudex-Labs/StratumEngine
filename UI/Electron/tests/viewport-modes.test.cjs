'use strict';
const {test}=require('node:test');const assert=require('node:assert/strict');const fs=require('node:fs');const path=require('node:path');const ts=require('typescript');
const source=fs.readFileSync(path.join(__dirname,'../src/viewportModes.ts'),'utf8');
const js=ts.transpileModule(source,{compilerOptions:{module:ts.ModuleKind.CommonJS,target:ts.ScriptTarget.ES2022}}).outputText;
function make(storage){const m={exports:{}};new Function('exports','module','localStorage',js)(m.exports,m,storage);return m.exports;}
test('viewport modes persist and malformed values fall back to Lit',()=>{const values=new Map();const storage={getItem:k=>values.get(k),setItem:(k,v)=>values.set(k,v)};const m=make(storage);for(const mode of m.VIEW_MODES){m.saveMode(mode);assert.equal(make(storage).loadMode(),mode);}m.saveMode('invalid');assert.equal(m.loadMode(),'lit');assert.equal(make().loadMode(),'lit');});
test('game view suppresses grid without changing the saved grid preference',()=>{const m=make();assert.equal(m.displayGrid(true,true),false);assert.equal(m.displayGrid(true,false),true);assert.equal(m.displayGrid(false,false),false);assert.equal(m.displayGrid(false,true),false);});
test('quality presets request only supported scale, shadows and anti-aliasing',()=>{const m=make();assert.deepEqual(m.QUALITY_PROFILES.low,{quality:.75,shadowSize:1024,aa:'off'});assert.deepEqual(m.QUALITY_PROFILES.medium,{quality:1,shadowSize:2048,aa:'fxaa'});assert.deepEqual(m.QUALITY_PROFILES.high,{quality:1,shadowSize:2048,aa:'msaa4'});});
