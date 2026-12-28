#include "sk_platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#endif

static struct {
    int w;
    int h;
    bool flip_180;
    const char *dump_dir;
    const char *script_name;
    uint8_t *fb;
    int refresh_count;
} g_h;

bool sk_platform_init(const SK_PlatformConfig *cfg, SK_DisplayInfo *out_info) {
    memset(&g_h, 0, sizeof(g_h));
    g_h.w = (cfg->headless_w > 0) ? cfg->headless_w : 1072;
    g_h.h = (cfg->headless_h > 0) ? cfg->headless_h : 1448;
    g_h.flip_180 = cfg->flip_180;
    g_h.dump_dir = cfg->dump_dir;
    g_h.script_name = cfg->script_name;
    g_h.fb = (uint8_t *)calloc((size_t)g_h.w * (size_t)g_h.h, 1);
    if (!g_h.fb) return false;
    memset(g_h.fb, 0xFF, (size_t)g_h.w * (size_t)g_h.h);

    if (out_info) {
        memset(out_info, 0, sizeof(*out_info));
        out_info->screen_w = g_h.w;
        out_info->screen_h = g_h.h;
        out_info->bpp = 8;
        out_info->is_portrait_fb = true;
        out_info->flip_180 = g_h.flip_180;
        snprintf(out_info->device_name, sizeof(out_info->device_name), "Headless %dx%d", g_h.w, g_h.h);
    }
    return true;
}

void sk_platform_shutdown(void) {
    free(g_h.fb);
    g_h.fb = NULL;
}

void sk_platform_toggle_flip_180(SK_DisplayInfo *out_info) {
    g_h.flip_180 = !g_h.flip_180;
    if (out_info) out_info->flip_180 = g_h.flip_180;
}

uint64_t sk_now_us(void) {
#ifdef _WIN32
    static LARGE_INTEGER freq;
    LARGE_INTEGER cnt;
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&cnt);
    return (uint64_t)((cnt.QuadPart * 1000000ULL) / (uint64_t)freq.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)(ts.tv_nsec / 1000ULL);
#endif
}

void sk_sleep_us(uint64_t us) {
    (void)us;
}

void sk_input_wait(int timeout_ms) {
    (void)timeout_ms;
}

void sk_input_poll(SK_InputState *state) {
    memset(state, 0, sizeof(*state));
}

void sk_fb_blit_gray(const uint8_t *src, int src_w, int src_h, int src_stride,
                     int rx, int ry, int rw, int rh) {
    if (!g_h.fb || !src) return;
    if (rx < 0) { rw += rx; rx = 0; }
    if (ry < 0) { rh += ry; ry = 0; }
    if (rx + rw > g_h.w) rw = g_h.w - rx;
    if (ry + rh > g_h.h) rh = g_h.h - ry;
    if (rx + rw > src_w) rw = src_w - rx;
    if (ry + rh > src_h) rh = src_h - ry;
    if (rw <= 0 || rh <= 0) return;

    for (int y = ry; y < ry + rh; y++) {
        memcpy(g_h.fb + (size_t)y * (size_t)g_h.w + (size_t)rx,
               src + (size_t)y * (size_t)src_stride + (size_t)rx,
               (size_t)rw);
    }
}

void sk_fb_refresh(const SK_Rect *rects, int count, SK_RefreshMode mode, bool wait_for_sync) {
    (void)rects; (void)mode; (void)wait_for_sync;
    g_h.refresh_count += count;
}

void sk_fb_full_refresh(const uint8_t *src, int src_w, int src_h, int src_stride,
                        SK_RefreshMode mode) {
    (void)mode;
    sk_fb_blit_gray(src, src_w, src_h, src_stride, 0, 0, src_w, src_h);
    g_h.refresh_count++;
}

void sk_platform_dump_frame(const char *name, const uint8_t *buf, int w, int h, int stride) {
    if (!g_h.dump_dir || !name || !buf) return;
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.pgm", g_h.dump_dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "[HOST] Failed to write %s\n", path);
        return;
    }
    fprintf(f, "P5\n%d %d\n255\n", w, h);
    for (int y = 0; y < h; y++) {
        fwrite(buf + (size_t)y * (size_t)stride, 1, (size_t)w, f);
    }
    fclose(f);
    fprintf(stderr, "[HOST] Dumped %s (%dx%d)\n", path, w, h);
}

bool sk_platform_is_kindle(void) {
    return false;
}

const char *sk_storage_file(const char *filename, char *buf, int buf_size) {
    snprintf(buf, (size_t)buf_size, "%s", filename);
    return buf;
}

const char *sk_platform_script_name(void) {
    return g_h.script_name;
}
