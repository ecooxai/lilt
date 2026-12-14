/* Private controlled fixture only: <canvas id="view" width="320" height="180"></canvas> */
(async function () {
    const source = 'struct Out { @builtin(position) pos: vec4f, @location(0) color: vec4f }@vertex fn vs(@location(0) p: vec2f, @location(1) c: vec4f) -> Out { return Out(vec4f(p, 0., 1.), c); }@fragment fn fs(in: Out) -> @location(0) vec4f { return in.color; }';
    const gpu = navigator.gpu;
    const adapter = await gpu.requestAdapter();
    if (!adapter) { document.title = 'no-adapter'; return; }
    const device = await adapter.requestDevice();
    const context = document.getElementById('view').getContext('webgpu');
    const format = gpu.getPreferredCanvasFormat();
    context.configure({device, format, alphaMode: 'premultiplied'});
    const module = device.createShaderModule({code:source});
    const pipeline = device.createRenderPipeline({
        layout:'auto',
        vertex:{module, entryPoint:'vs', buffers:[{
            arrayStride:24, attributes:[
                {shaderLocation:0, offset:0, format:'float32x2'},
                {shaderLocation:1, offset:8, format:'float32x4'}
            ]
        }]},
        fragment:{module, entryPoint:'fs', targets:[{format}]},
        primitive:{topology:'triangle-list'}
    });
    const positions = new Float32Array([
        -.75,-.75, 1,0,0,1,  .75,-.75, 0,1,0,1,  0,.75, 0,0,1,1
    ]);
    const buffer = device.createBuffer({
        size:positions.byteLength, usage:GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST
    });
    device.queue.writeBuffer(buffer, 0, positions);
    const encoder = device.createCommandEncoder();
    const pass = encoder.beginRenderPass({colorAttachments:[{
        view:context.getCurrentTexture().createView(),
        clearValue:{r:0,g:0,b:0,a:1}, loadOp:'clear', storeOp:'store'
    }]});
    pass.setPipeline(pipeline);
    pass.setVertexBuffer(0,buffer);
    pass.draw(3);
    pass.end();
    device.queue.submit([encoder.finish()]);
    document.title = 'submitted';
})().catch(e => { document.title = 'rejected: ' + e.message; });
