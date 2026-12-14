// Chromium COMPARATOR only: a private debugging pipe to an isolated test profile.
import {spawn} from 'node:child_process';
import {writeFileSync,mkdirSync,mkdtempSync,rmSync} from 'node:fs';
import {createServer} from 'node:http';
import {resolve} from 'node:path';
mkdirSync('tmp',{recursive:true});
const out=mkdtempSync(resolve('tmp','chrome-ua-'));
let observed,declared;
const server=createServer((req,res)=>{
  if(req.url==='/ua')observed=req.headers['user-agent'];
  res.writeHead(200,{'Content-Type':'text/html'});res.end('<title>Local UA check</title>');
});
await new Promise(r=>server.listen(0,'127.0.0.1',r));
const url='http://127.0.0.1:'+server.address().port+'/ua';
const chrome=spawn(process.env.CHROME||'google-chrome',
  ['--ozone-platform=x11','--no-first-run','--disable-default-apps','--disable-background-networking',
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
    if(m.method==='Network.requestWillBeSent'&&m.params.request.url===url)
      declared=m.params.request.headers['User-Agent']||m.params.request.headers['user-agent'];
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

  await run('Network.enable');
  const local=await run('Runtime.evaluate',{expression:'navigator.userAgent',returnByValue:true});
  const jsUA=local.result.value;
  console.log("Chrome navigator",jsUA);
  if(jsUA!==version.userAgent)throw Error("Default Chrome userAgent mismatch");
  writeFileSync(resolve('tmp','chrome-navigator.ua'),jsUA);
  try{await run('Page.navigate',{url});}catch(e){console.error('No complete response on local HTTP');}
  console.log("Request event:",declared||"none","echo:",observed||"none");
  if(declared && declared!==jsUA) throw Error("event UA mismatch");
  if(observed && observed!==jsUA) throw Error("HTTP UA mismatch");
  await req("Browser.close");
} catch(e){ console.error(e);chrome.kill();process.exitCode=1; }
finally {
  server.closeAllConnections();server.close();
  if(chrome.exitCode===null && chrome.signalCode===null)
     await new Promise(r=>{chrome.once('close',r);setTimeout(()=>{chrome.kill();r()},2000).unref();});
  rmSync(out,{recursive:true,force:true});
}

