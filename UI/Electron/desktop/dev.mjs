import {createServer} from 'vite';
import {spawn} from 'node:child_process';
import electron from 'electron';
const server=await createServer();await server.listen();server.printUrls();
const child=spawn(electron,['.'],{stdio:'inherit',env:{...process.env,STRATUM_EDITOR_DEV:'1'},shell:false});
let done=false;async function finish(code){if(done)return;done=true;await server.close();process.exitCode=code;}
child.on('exit',code=>finish(code??1));child.on('error',e=>{console.error(e);finish(1);});
for(const signal of ['SIGINT','SIGTERM'])process.on(signal,()=>{child.kill();finish(0);});
