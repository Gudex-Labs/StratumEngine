'use strict';
const {test}=require('node:test'),assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),ts=require('typescript');
const mod={exports:{}};new Function('exports','module',ts.transpileModule(fs.readFileSync(path.join(__dirname,'../src/numeric-edit.ts'),'utf8'),{compilerOptions:{module:ts.ModuleKind.CommonJS,target:ts.ScriptTarget.ES2022}}).outputText)(mod.exports,mod);
const parse=mod.exports.parseNumericDraft;
test('inspector accepts ordinary signed decimal input and decimal commas',()=>{for(const [raw,value] of [['42',42],['-1.25',-1.25],[' 2,5 ',2.5],['.5',.5],['+0',0],['1e2',100]])assert.equal(parse(raw),value);});
test('inspector rejects empty, incomplete and nonfinite numeric drafts',()=>{for(const raw of ['',' ','-','.',',','1e','1,2,3','NaN','Infinity','0x10','1e999'])assert.equal(parse(raw),undefined);});
