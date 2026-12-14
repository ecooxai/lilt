/* Private clear-only case: one original canvas with id=view. */
(async function(){
    const a=await navigator.gpu.requestAdapter();
    if(!a){document.title='no-adapter';return;}
    const d=await a.requestDevice(), e=d.createCommandEncoder();
    const c=document.getElementById('view').getContext('webgpu');
    c.configure({device:d,format:navigator.gpu.getPreferredCanvasFormat(),alphaMode:'premultiplied'});
    const pass=e.beginRenderPass({colorAttachments:[{view:c.getCurrentTexture().createView(),clearValue:[.5,0,0,1],loadOp:'clear',storeOp:'store'}]});
    pass.end();
    d.queue.submit([e.finish()]);
    document.title='clear';
})().catch(e=>{document.title='bad:'+e.message;});
