'use strict';
const {test}=require('node:test'),assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),ts=require('typescript');
function load(name){const js=ts.transpileModule(fs.readFileSync(path.join(__dirname,'../src',name+'.ts'),'utf8'),{compilerOptions:{module:ts.ModuleKind.CommonJS,target:ts.ScriptTarget.ES2022}}).outputText;const m={exports:{}};new Function('exports','module',js)(m.exports,m);return m.exports;}
const c=load('camera'),cmd=load('commands');
const near=(a,b)=>a.forEach((v,i)=>assert.ok(Math.abs(v-b[i])<1e-7,`${a} != ${b}`));
test('free look preserves eye through horizontal and vertical rotations',()=>{let a=c.initialCamera();const eye=c.cameraPacket(a).eye;for(let i=0;i<120;i++){a=c.look(a,7,Math.sin(i)*12);near(c.cameraPacket(a).eye,eye);}assert.notDeepEqual(a.target,c.initialCamera().target);});
test('mouse right and down turn the view right and down',()=>{const a=c.initialCamera(),b=c.basis(a),dot=(x,y)=>x.reduce((n,v,i)=>n+v*y[i],0);assert.ok(dot(c.basis(c.look(a,15,0)).outward,b.right)<0);assert.ok(dot(c.basis(c.look(a,0,15)).outward,b.up)>0);});
test('orbit keeps target fixed and camera distance constant',()=>{const a=c.focusCamera(c.initialCamera(),[200,-150,70]),b=c.orbit(a,140,40);near(b.target,a.target);near([Math.hypot(...c.cameraPacket(b).eye.map((v,i)=>v-b.target[i]))],[a.distance]);});
test('focus copies a valid target and rejects invalid coordinates',()=>{const a=c.initialCamera(),p=[3,4,5],b=c.focusCamera(a,p);p[0]=9;assert.deepEqual(b.target,[3,4,5]);assert.equal(c.focusCamera(a,[NaN,0,0]),a);});
test('command search supports multiple terms and navigation wraps',()=>{assert.ok(cmd.matchesCommand('Orthographic projection','project ORTHO'));assert.ok(!cmd.matchesCommand('Lit shading','lit wire'));assert.equal(cmd.stepCommand(0,3,-1),2);assert.equal(cmd.stepCommand(2,3,1),0);assert.equal(cmd.stepCommand(0,0,1),0);});
