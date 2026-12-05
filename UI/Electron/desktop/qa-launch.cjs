'use strict';
const fs=require('node:fs'),path=require('node:path');const {readProject}=require('./projects.cjs');
function qaLaunch(root,env=process.env){
 if(!env.STRATUM_QA_PROJECT&&!env.STRATUM_QA_PROFILE&&!env.STRATUM_QA_RESULT)return null;
 if(!env.STRATUM_QA_PROJECT||!env.STRATUM_QA_PROFILE)throw new Error('QA requires both an isolated project and profile');
 const base=fs.realpathSync(path.join(root,'out','qa'));
 const inside=p=>{const real=fs.realpathSync(p),rel=path.relative(base,real);if(!rel||rel==='..'||rel.startsWith('..'+path.sep)||path.isAbsolute(rel))throw new Error('QA paths must be inside out/qa');return real;};
 const project=readProject(inside(env.STRATUM_QA_PROJECT)),profile=inside(env.STRATUM_QA_PROFILE);
 if(project.name!=='ViewportValidation'||!fs.statSync(profile).isDirectory())throw new Error('Expected disposable ViewportValidation and profile directory');
 if(path.relative(project.root,profile)===''||path.relative(project.root,profile).split(path.sep)[0]!=='..')throw new Error('QA profile must be separate from project');
 let result=null;if(env.STRATUM_QA_RESULT){if(!path.isAbsolute(env.STRATUM_QA_RESULT))throw new Error('QA result path must be absolute');result=path.join(inside(path.dirname(env.STRATUM_QA_RESULT)),path.basename(env.STRATUM_QA_RESULT));}
 return {project,profile,result};
}
module.exports={qaLaunch};
