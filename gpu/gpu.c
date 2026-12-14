#define _POSIX_C_SOURCE 200809L
#include "gpu.h"
#include "profile.h"
#include <webgpu/wgpu.h>

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct LiltGpu {
    WGPUInstance instance;
    WGPUAdapter adapter;
    WGPUDevice device;
    WGPUQueue queue;
    WGPURenderPipeline triangle, mesh;
    WGPUTexture target;
    WGPUTextureView view;
    WGPUBuffer readback, vertices;
    uint32_t width, height;
    size_t vertex_capacity;
    atomic_int fault, ready, map;
    uint32_t limit;
};

static WGPUStringView sv(const char *s) {
    return (WGPUStringView){s, strlen(s)};
}

static void copy_label(char *out, size_t cap, WGPUStringView s) {
    if (!s.data || !cap) return;
    size_t n = s.length == WGPU_STRLEN ? strnlen(s.data, cap-1) : s.length;
    if (n >= cap) n = cap-1;
    memcpy(out, s.data, n);
    out[n] = 0;
}

static void error_cb(WGPUDevice const *device, WGPUErrorType type,
                     WGPUStringView message, void *user, void *unused) {
    (void)device; (void)type; (void)message; (void)unused;
    atomic_store(&((LiltGpu *)user)->fault, 1);
}

static void lost_cb(WGPUDevice const *device, WGPUDeviceLostReason reason,
                    WGPUStringView message, void *user, void *unused) {
    (void)device; (void)reason; (void)message; (void)unused;
    atomic_store(&((LiltGpu *)user)->fault, 1);
}

/* wgpu-native v29 completes requestAdapter and requestDevice synchronously.
 * Do not use this path for the web C API or browser JS promise callbacks. */
static void adapter_cb(WGPURequestAdapterStatus status, WGPUAdapter adapter,
                       WGPUStringView message, void *user, void *unused) {
    (void)message; (void)unused;
    LiltGpu *g = user;
    g->adapter = adapter;
    atomic_store(&g->ready, status == WGPURequestAdapterStatus_Success ? 1 :
                 status == WGPURequestAdapterStatus_Unavailable ? -1 : -2);
}

static void device_cb(WGPURequestDeviceStatus status, WGPUDevice device,
                      WGPUStringView message, void *user, void *unused) {
    (void)message; (void)unused;
    LiltGpu *g = user;
    g->device = device;
    atomic_store(&g->ready, status == WGPURequestDeviceStatus_Success ? 1 : -2);
}

static void map_cb(WGPUMapAsyncStatus status, WGPUStringView message, void *user,
                   void *unused) {
    (void)message; (void)unused;
    LiltGpu *g = user;
    atomic_store(&g->map, status == WGPUMapAsyncStatus_Success ? 1 : -1);
}

static void drop_target(LiltGpu *g) {
    if (g->readback) wgpuBufferRelease(g->readback);
    if (g->view) wgpuTextureViewRelease(g->view);
    if (g->target) wgpuTextureRelease(g->target);
    g->readback = NULL;
    g->view = NULL;
    g->target = NULL;
    g->width = g->height = 0;
}

void lg_close(LiltGpu *g) {
    if (!g) return;
    drop_target(g);
    if (g->vertices) wgpuBufferRelease(g->vertices);
    if (g->mesh) wgpuRenderPipelineRelease(g->mesh);
    if (g->triangle) wgpuRenderPipelineRelease(g->triangle);
    if (g->queue) wgpuQueueRelease(g->queue);
    if (g->device) {
        wgpuDeviceDestroy(g->device);
        wgpuDeviceRelease(g->device);
    }
    if (g->adapter) wgpuAdapterRelease(g->adapter);
    if (g->instance) wgpuInstanceRelease(g->instance);
    free(g);
}

static LgStatus init(LiltGpu *g, LgMode mode, LgInfo *out) {
    WGPUInstanceExtras extras = {0};
    extras.chain.sType = (WGPUSType)WGPUSType_InstanceExtras;
    extras.backends = WGPUInstanceBackend_Vulkan;
    WGPUInstanceDescriptor instance = WGPU_INSTANCE_DESCRIPTOR_INIT;
    instance.nextInChain = &extras.chain;
    g->instance = wgpuCreateInstance(&instance);
    if (!g->instance) return LG_UNAVAILABLE;

    WGPURequestAdapterOptions request = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    request.backendType = WGPUBackendType_Vulkan;
    request.forceFallbackAdapter = mode == LG_SOFTWARE;
    if (mode == LG_HARDWARE) request.powerPreference = WGPUPowerPreference_HighPerformance;
    WGPURequestAdapterCallbackInfo acb = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    acb.mode = WGPUCallbackMode_AllowSpontaneous;
    acb.callback = adapter_cb;
    acb.userdata1 = g;
    wgpuInstanceRequestAdapter(g->instance, &request, acb);
    if (g->ready == -1) return LG_UNAVAILABLE;
    if (g->ready != 1 || !g->adapter) return LG_ERROR;

    WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
    if (wgpuAdapterGetInfo(g->adapter, &info) != WGPUStatus_Success) return LG_ERROR;
    /* A software Vulkan driver is not a discrete/integrated GPU, even when
     * returned by a high-performance request. Unknown devices are not guessed. */
    LgMode kind = info.adapterType == WGPUAdapterType_CPU ? LG_SOFTWARE :
        (info.adapterType == WGPUAdapterType_DiscreteGPU ||
         info.adapterType == WGPUAdapterType_IntegratedGPU) ? LG_HARDWARE : 0;
    int usable = kind == mode && info.backendType == WGPUBackendType_Vulkan;
    if (usable) {
        out->mode = kind;
        out->vendor = info.vendorID;
        out->device = info.deviceID;
        copy_label(out->adapter, sizeof out->adapter, info.device);
        copy_label(out->driver, sizeof out->driver, info.description);
    }
    wgpuAdapterInfoFreeMembers(info);
    if (!usable) return LG_UNAVAILABLE;

    WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
    dd.deviceLostCallbackInfo.mode = WGPUCallbackMode_AllowSpontaneous;
    dd.deviceLostCallbackInfo.callback = lost_cb;
    dd.deviceLostCallbackInfo.userdata1 = g;
    dd.uncapturedErrorCallbackInfo.callback = error_cb;
    dd.uncapturedErrorCallbackInfo.userdata1 = g;
    WGPURequestDeviceCallbackInfo dcb = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dcb.mode = WGPUCallbackMode_AllowSpontaneous;
    dcb.callback = device_cb;
    dcb.userdata1 = g;
    g->ready = 0;
    wgpuAdapterRequestDevice(g->adapter, &dd, dcb);
    if (g->ready != 1 || !g->device || g->fault) return LG_ERROR;
    WGPULimits limits = WGPU_LIMITS_INIT;
    if (wgpuDeviceGetLimits(g->device, &limits) != WGPUStatus_Success) return LG_ERROR;
    out->max_texture_2d = limits.maxTextureDimension2D;
    out->max_bind_groups = limits.maxBindGroups;
    out->max_buffer_size = limits.maxBufferSize;
    g->limit = limits.maxTextureDimension2D < 4096 ? limits.maxTextureDimension2D : 4096;
    g->queue = wgpuDeviceGetQueue(g->device);
    return g->queue && !g->fault ? LG_OK : LG_ERROR;
}

LgStatus lg_open(LgMode mode, LiltGpu **out, LgInfo *info) {
    if (!out || *out || !info || (mode != LG_HARDWARE && mode != LG_SOFTWARE))
        return LG_INVALID;
    *info = (LgInfo){0};
    LiltGpu *g = calloc(1, sizeof *g);
    if (!g) return LG_ERROR;
    atomic_init(&g->fault, 0);
    atomic_init(&g->ready, 0);
    atomic_init(&g->map, 0);
    LgStatus rc = init(g, mode, info);
    if (rc == LG_OK) *out = g;
    else lg_close(g);
    return rc;
}

static int pipeline(LiltGpu *g, int mesh) {
    WGPURenderPipeline *slot = mesh ? &g->mesh : &g->triangle;
    if (*slot) return 1;
    WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT;
    source.code = sv(mesh ? LG_VERTEX_WGSL : LG_TRIANGLE_WGSL);
    WGPUShaderModuleDescriptor md = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    md.nextInChain = &source.chain;
    WGPUShaderModule module = wgpuDeviceCreateShaderModule(g->device, &md);
    if (!module) return 0;
    WGPUColorTargetState target = WGPU_COLOR_TARGET_STATE_INIT;
    target.format = WGPUTextureFormat_RGBA8Unorm;
    WGPUFragmentState fs = WGPU_FRAGMENT_STATE_INIT;
    fs.module = module;
    fs.entryPoint = sv("fs");
    fs.targetCount = 1;
    fs.targets = &target;
    WGPURenderPipelineDescriptor pd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    pd.vertex.module = module;
    pd.vertex.entryPoint = sv("vs");
    pd.fragment = &fs;
    pd.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    WGPUVertexAttribute attrs[2] = {WGPU_VERTEX_ATTRIBUTE_INIT, WGPU_VERTEX_ATTRIBUTE_INIT};
    WGPUVertexBufferLayout layout = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
    if (mesh) {
        attrs[0].format = WGPUVertexFormat_Float32x2;
        attrs[0].shaderLocation = 0;
        attrs[1].format = WGPUVertexFormat_Float32x4;
        attrs[1].offset = offsetof(LgVertex, rgba);
        attrs[1].shaderLocation = 1;
        layout.arrayStride = sizeof(LgVertex);
        layout.stepMode = WGPUVertexStepMode_Vertex;
        layout.attributes = attrs;
        layout.attributeCount = 2;
        pd.vertex.bufferCount = 1;
        pd.vertex.buffers = &layout;
    }
    if (!g->fault) *slot = wgpuDeviceCreateRenderPipeline(g->device, &pd);
    wgpuShaderModuleRelease(module);
    return *slot && !g->fault;
}

/* Bound polling. A separate process deadline is still required around
 * driver calls, which cannot be interrupted portably in a caller thread. */
static int wait_readable(LiltGpu *g, WGPUBuffer buffer, size_t size) {
    WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    cb.mode = WGPUCallbackMode_AllowSpontaneous;
    cb.callback = map_cb;
    cb.userdata1 = g;
    g->map = 0;
    wgpuBufferMapAsync(buffer, WGPUMapMode_Read, 0, size, cb);
    for (int i = 0; i < 3000 && !g->map && !g->fault; ++i) {
        wgpuDevicePoll(g->device, 0, NULL);
        if (!g->map) nanosleep(&(struct timespec){.tv_nsec=1000000}, NULL);
    }
    if (g->map != 1) g->fault = 1;
    return !g->fault;
}

static int ensure_canvas(LiltGpu *g, const LgFrame *f, size_t size) {
    if (g->width == f->width && g->height == f->height) return 1;
    drop_target(g);
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.size = (WGPUExtent3D){f->width, f->height, 1};
    td.dimension = WGPUTextureDimension_2D;
    td.format = WGPUTextureFormat_RGBA8Unorm;
    td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc;
    td.mipLevelCount = td.sampleCount = 1;
    g->target = wgpuDeviceCreateTexture(g->device, &td);
    if (!g->target || g->fault) return 0;
    g->view = wgpuTextureCreateView(g->target, NULL);
    if (!g->view || g->fault) return 0;
    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.size = size;
    bd.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
    g->readback = wgpuDeviceCreateBuffer(g->device, &bd);
    if (!g->readback || g->fault) return 0;
    g->width = f->width;
    g->height = f->height;
    return 1;
}

static int upload(LiltGpu *g, const LgVertex *v, size_t n) {
    size_t size = sizeof *v * n;
    if (g->vertex_capacity < size) {
        if (g->vertices) wgpuBufferRelease(g->vertices);
        g->vertex_capacity = 0;
        WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
        bd.size = size;
        bd.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_Vertex;
        g->vertices = wgpuDeviceCreateBuffer(g->device, &bd);
        if (!g->vertices || g->fault) return 0;
        g->vertex_capacity = size;
    }
    wgpuQueueWriteBuffer(g->queue, g->vertices, 0, v, size);
    return !g->fault;
}

static LgStatus render(LiltGpu *g, const LgFrame *f, const LgVertex *v, size_t n,
                       void *rgba, size_t capacity, size_t stride) {
    if (!g || !f || !rgba ||
        (f->program != LG_CLEAR && f->program != LG_TRIANGLE) ||
        !f->width || !f->height || f->width > g->limit || f->height > g->limit ||
        (size_t)f->width * f->height > 4194304) return LG_INVALID;
    size_t row = 4u * f->width;
    if (stride < row || capacity < row ||
        f->height-1 > (capacity-row)/stride) return LG_INVALID;
    if (g->fault || (f->program == LG_TRIANGLE && !pipeline(g, v != NULL))) return LG_ERROR;

    uint32_t padded = ((uint32_t)row + 255u) & ~255u;
    size_t size = (size_t)padded * f->height;
    LgStatus result = LG_ERROR;
    if ((v && !upload(g, v, n)) || !ensure_canvas(g, f, size)) return LG_ERROR;
    WGPUBuffer buffer = g->readback;
    WGPUCommandEncoder encoder = NULL;
    WGPUCommandBuffer commands = NULL;
    encoder = wgpuDeviceCreateCommandEncoder(g->device, NULL);
    if (!encoder || g->fault) goto done;
    WGPURenderPassColorAttachment col = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    col.view = g->view;
    col.loadOp = WGPULoadOp_Clear;
    col.storeOp = WGPUStoreOp_Store;
    col.clearValue = (WGPUColor){f->clear[0]/255., f->clear[1]/255.,
                                 f->clear[2]/255., f->clear[3]/255.};
    WGPURenderPassDescriptor rd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rd.colorAttachmentCount = 1;
    rd.colorAttachments = &col;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &rd);
    if (!pass) goto done;
    if (!g->fault && f->program == LG_TRIANGLE) {
        wgpuRenderPassEncoderSetPipeline(pass, v ? g->mesh : g->triangle);
        if (v) wgpuRenderPassEncoderSetVertexBuffer(pass, 0, g->vertices, 0, n * sizeof *v);
        wgpuRenderPassEncoderDraw(pass, (uint32_t)n, 1, 0, 0);
    }
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
    if (g->fault) goto done;

    WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    src.texture = g->target;
    WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
    dst.buffer = buffer;
    dst.layout.bytesPerRow = padded;
    dst.layout.rowsPerImage = f->height;
    wgpuCommandEncoderCopyTextureToBuffer(encoder, &src, &dst, &(WGPUExtent3D){f->width,f->height,1});
    if (g->fault) goto done;
    commands = wgpuCommandEncoderFinish(encoder, NULL);
    if (!commands || g->fault) goto done;
    wgpuQueueSubmit(g->queue, 1, &commands);
    if (g->fault || !wait_readable(g, buffer, size)) goto done;
    const unsigned char *mapped = wgpuBufferGetConstMappedRange(buffer, 0, size);
    if (mapped && !g->fault) {
        for (uint32_t y = 0; y < f->height; ++y)
            memcpy((uint8_t *)rgba + y * stride, mapped + y * padded, row);
        result = LG_OK;
    }
    wgpuBufferUnmap(buffer);
done:
    if (commands) wgpuCommandBufferRelease(commands);
    if (encoder) wgpuCommandEncoderRelease(encoder);
    return g->fault ? LG_ERROR : result;
}

LgStatus lg_render(LiltGpu *g, const LgFrame *f, void *rgba,
                   size_t capacity, size_t stride) {
    return render(g, f, NULL, 3, rgba, capacity, stride);
}

LgStatus lg_mesh(LiltGpu *g, const LgFrame *f, const LgVertex *v, size_t n,
                 void *rgba, size_t capacity, size_t stride) {
    if (!g || !f || f->program != LG_TRIANGLE || !v ||
        !n || n % 3 || n > LG_MAX_VERTICES) return LG_INVALID;
    for (size_t i = 0; i < n; ++i) {
        if (!(v[i].x >= -1 && v[i].x <= 1 &&
              v[i].y >= -1 && v[i].y <= 1)) return LG_INVALID;
        for (int j = 0; j < 4; ++j)
            if (!(v[i].rgba[j] >= 0 && v[i].rgba[j] <= 1)) return LG_INVALID;
    }
    return render(g, f, v, n, rgba, capacity, stride);
}
