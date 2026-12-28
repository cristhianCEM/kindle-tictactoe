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
    uint8_t contrast_mode;
    uint8_t contrast_lut[256];
} g_h;

static void build_contrast_lut(uint8_t mode, uint8_t lut[256]) {
    if (mode == 0) {
        for (int i = 0; i < 256; i++) lut[i] = (uint8_t)i;
        return;
    }
    if (mode == 1) {
        /* Alto: crisp paper white lift + 1.38x ink contrast */
        for (int i = 0; i < 256; i++) {
            int v = (i >= 240) ? 255 : (int)((i - 148) * 138 / 100 + 148);
            if (v < 0) v = 0;
            if (v > 255) v = 255;
            lut[i] = (uint8_t)v;
        }
        return;
    }
    /* Máximo: strong high-contrast curve for bright light / DU / DU4 */
    for (int i = 0; i < 256; i++) {
        int v;
        if (i >= 226) v = 255;
        else if (i <= 82) v = 0;
        else v = (int)((i - 150) * 195 / 100 + 150);
        if (v < 0) v = 0;
        if (v > 255) v = 255;
        lut[i] = (uint8_t)v;
    }
}

void sk_fb_set_contrast(uint8_t mode) {
    if (mode > 2) mode = 0;
    g_h.contrast_mode = mode;
    build_contrast_lut(mode, g_h.contrast_lut);
}

uint8_t sk_fb_get_contrast(void) {
    return g_h.contrast_mode;
}

bool sk_platform_init(const SK_PlatformConfig *cfg, SK_DisplayInfo *out_info) {
    memset(&g_h, 0, sizeof(g_h));
    build_contrast_lut(0, g_h.contrast_lut);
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

    if (g_h.contrast_mode == 0) {
        for (int y = ry; y < ry + rh; y++) {
            memcpy(g_h.fb + (size_t)y * (size_t)g_h.w + (size_t)rx,
                   src + (size_t)y * (size_t)src_stride + (size_t)rx,
                   (size_t)rw);
        }
    } else {
        for (int y = ry; y < ry + rh; y++) {
            uint8_t *dst = g_h.fb + (size_t)y * (size_t)g_h.w + (size_t)rx;
            const uint8_t *srow = src + (size_t)y * (size_t)src_stride + (size_t)rx;
            for (int x = 0; x < rw; x++) dst[x] = g_h.contrast_lut[srow[x]];
        }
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
        const uint8_t *row = buf + (size_t)y * (size_t)stride;
        if (g_h.contrast_mode == 0) {
            fwrite(row, 1, (size_t)w, f);
        } else {
            for (int x = 0; x < w; x++) fputc(g_h.contrast_lut[row[x]], f);
        }
    }
    fclose(f);
    fprintf(stderr, "[HOST] Dumped %s (%dx%d)\n", path, w, h);
}

/* Simulated values strictly for headless PC UI previews (never used on Kindle) */
void sk_hw_probe(SK_HwState *out) {
    memset(out, 0, sizeof(*out));
    out->has_brightness = true;
    out->brightness = 14;
    out->brightness_max = 24;
    out->has_warmth = true;
    out->warmth = 8;
    out->warmth_max = 24;
    snprintf(out->warmth_prop, sizeof(out->warmth_prop), "currentAmberLevel");
    out->has_airplane = true;
    out->airplane_on = false;
}

bool sk_hw_set_brightness(SK_HwState *hw, int val) {
    if (!hw || !hw->has_brightness) return false;
    if (val < 0) val = 0;
    if (val > hw->brightness_max) val = hw->brightness_max;
    hw->brightness = val;
    return true;
}

bool sk_hw_set_warmth(SK_HwState *hw, int val) {
    if (!hw || !hw->has_warmth) return false;
    if (val < 0) val = 0;
    if (val > hw->warmth_max) val = hw->warmth_max;
    hw->warmth = val;
    return true;
}

bool sk_hw_set_airplane(SK_HwState *hw, bool on) {
    if (!hw || !hw->has_airplane) return false;
    hw->airplane_on = on;
    return true;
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
