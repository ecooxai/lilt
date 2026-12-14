/* Isolated validation case; fixture requires one original <canvas id="view">.
 * A passing title verifies the encoder checks only, not physical presentation. */
(async function () {
    let checks = 0;
    const must = v => { if (!v) throw Error('check ' + (checks+1)); ++checks; };
    function rejects(fn) {
        let threw = false;
        try { fn(); } catch (_) { threw=true; }
        must(threw);
    }
    async function denies(fn) {
        let failed = false;
        try { await fn(); } catch (_) { failed=true; }
        must(failed);
    }
    const gpu=navigator.gpu, a=await gpu.requestAdapter();
    if (!a) { document.title='no-adapter'; return; }
    const fallback=await gpu.requestAdapter({forceFallbackAdapter:true});
    must(Boolean(fallback)===a.isFallbackAdapter);
    await denies(()=>gpu.requestAdapter({powerPreference:'fastest'}));
    await denies(()=>a.requestDevice({requiredFeatures:['impossible-feature']}));
    const d=await a.requestDevice();
    await denies(()=>a.requestDevice());
    const other=await (await gpu.requestAdapter()).requestDevice();
    const ctx=document.getElementById('view').getContext('webgpu');
    const format=gpu.getPreferredCanvasFormat();
    const config={device:d,format,alphaMode:'premultiplied'};
    rejects(()=>ctx.getCurrentTexture());
    rejects(()=>ctx.configure({...config,format:'bgra8unorm'}));
    rejects(()=>ctx.configure({...config,alphaMode:'opaque'}));
    rejects(()=>ctx.configure({...config,device:{}}));
    rejects(()=>document.createElement('canvas').getContext('webgpu'));
    ctx.configure(config);
    const stale=ctx.getCurrentTexture();
    must(stale===ctx.getCurrentTexture());
    ctx.unconfigure();
    rejects(()=>stale.createView());
    ctx.configure(config);
    const texture=ctx.getCurrentTexture(), view=texture.createView();
    const src='struct Out { @builtin(position) pos: vec4f, @location(0) color: vec4f }@vertex fn vs(@location(0) p: vec2f, @location(1) c: vec4f) -> Out { return Out(vec4f(p, 0., 1.), c); }@fragment fn fs(in: Out) -> @location(0) vec4f { return in.color; }';
    rejects(()=>d.createShaderModule({code:src+'\x00'}));
    rejects(()=>d.createShaderModule({code:'unapproved source'}));
    rejects(()=>d.createShaderModule({get code(){return src;}}));
    const module=d.createShaderModule({code:src});
    const desc={layout:'auto',vertex:{module,entryPoint:'vs',buffers:[{
        arrayStride:24,attributes:[
            {shaderLocation:0,offset:0,format:'float32x2'},
            {shaderLocation:1,offset:8,format:'float32x4'}]}]},
        fragment:{module,entryPoint:'fs',targets:[{format}]}};
    rejects(()=>other.createRenderPipeline(desc));
    rejects(()=>d.createRenderPipeline({...desc,primitive:{topology:'line-list'}}));
    rejects(()=>d.createRenderPipeline({...desc,vertex:{...desc.vertex,entryPoint:'main'}}));
    const pipeline=d.createRenderPipeline(desc);
    const floats = new Float32Array([99, -.75,-.75, 0,1,0,1, .75,-.75, 0,1,0,1, 0,.75, 0,1,0,1, 33]);
    const b=d.createBuffer({size:72,usage:40});
    rejects(()=>d.createBuffer({size:1<<20,usage:40}));
    rejects(()=>d.createBuffer({size:72,usage:32}));
    rejects(()=>d.queue.writeBuffer(b,0,floats));
    rejects(()=>d.queue.writeBuffer(b,1,floats,1,18));
    rejects(()=>other.queue.writeBuffer(b,0,floats,1,18));
    d.queue.writeBuffer(b,0,floats,1,18);
    const attachment={view,clearValue:[0,0,0,1],loadOp:'clear',storeOp:'store'};
    const render=(device,x)=>device.createCommandEncoder().beginRenderPass({colorAttachments:[x]});
    rejects(()=>render(other,attachment));
    rejects(()=>render(d,{...attachment,loadOp:'load'}));
    rejects(()=>render(d,{...attachment,clearValue:[0,0,1,.25]}));
    const enc=d.createCommandEncoder();
    const pass=enc.beginRenderPass({colorAttachments:[attachment]});
    rejects(()=>enc.finish());
    rejects(()=>pass.draw(3));
    pass.setPipeline(pipeline);
    pass.setVertexBuffer(0,b);
    rejects(()=>pass.draw(6));
    rejects(()=>pass.draw(3,2));
    pass.draw(3);
    rejects(()=>pass.draw(3));
    pass.end();
    rejects(()=>pass.end());
    const cmd=enc.finish();
    rejects(()=>enc.finish());
    rejects(()=>other.queue.submit([cmd]));
    rejects(()=>d.queue.submit([{},cmd]));
    d.queue.submit([cmd]);
    rejects(()=>d.queue.submit([cmd]));
    rejects(()=>texture.createView());
    b.destroy();
    rejects(()=>d.queue.writeBuffer(b,0,floats,1,18));
    d.destroy();
    rejects(()=>d.createCommandEncoder());
    document.title='validated:'+checks;
})().catch(e=>{document.title='failed:'+e.message;});
