'use strict';
const {test}=require('node:test'),assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),ts=require('typescript');
const source=fs.readFileSync(path.join(__dirname,'../src/viewportLifecycle.ts'),'utf8');
const js=ts.transpileModule(source,{compilerOptions:{module:ts.ModuleKind.CommonJS,target:ts.ScriptTarget.ES2022}}).outputText;
const m={exports:{}};new Function('exports','module',js)(m.exports,m);const {viewportUnavailable}=m.exports;
test('background lifecycle distinguishes temporary pause, genuine offline and actual native payloads',()=>{
 assert.equal(viewportUnavailable({viewportUnavailable:'paused'}),'paused');
 assert.equal(viewportUnavailable({viewportUnavailable:'offline'}),'offline');
 for(const x of [null,undefined,0,{}, {stats:{presented:1},events:[]},{configuration:3,suspended:false},{version:'native-status'},{viewportUnavailable:'unexpected'}])assert.equal(viewportUnavailable(x),undefined);
});
