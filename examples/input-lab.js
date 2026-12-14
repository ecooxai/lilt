/* Trusted local test page. JavaScript exercises the browser's C APIs; no network. */
const $=id=>document.getElementById(id);
const view=$("monitor");
let stream;
function show(note,detail){
  $("signal").textContent=note;
  $("status").textContent=detail;
  document.title=note;
}
function revoke(){
  if(stream) stream.getTracks().forEach(t=>t.stop());
  view.srcObject=null;
  stream=null;
}
async function sourceList(){
  const devices=await navigator.mediaDevices.enumerateDevices();
  $("sources").textContent=devices.length ? devices.map(d=>d.label).join(" · ") : "No sources allowed";
}
async function sample(track){
  const processor=new MediaStreamTrackProcessor({track});
  const reader=processor.readable.getReader();
  const {done,value}=await reader.read();
  if(done) throw Error("track ended");
  const size=value.allocationSize({planeIndex:0});
  const bytes=new Uint8Array(size+8);
  bytes.fill(127);
  await value.copyTo(bytes.subarray(4,size+4),{planeIndex:0});
  value.close();
  reader.releaseLock();
  if(bytes[3]!==127||bytes[size+4]!==127) throw Error("sample bounds");
  if(track.kind==="audio"){
    if(size!==960 || value.numberOfFrames!==480 || value.sampleRate!==48000)throw Error("audio format");
    for(let i=4;i<size+4;++i)if(bytes[i]!==0) throw Error("non-silent");
    return "Silent · 480 samples";
  }
  if(size!==320*180*4 || view.videoWidth!==320 || view.videoHeight!==180)throw Error("video format");
  const blue=bytes[6];
  if(blue!==255 && blue!==0)throw Error("color");
  for(let i=4;i<size+4;i+=4){
    if(bytes[i]||bytes[i+1]||bytes[i+2]!==blue||bytes[i+3]!==255)throw Error("frame pixels");
  }
  return blue ? "Blue · 320 × 180" : "Black · 320 × 180";
}
async function begin(video,audio){
  revoke();
  try{
    stream=await navigator.mediaDevices.getUserMedia({video,audio});
    if(!stream.active||stream.getTracks().length!==Number(video)+Number(audio))throw Error("tracks");
    stream.getTracks().forEach(track=>track.addEventListener("ended",()=>{
      if(!stream)return;
      revoke();show("Permission ended","Request again in Settings");
    }));
    let frame="No video",sound="No audio";
    if(video){
      view.srcObject=stream;
      await view.play();
      if(view.paused||view.srcObject!==stream)throw Error("playback");
      frame=await sample(stream.getVideoTracks()[0]);
    }
    if(audio) sound=await sample(stream.getAudioTracks()[0]);
    show(frame,sound);
  }catch(e){
    revoke();
    show(e.name,e.name==="NotAllowedError" ? "Allow the requested sources in Settings" : e.message);
  }
}
$("start").onclick=()=>begin(true,true);
$("camera").onclick=()=>begin(true,false);
$("audio").onclick=()=>begin(false,true);
$("stop").onclick=()=>{revoke();show("Stopped","Tracks ended by page")};
async function observePermissions(){
  const names=["camera","microphone","display-capture"];
  const statuses=await Promise.all(names.map(name=>navigator.permissions.query({name})));
  const labels=["Camera","Microphone","Screen"];
  function refresh(){
    $("permissions").textContent=statuses.map((s,i)=>labels[i]+" "+s.state).join(" · ");
  }
  for(const status of statuses)status.addEventListener("change",refresh);
  refresh();
}
observePermissions();
navigator.mediaDevices.addEventListener("devicechange",sourceList);
sourceList();
