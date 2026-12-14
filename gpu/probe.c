#include "gpu.h"
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static void json_string(const char *s) {
    putchar('"');
    for (; *s; ++s) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') putchar('\\');
        putchar(c >= 32 && c < 127 ? c : '?');
    }
    putchar('"');
}

/* Renderer is fed a fixed WGSL triangle (-.75,-.75),(.75,-.75),(0,.75).
 * All non-edge samples have an unambiguous expected value. */
static int check_pixels(LiltGpu *gpu, uint32_t w, uint32_t h, LgProgram program,
                        size_t *tested, size_t *covered) {
    size_t stride = 4 * w + 9, len = stride * h;
    uint8_t *image = malloc(len);
    if (!image) return 0;
    memset(image, 0x5a, len);
    LgFrame frame = {w,h,program,{17,37,83,255}};
    int ok = lg_render(gpu, &frame, image, len, stride) == LG_OK;
    size_t front = 0;
    for (unsigned y = 0; ok && y < h; ++y) {
        const uint8_t *line = image + y * stride;
        for (unsigned x = 0; x < w; ++x) {
            const uint8_t *p = line + 4 * x;
            int fg = !memcmp(p, (uint8_t[]){255,0,0,255}, 4);
            int bg = !memcmp(p, frame.clear, 4);
            double u = (2.0*x+1.0)/w - 1.0, v = 1.0 - (2.0*y+1.0)/h;
            double side = .75 - v - 2.0 * (u < 0 ? -u : u);
            int inside = side > .0001 && v > -.7499;
            int outside = side < -.0001 || v < -.7501;
            if ((!fg && !bg) || (program == LG_CLEAR ? !bg :
                 ((inside && !fg) || (outside && !bg)))) { ok = 0; break; }
            ++*tested;
            front += fg;
        }
        for (size_t k = w*4; k < stride; ++k) if (line[k] != 0x5a) ok = 0;
    }
    if (program == LG_TRIANGLE && (front < (size_t)w*h/5 || front > (size_t)w*h/3))
        ok = 0;
    free(image);
    *covered += front;
    return ok;
}

static int check_bounds(LiltGpu *gpu) {
    uint8_t dst[16] = {0};
    LgFrame f = {2,2,LG_CLEAR,{10,20,30,255}};
    int n = 0;
#define BAD(G,F,D,C,S) do { if (lg_render(G,F,D,C,S) == LG_INVALID) ++n; } while (0)
    BAD(NULL,&f,dst,16,8);
    BAD(gpu,NULL,dst,16,8);
    BAD(gpu,&f,NULL,16,8);
    BAD(gpu,&f,dst,15,8);
    BAD(gpu,&f,dst,16,7);
    BAD(gpu,&f,dst,16,SIZE_MAX);
    f.program = 0; BAD(gpu,&f,dst,16,8);
    f.program = LG_CLEAR; f.height = 0; BAD(gpu,&f,dst,16,8);
    f.width = f.height = UINT32_MAX; BAD(gpu,&f,dst,16,8);
#undef BAD
    return memcmp(dst,(uint8_t[16]){0},16) ? 0 : n;
}

static int check_mesh(LiltGpu *g, unsigned repeats) {
    enum { W = 640, H = 360, bytes = W*H*4 };
    uint8_t *dst = malloc(bytes);
    if (!dst) return 0;
    LgFrame f = {W,H,LG_TRIANGLE,{0,11,37,255}};
    LgVertex vertices[6] = {{0}};
    int ok = lg_mesh(g,&f,NULL,6,dst,bytes,W*4) == LG_INVALID &&
             lg_mesh(g,&f,vertices,4,dst,bytes,W*4) == LG_INVALID &&
             lg_mesh(g,&f,vertices,LG_MAX_VERTICES+3,dst,bytes,W*4) == LG_INVALID;
    vertices[1].x = NAN;
    ok = ok && lg_mesh(g,&f,vertices,6,dst,bytes,W*4) == LG_INVALID;
    const int points[][2] = {{0,-1},{1,-1},{0,1},{1,-1},{1,1},{0,1}};
    for (unsigned step = 0; step < repeats && ok; ++step) {
        unsigned right = step % 2;
        uint8_t ink[4] = {213,(uint8_t)(step+1),156,255};
        for (unsigned i = 0; i < 6; ++i) {
            vertices[i].x = points[i][0] - 1 + (int)right;
            vertices[i].y = points[i][1];
            for (unsigned j = 0; j < 4; ++j) vertices[i].rgba[j] = ink[j]/255.f;
        }
        ok = lg_mesh(g,&f,vertices,6,dst,bytes,W*4) == LG_OK;
        for (int y = 0; y < H && ok; ++y)
            for (int x = 0; x < W; ++x) {
                const uint8_t *want = ((x >= W/2) == (int)right) ? ink : f.clear;
                if (memcmp(dst+4*(y*W+x), want, 4)) { ok = 0; break; }
            }
    }
    free(dst);
    return ok;
}

int main(int argc, char **argv) {
    if ((argc != 2 && argc != 3) ||
        (argc == 3 && strcmp(argv[2], "--self-test") && strcmp(argv[2], "--series")) ||
        (strcmp(argv[1],"--hardware") && strcmp(argv[1],"--software"))) {
        fprintf(stderr, "usage: lilt-gpu (--hardware|--software) [--self-test|--series]\n");
        return 2;
    }
    LgMode mode = !strcmp(argv[1],"--software") ? LG_SOFTWARE : LG_HARDWARE;
    LiltGpu *gpu = NULL;
    LgInfo info = {0};
    LgStatus status = lg_open(mode, &gpu, &info);
    printf("{\"backend\":\"vulkan\",\"mode\":\"%s\",\"available\":%s",
           mode == LG_SOFTWARE ? "software" : "hardware", status == LG_OK ? "true" : "false");
    if (status != LG_OK) {
        printf(",\"status\":\"%s\"}\n",status == LG_UNAVAILABLE ? "unavailable" : "error");
        return status == LG_UNAVAILABLE ? 77 : 1;
    }
    printf(",\"kind\":\"%s\",\"adapter\":",info.mode == LG_SOFTWARE ? "cpu" : "hardware");
    json_string(info.adapter);
    printf(",\"driver\":"); json_string(info.driver);
    printf(",\"vendor\":%u,\"device\":%u,\"maxTextureDimension2D\":%u,"
           "\"maxBindGroups\":%u,\"maxBufferSize\":%llu",info.vendor,info.device,
           info.max_texture_2d,info.max_bind_groups,(unsigned long long)info.max_buffer_size);
    int ok = info.mode == mode;
    if (argc == 3) {
        size_t tested = 0, covered = 0;
        int rejected = check_bounds(gpu);
        unsigned frames = !strcmp(argv[2],"--series") ? 180 : 2;
        ok = ok && rejected == 9 &&
            check_pixels(gpu,127,73,LG_TRIANGLE,&tested,&covered) &&
            check_pixels(gpu,127,73,LG_CLEAR,&tested,&covered) &&
            check_pixels(gpu,256,144,LG_TRIANGLE,&tested,&covered) &&
            check_pixels(gpu,1,1,LG_CLEAR,&tested,&covered);
        ok = ok && check_mesh(gpu, frames);
        if (ok) {
            printf(",\"meshFrames\":%u,\"meshPixels\":%u,\"rejectedMeshes\":4",
                   frames, frames * 640u * 360u);
        }
        printf(",\"testedPixels\":%zu,\"trianglePixels\":%zu,\"rejectedInputs\":%d",
               tested,covered,rejected);
    }
    lg_close(gpu);
    printf(",\"status\":\"%s\"}\n", ok ? "ok" : "failed");
    return ok ? 0 : 1;
}
