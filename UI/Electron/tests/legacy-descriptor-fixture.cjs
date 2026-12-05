// Test-only fixture writer. The production asset API cannot author legacy materials.
const fs=require('node:fs'),path=require('node:path');
let tick=0;
async function legacyDescriptor(project,asset,relative,material,{create=false}={}){
 const file=path.join(project.root,'Content',relative);
 fs.writeFileSync(file,JSON.stringify({format:'StratumMaterial',version:1,material}),{flag:create?'wx':'w'});
 // Force distinct stamps even on filesystems with coarse timestamp precision.
 const stamp=new Date(Date.now()+(++tick)*2000);fs.utimesSync(file,stamp,stamp);
 const result=(await asset('list')).find(x=>x.path===relative&&!x.missing);
 if(!result||result.error)throw Error('Invalid legacy descriptor fixture: '+relative);
 return result;
}
module.exports={legacyDescriptor};
