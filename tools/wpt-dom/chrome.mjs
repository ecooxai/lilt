// Chromium COMPARATOR only: a private debugging pipe to an isolated test profile.
import {spawn} from 'node:child_process';
import {writeFileSync,readFileSync} from 'node:fs';
import {resolve} from 'node:path';
const [, , origin, manifest, out] = process.argv;
const chrome=spawn(process.env.CHROME||'google-chrome',
  ['--headless','--no-first-run','--disable-default-apps','--disable-background-networking',
   '--disable-sync','--disable-extensions','--disable-gpu','--no-default-browser-check',
   '--user-data-dir='+resolve(out,'profile'),'--remote-debugging-pipe','about:blank'],
  {stdio:['ignore','ignore','inherit','pipe','pipe']});
const cmds=new Map();
let n=0,buf='',ready;
chrome.stdio[4].setEncoding('utf8');
chrome.stdio[4].on('data',s=>{
  buf+=s;
  for(let i; (i=buf.indexOf('\0'))>=0;){
    const m=JSON.parse(buf.slice(0,i));buf=buf.slice(i+1);
    if(m.id && cmds.has(m.id)){cmds.get(m.id)(m);cmds.delete(m.id);}
    if(m.method==='Page.loadEventFired' && ready){ready();ready=null;}
  }
});
function req(method,params={},sessionId){
  return new Promise((resolve,reject)=>{
    const id=++n;
    const timeout=setTimeout(()=>reject(new Error(method+' timed out')),8000);
    cmds.set(id,m=>{clearTimeout(timeout);if(m.error)reject(new Error(JSON.stringify(m.error)));else resolve(m.result);});
    chrome.stdio[3].write(JSON.stringify({id,method,params,sessionId})+'\0');
  });
}
try{
  const version=await req('Browser.getVersion');
  console.log(version.product);
  writeFileSync(resolve(out,'version.txt'),version.product);
  const {targetId}=await req('Target.createTarget',{url:'about:blank'});
  const {sessionId}=await req('Target.attachToTarget',{targetId,flatten:true});
  const run=(method,params={})=>req(method,params,sessionId);
  await run('Page.enable');
  await run('Emulation.setDeviceMetricsOverride',{width:800,height:600,mobile:false,deviceScaleFactor:1});
  for(const [key,path] of Object.entries(JSON.parse(readFileSync(manifest)))){
    const event=new Promise(r=>ready=r);
    const nav=await run('Page.navigate',{url:origin+'/'+path});
    if(nav.errorText)throw new Error(nav.errorText);
    const abort=AbortSignal.timeout(7000);
    await Promise.race([event,new Promise((r,j)=>abort.addEventListener('abort',()=>j(new Error('load timeout: '+path))))]);
    const expression=key.startsWith("up-")
      ? 'globalThis.__reference'
      : 'document.title';
    const ev=await run('Runtime.evaluate',{expression,awaitPromise:true,returnByValue:true});
    if(ev.exceptionDetails)throw new Error('cannot collect '+path+' '+ev.exceptionDetails.text);
    writeFileSync(resolve(out,key+'.json'), JSON.stringify(ev.result.value));
  }
  await req('Browser.close');
} catch(e){ console.error(e);chrome.kill();process.exitCode=1; }
