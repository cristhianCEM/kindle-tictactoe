#include "sk_platform.h"
#include "../third_party/FBInk/fbink.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef ABS_MT_SLOT
#define ABS_MT_SLOT 0x2f
#endif
#ifndef ABS_MT_POSITION_X
#define ABS_MT_POSITION_X 0x35
#endif
#ifndef ABS_MT_POSITION_Y
#define ABS_MT_POSITION_Y 0x36
#endif
#ifndef ABS_MT_TRACKING_ID
#define ABS_MT_TRACKING_ID 0x39
#endif

#define TEST_BIT(arr, bit) (((arr)[(bit) / 8] >> ((bit) % 8)) & 1)
#define MAX_EV_FDS 6

typedef struct {
    bool active;
    bool is_mt;
    int fd;
    int abs_min_x, abs_max_x;
    int abs_min_y, abs_max_y;
    int cur_slot;
    int slot_id[SK_MAX_TOUCHES];
    int slot_raw_x[SK_MAX_TOUCHES];
    int slot_raw_y[SK_MAX_TOUCHES];
    bool slot_down[SK_MAX_TOUCHES];
    bool slot_prev_down[SK_MAX_TOUCHES];
    int slot_down_x[SK_MAX_TOUCHES];
    int slot_down_y[SK_MAX_TOUCHES];
    uint64_t slot_down_us[SK_MAX_TOUCHES];
    bool st_down;
    int st_raw_x, st_raw_y;
} TouchDev;

static struct {
    int fbfd;
    uint8_t *fb;
    size_t fb_size;
    int fb_w;
    int fb_h;
    int stride;
    int bpp;
    bool inverted_gray;
    bool is_mtk;
    bool is_color;
    bool is_portrait_fb;
    bool flip_180;
    bool auto_reagl_disabled;
    bool no_grab;
    char device_name[64];

    TouchDev touch;
    int key_fds[MAX_EV_FDS];
    int key_fd_count;
    uint32_t keys_held;
    uint32_t keys_prev;
    uint8_t contrast_mode;
    uint8_t contrast_lut[256];
} g_k;

static void build_contrast_lut(uint8_t mode, uint8_t lut[256]) {
    if (mode == 1) {
        /* Oscuro: true Kindle Dark Mode inversion */
        for (int i = 0; i < 256; i++) lut[i] = (uint8_t)(255 - i);
        return;
    }
    for (int i = 0; i < 256; i++) lut[i] = (uint8_t)i;
}

void sk_fb_set_contrast(uint8_t mode) {
    if (mode > 1) mode = 0;
    g_k.contrast_mode = mode;
    build_contrast_lut(mode, g_k.contrast_lut);
}

uint8_t sk_fb_get_contrast(void) {
    return g_k.contrast_mode;
}

static volatile sig_atomic_t g_sig_quit = 0;

static void release_devices_safe(void) {
    if (g_k.touch.fd >= 0) {
        ioctl(g_k.touch.fd, EVIOCGRAB, 0);
        close(g_k.touch.fd);
        g_k.touch.fd = -1;
    }
    for (int i = 0; i < g_k.key_fd_count; i++) {
        if (g_k.key_fds[i] >= 0) {
            ioctl(g_k.key_fds[i], EVIOCGRAB, 0);
            close(g_k.key_fds[i]);
            g_k.key_fds[i] = -1;
        }
    }
    g_k.key_fd_count = 0;

    if (g_k.auto_reagl_disabled && g_k.fbfd >= 0) {
        fbink_mtk_toggle_auto_reagl(g_k.fbfd, true);
        g_k.auto_reagl_disabled = false;
    }
    if (g_k.fbfd >= 0) {
        fbink_close(g_k.fbfd);
        g_k.fbfd = -1;
    }
    g_k.fb = NULL;
}

static void on_signal(int sig) {
    if (sig == SIGINT || sig == SIGTERM || sig == SIGHUP || sig == SIGQUIT) {
        g_sig_quit = 1;
        return;
    }
    if (g_k.touch.fd >= 0) ioctl(g_k.touch.fd, EVIOCGRAB, 0);
    for (int i = 0; i < g_k.key_fd_count; i++) {
        if (g_k.key_fds[i] >= 0) ioctl(g_k.key_fds[i], EVIOCGRAB, 0);
    }
    _exit(128 + sig);
}

static void install_signals(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
    sigaction(SIGQUIT, &sa, NULL);
    sigaction(SIGABRT, &sa, NULL);
    sigaction(SIGSEGV, &sa, NULL);
    atexit(release_devices_safe);
}

static void init_input_devs(bool probe_only) {
    g_k.touch.fd = -1;
    for (int i = 0; i < SK_MAX_TOUCHES; i++) g_k.touch.slot_id[i] = -1;
    for (int i = 0; i < MAX_EV_FDS; i++) g_k.key_fds[i] = -1;

    for (int idx = 0; idx < 16; idx++) {
        char path[64];
        snprintf(path, sizeof(path), "/dev/input/event%d", idx);
        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;

        uint8_t ev_bits[(EV_MAX + 7) / 8] = {0};
        if (ioctl(fd, EVIOCGBIT(0, sizeof(ev_bits)), ev_bits) < 0) {
            close(fd);
            continue;
        }

        char name[128] = "unknown";
        ioctl(fd, EVIOCGNAME(sizeof(name)), name);
        if (probe_only) {
            fprintf(stderr, "[PROBE] %s name=\"%s\"\n", path, name);
        }

        bool is_imu = (strstr(name, "accel") || strstr(name, "Accel") ||
                       strstr(name, "gyro")  || strstr(name, "Gyro")  ||
                       strstr(name, "imu")   || strstr(name, "IMU"));

        if (!g_k.touch.active && !is_imu && TEST_BIT(ev_bits, EV_ABS)) {
            uint8_t abs_bits[(ABS_MAX + 7) / 8] = {0};
            if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs_bits)), abs_bits) >= 0) {
                bool has_mt = TEST_BIT(abs_bits, ABS_MT_POSITION_X) && TEST_BIT(abs_bits, ABS_MT_POSITION_Y);
                bool has_st = TEST_BIT(abs_bits, ABS_X) && TEST_BIT(abs_bits, ABS_Y);
                if (has_mt || has_st) {
                    struct input_absinfo ax, ay;
                    memset(&ax, 0, sizeof(ax));
                    memset(&ay, 0, sizeof(ay));
                    if (has_mt) {
                        ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &ax);
                        ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &ay);
                    } else {
                        ioctl(fd, EVIOCGABS(ABS_X), &ax);
                        ioctl(fd, EVIOCGABS(ABS_Y), &ay);
                    }
                    if (ax.maximum > ax.minimum && ay.maximum > ay.minimum) {
                        g_k.touch.active = true;
                        g_k.touch.is_mt = has_mt;
                        g_k.touch.fd = fd;
                        g_k.touch.abs_min_x = ax.minimum;
                        g_k.touch.abs_max_x = ax.maximum;
                        g_k.touch.abs_min_y = ay.minimum;
                        g_k.touch.abs_max_y = ay.maximum;
                        if (!probe_only && !g_k.no_grab) {
                            ioctl(fd, EVIOCGRAB, 1);
                        }
                        fprintf(stderr, "[SK] Touch: %s (%s) [%d..%d]x[%d..%d] mt=%d grab=%d\n",
                                path, name, ax.minimum, ax.maximum, ay.minimum, ay.maximum,
                                has_mt ? 1 : 0, (!probe_only && !g_k.no_grab) ? 1 : 0);
                        continue;
                    }
                }
            }
        }

        if (g_k.key_fd_count < MAX_EV_FDS && TEST_BIT(ev_bits, EV_KEY)) {
            uint8_t key_bits[(KEY_MAX + 7) / 8] = {0};
            if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(key_bits)), key_bits) >= 0) {
                bool want = TEST_BIT(key_bits, KEY_UP) || TEST_BIT(key_bits, KEY_DOWN) ||
                            TEST_BIT(key_bits, KEY_LEFT) || TEST_BIT(key_bits, KEY_RIGHT) ||
                            TEST_BIT(key_bits, KEY_ENTER) || TEST_BIT(key_bits, KEY_Q);
                if (want) {
                    g_k.key_fds[g_k.key_fd_count++] = fd;
                    continue;
                }
            }
        }

        close(fd);
    }
}

static void fill_display_info(SK_DisplayInfo *info) {
    if (!info) return;
    memset(info, 0, sizeof(*info));
    if (g_k.is_portrait_fb) {
        info->screen_w = g_k.fb_w;
        info->screen_h = g_k.fb_h;
    } else {
        info->screen_w = g_k.fb_h;
        info->screen_h = g_k.fb_w;
    }
    info->bpp = g_k.bpp;
    info->is_mtk = g_k.is_mtk;
    info->is_color = g_k.is_color;
    info->is_portrait_fb = g_k.is_portrait_fb;
    info->flip_180 = g_k.flip_180;
    strncpy(info->device_name, g_k.device_name, sizeof(info->device_name) - 1);
}

bool sk_platform_init(const SK_PlatformConfig *cfg, SK_DisplayInfo *out_info) {
    memset(&g_k, 0, sizeof(g_k));
    build_contrast_lut(0, g_k.contrast_lut);
    g_k.fbfd = -1;
    g_k.touch.fd = -1;
    g_k.flip_180 = cfg->flip_180;
    g_k.no_grab = cfg->no_grab;

    g_k.fbfd = fbink_open();
    if (g_k.fbfd < 0) {
        fprintf(stderr, "[SK] fbink_open failed\n");
        return false;
    }

    FBInkConfig icfg;
    memset(&icfg, 0, sizeof(icfg));
    icfg.is_quiet = true;
    if (fbink_init(g_k.fbfd, &icfg) < 0) {
        fprintf(stderr, "[SK] fbink_init failed\n");
        fbink_close(g_k.fbfd);
        g_k.fbfd = -1;
        return false;
    }

    FBInkState st;
    fbink_get_state(&icfg, &st);

    struct fb_var_screeninfo vinfo;
    struct fb_fix_screeninfo finfo;
    fbink_get_fb_info(&vinfo, &finfo);

    g_k.fb = fbink_get_fb_pointer(g_k.fbfd, &g_k.fb_size);
    if (!g_k.fb) {
        fprintf(stderr, "[SK] fbink_get_fb_pointer failed\n");
        fbink_close(g_k.fbfd);
        g_k.fbfd = -1;
        return false;
    }

    g_k.fb_w = (int)(vinfo.xres ? vinfo.xres : st.screen_width);
    g_k.fb_h = (int)(vinfo.yres ? vinfo.yres : st.screen_height);
    g_k.stride = (int)(finfo.line_length ? finfo.line_length : st.scanline_stride);
    g_k.bpp = (int)st.bpp;
    g_k.inverted_gray = st.inverted_grayscale;
    g_k.is_mtk = st.is_mtk;
    g_k.is_color = st.has_color_panel;
    g_k.is_portrait_fb = (g_k.fb_w <= g_k.fb_h);
    snprintf(g_k.device_name, sizeof(g_k.device_name), "%s (%s)",
             st.device_name[0] ? st.device_name : "Kindle",
             st.device_codename[0] ? st.device_codename : "unknown");

    if (!cfg->probe_only && g_k.is_mtk) {
        if (fbink_mtk_toggle_auto_reagl(g_k.fbfd, false) == 0) {
            g_k.auto_reagl_disabled = true;
            fprintf(stderr, "[SK] MTK auto_reagl disabled for snappy taps\n");
        }
    }

    fprintf(stderr, "[SK] Display: %s | native=%dx%d stride=%d bpp=%d inv=%d portrait_fb=%d mtk=%d\n",
            g_k.device_name, g_k.fb_w, g_k.fb_h, g_k.stride, g_k.bpp,
            g_k.inverted_gray ? 1 : 0, g_k.is_portrait_fb ? 1 : 0, g_k.is_mtk ? 1 : 0);

    install_signals();
    init_input_devs(cfg->probe_only);
    fill_display_info(out_info);
    return true;
}

void sk_platform_shutdown(void) {
    release_devices_safe();
}

void sk_platform_toggle_flip_180(SK_DisplayInfo *out_info) {
    g_k.flip_180 = !g_k.flip_180;
    fill_display_info(out_info);
}

uint64_t sk_now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)(ts.tv_nsec / 1000ULL);
}

void sk_sleep_us(uint64_t us) {
    struct timespec ts;
    ts.tv_sec = (time_t)(us / 1000000ULL);
    ts.tv_nsec = (long)((us % 1000000ULL) * 1000ULL);
    nanosleep(&ts, NULL);
}

void sk_input_wait(int timeout_ms) {
    if (g_sig_quit) return;
    struct pollfd pfds[1 + MAX_EV_FDS];
    nfds_t nfds = 0;
    if (g_k.touch.active && g_k.touch.fd >= 0) {
        pfds[nfds].fd = g_k.touch.fd;
        pfds[nfds].events = POLLIN;
        pfds[nfds].revents = 0;
        nfds++;
    }
    for (int i = 0; i < g_k.key_fd_count; i++) {
        if (g_k.key_fds[i] >= 0) {
            pfds[nfds].fd = g_k.key_fds[i];
            pfds[nfds].events = POLLIN;
            pfds[nfds].revents = 0;
            nfds++;
        }
    }
    if (nfds == 0) {
        if (timeout_ms > 0) sk_sleep_us((uint64_t)timeout_ms * 1000ULL);
        return;
    }
    poll(pfds, nfds, timeout_ms);
}

static void map_touch_to_portrait(int raw_x, int raw_y, int *out_x, int *out_y) {
    const TouchDev *t = &g_k.touch;
    int rx_span = t->abs_max_x - t->abs_min_x;
    int ry_span = t->abs_max_y - t->abs_min_y;
    if (rx_span <= 0) rx_span = 1;
    if (ry_span <= 0) ry_span = 1;

    int fx = ((raw_x - t->abs_min_x) * (g_k.fb_w - 1)) / rx_span;
    int fy = ((raw_y - t->abs_min_y) * (g_k.fb_h - 1)) / ry_span;
    if (fx < 0) fx = 0; else if (fx >= g_k.fb_w) fx = g_k.fb_w - 1;
    if (fy < 0) fy = 0; else if (fy >= g_k.fb_h) fy = g_k.fb_h - 1;

    if (g_k.is_portrait_fb) {
        if (!g_k.flip_180) {
            *out_x = fx;
            *out_y = fy;
        } else {
            *out_x = (g_k.fb_w - 1) - fx;
            *out_y = (g_k.fb_h - 1) - fy;
        }
    } else {
        if (!g_k.flip_180) {
            *out_x = fy;
            *out_y = (g_k.fb_w - 1) - fx;
        } else {
            *out_x = (g_k.fb_h - 1) - fy;
            *out_y = fx;
        }
    }
}

static uint32_t keycode_to_mask(int code) {
    switch (code) {
        case KEY_UP:    return SK_KEY_UP;
        case KEY_DOWN:  return SK_KEY_DOWN;
        case KEY_LEFT:  return SK_KEY_LEFT;
        case KEY_RIGHT: return SK_KEY_RIGHT;
        case KEY_ENTER: return SK_KEY_ENTER;
        case KEY_ESC:   return SK_KEY_BACK;
        case KEY_Q:     return SK_KEY_QUIT;
        default:        return SK_KEY_NONE;
    }
}

void sk_input_poll(SK_InputState *state) {
    memset(state, 0, sizeof(*state));
    if (g_sig_quit) {
        state->quit_requested = true;
        return;
    }
    uint64_t now = sk_now_us();

    TouchDev *t = &g_k.touch;
    if (t->active && t->fd >= 0) {
        struct input_event ev;
        while (read(t->fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
            if (t->is_mt) {
                if (ev.type == EV_ABS) {
                    if (ev.code == ABS_MT_SLOT) {
                        if (ev.value >= 0 && ev.value < SK_MAX_TOUCHES) t->cur_slot = ev.value;
                    } else if (ev.code == ABS_MT_TRACKING_ID) {
                        if (ev.value >= 0) {
                            t->slot_id[t->cur_slot] = ev.value;
                            t->slot_down[t->cur_slot] = true;
                        } else {
                            t->slot_id[t->cur_slot] = -1;
                            t->slot_down[t->cur_slot] = false;
                        }
                    } else if (ev.code == ABS_MT_POSITION_X) {
                        t->slot_raw_x[t->cur_slot] = ev.value;
                    } else if (ev.code == ABS_MT_POSITION_Y) {
                        t->slot_raw_y[t->cur_slot] = ev.value;
                    }
                }
            } else {
                if (ev.type == EV_ABS) {
                    if (ev.code == ABS_X) t->st_raw_x = ev.value;
                    else if (ev.code == ABS_Y) t->st_raw_y = ev.value;
                } else if (ev.type == EV_KEY && ev.code == BTN_TOUCH) {
                    t->st_down = (ev.value != 0);
                    t->slot_down[0] = t->st_down;
                    t->slot_raw_x[0] = t->st_raw_x;
                    t->slot_raw_y[0] = t->st_raw_y;
                }
            }
        }

        for (int i = 0; i < SK_MAX_TOUCHES; i++) {
            int lx = 0, ly = 0;
            map_touch_to_portrait(t->slot_raw_x[i], t->slot_raw_y[i], &lx, &ly);
            if (t->slot_down[i]) {
                bool fresh = !t->slot_prev_down[i];
                if (fresh) {
                    t->slot_down_x[i] = lx;
                    t->slot_down_y[i] = ly;
                    t->slot_down_us[i] = now;
                }
                state->touches[i].active = true;
                state->touches[i].just_pressed = fresh;
                state->touches[i].id = t->slot_id[i];
                state->touches[i].x = lx;
                state->touches[i].y = ly;
                state->touches[i].down_x = t->slot_down_x[i];
                state->touches[i].down_y = t->slot_down_y[i];
                state->touches[i].down_us = t->slot_down_us[i];
            } else if (t->slot_prev_down[i]) {
                state->touches[i].just_released = true;
                state->touches[i].x = lx;
                state->touches[i].y = ly;
                state->touches[i].down_x = t->slot_down_x[i];
                state->touches[i].down_y = t->slot_down_y[i];
                state->touches[i].down_us = t->slot_down_us[i];
            }
            t->slot_prev_down[i] = t->slot_down[i];
        }
    }

    for (int i = 0; i < g_k.key_fd_count; i++) {
        struct input_event ev;
        while (read(g_k.key_fds[i], &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
            if (ev.type == EV_KEY) {
                uint32_t m = keycode_to_mask(ev.code);
                if (m) {
                    if (ev.value > 0) g_k.keys_held |= m;
                    else g_k.keys_held &= ~m;
                }
            }
        }
    }
    state->keys_held = g_k.keys_held;
    state->keys_pressed = g_k.keys_held & ~g_k.keys_prev;
    g_k.keys_prev = g_k.keys_held;
}

static inline void put_native_px(int fx, int fy, uint8_t gray) {
    if ((unsigned)fx >= (unsigned)g_k.fb_w || (unsigned)fy >= (unsigned)g_k.fb_h) return;
    if (g_k.inverted_gray) gray = (uint8_t)(255u - gray);
    uint8_t *row = g_k.fb + (size_t)fy * (size_t)g_k.stride;
    if (g_k.bpp == 8) {
        row[fx] = gray;
    } else if (g_k.bpp == 32) {
        ((uint32_t *)row)[fx] = 0xFF000000u | ((uint32_t)gray << 16) | ((uint32_t)gray << 8) | gray;
    } else if (g_k.bpp == 16) {
        ((uint16_t *)row)[fx] = (uint16_t)(((gray >> 3) << 11) | ((gray >> 2) << 5) | (gray >> 3));
    } else if (g_k.bpp == 4) {
        uint8_t *byte = &row[fx >> 1];
        uint8_t n = (uint8_t)(gray >> 4);
        if ((fx & 1) == 0) *byte = (uint8_t)((*byte & 0x0Fu) | (n << 4));
        else               *byte = (uint8_t)((*byte & 0xF0u) | n);
    }
}

static inline void portrait_to_native_px(int x, int y, int *fx, int *fy) {
    if (g_k.is_portrait_fb) {
        if (!g_k.flip_180) { *fx = x; *fy = y; }
        else { *fx = g_k.fb_w - 1 - x; *fy = g_k.fb_h - 1 - y; }
    } else {
        if (!g_k.flip_180) { *fx = g_k.fb_w - 1 - y; *fy = x; }
        else { *fx = y; *fy = g_k.fb_h - 1 - x; }
    }
}

static inline void portrait_rect_to_native(SK_Rect r, int *nx, int *ny, int *nw, int *nh) {
    int x0 = r.x, y0 = r.y, x1 = r.x + r.w - 1, y1 = r.y + r.h - 1;
    int fx0, fy0, fx1, fy1;
    if (g_k.is_portrait_fb) {
        if (!g_k.flip_180) { fx0 = x0; fy0 = y0; fx1 = x1; fy1 = y1; }
        else { fx0 = g_k.fb_w - 1 - x1; fy0 = g_k.fb_h - 1 - y1; fx1 = g_k.fb_w - 1 - x0; fy1 = g_k.fb_h - 1 - y0; }
    } else {
        if (!g_k.flip_180) {
            fx0 = g_k.fb_w - 1 - y1; fx1 = g_k.fb_w - 1 - y0;
            fy0 = x0; fy1 = x1;
        } else {
            fx0 = y0; fx1 = y1;
            fy0 = g_k.fb_h - 1 - x1; fy1 = g_k.fb_h - 1 - x0;
        }
    }
    if (fx0 < 0) fx0 = 0;
    if (fy0 < 0) fy0 = 0;
    if (fx1 >= g_k.fb_w) fx1 = g_k.fb_w - 1;
    if (fy1 >= g_k.fb_h) fy1 = g_k.fb_h - 1;
    *nx = fx0; *ny = fy0;
    *nw = (fx1 >= fx0) ? (fx1 - fx0 + 1) : 0;
    *nh = (fy1 >= fy0) ? (fy1 - fy0 + 1) : 0;
}

void sk_fb_blit_gray(const uint8_t *src, int src_w, int src_h, int src_stride,
                     int rx, int ry, int rw, int rh) {
    if (!g_k.fb || !src || rw <= 0 || rh <= 0) return;
    if (rx < 0) { rw += rx; rx = 0; }
    if (ry < 0) { rh += ry; ry = 0; }
    if (rx + rw > src_w) rw = src_w - rx;
    if (ry + rh > src_h) rh = src_h - ry;
    if (rw <= 0 || rh <= 0) return;

    /* Fast path: native portrait 8bpp unflipped (exact row copy / LUT / inverted copy) */
    if (g_k.bpp == 8 && g_k.is_portrait_fb && !g_k.flip_180) {
        if (!g_k.inverted_gray && g_k.contrast_mode == 0) {
            for (int y = ry; y < ry + rh; y++) {
                memcpy(g_k.fb + (size_t)y * (size_t)g_k.stride + (size_t)rx,
                       src + (size_t)y * (size_t)src_stride + (size_t)rx,
                       (size_t)rw);
            }
        } else if (!g_k.inverted_gray) {
            for (int y = ry; y < ry + rh; y++) {
                uint8_t *dst = g_k.fb + (size_t)y * (size_t)g_k.stride + (size_t)rx;
                const uint8_t *srow = src + (size_t)y * (size_t)src_stride + (size_t)rx;
                for (int i = 0; i < rw; i++) dst[i] = g_k.contrast_lut[srow[i]];
            }
        } else {
            for (int y = ry; y < ry + rh; y++) {
                uint8_t *dst = g_k.fb + (size_t)y * (size_t)g_k.stride + (size_t)rx;
                const uint8_t *srow = src + (size_t)y * (size_t)src_stride + (size_t)rx;
                for (int i = 0; i < rw; i++) dst[i] = (uint8_t)(255u - g_k.contrast_lut[srow[i]]);
            }
        }
        return;
    }

    /* Fast path: native portrait 32bpp unflipped */
    if (g_k.bpp == 32 && g_k.is_portrait_fb && !g_k.flip_180) {
        for (int y = ry; y < ry + rh; y++) {
            uint32_t *dst = (uint32_t *)(g_k.fb + (size_t)y * (size_t)g_k.stride) + rx;
            const uint8_t *srow = src + (size_t)y * (size_t)src_stride + (size_t)rx;
            for (int i = 0; i < rw; i++) {
                uint8_t gv = g_k.contrast_lut[srow[i]];
                uint8_t g = g_k.inverted_gray ? (uint8_t)(255u - gv) : gv;
                dst[i] = 0xFF000000u | ((uint32_t)g << 16) | ((uint32_t)g << 8) | g;
            }
        }
        return;
    }

    /* Universal fallback (flip_180, landscape fb0, 16bpp, 4bpp) */
    for (int y = ry; y < ry + rh; y++) {
        const uint8_t *srow = src + (size_t)y * (size_t)src_stride;
        for (int x = rx; x < rx + rw; x++) {
            int fx, fy;
            portrait_to_native_px(x, y, &fx, &fy);
            put_native_px(fx, fy, g_k.contrast_lut[srow[x]]);
        }
    }
}

static WFM_MODE_INDEX_T map_waveform(SK_RefreshMode mode) {
    switch (mode) {
        case SK_REFRESH_DU:         return WFM_DU;
        /* PW5 (Malbec / MTK FW 5.18+) does not load waveform mode 7 (DU4);
         * fall back to GL16_FAST paired with 4-level software quantization. */
        case SK_REFRESH_DU4:        return g_k.is_mtk ? WFM_GL16_FAST : WFM_DU4;
        case SK_REFRESH_GL16:       return WFM_GL16_FAST;
        case SK_REFRESH_CLEAR:      return WFM_GC16;
        case SK_REFRESH_SOFT_CLEAR: return g_k.is_mtk ? WFM_GC16_PARTIAL : WFM_GC16;
        default:                    return WFM_GL16_FAST;
    }
}

/* Quantize an 8bpp native framebuffer rect in-place so DU (B&W) and DU4 (4-gray)
 * update cleanly even when UI uses soft paper grays (WFM_DU leaves mid-grays untouched). */
static void quantize_fb_rect(int nx, int ny, int nw, int nh, SK_RefreshMode mode) {
    if (g_k.bpp != 8 || !g_k.fb || nw <= 0 || nh <= 0) return;
    if (mode != SK_REFRESH_DU && mode != SK_REFRESH_DU4) return;

    static const uint8_t bayer4[4][4] = {
        {  0,  8,  2, 10 },
        { 12,  4, 14,  6 },
        {  3, 11,  1,  9 },
        { 15,  7, 13,  5 }
    };

    bool flip_panel = g_k.inverted_gray;
    bool dark_ui = (g_k.contrast_mode == 1);

    for (int y = ny; y < ny + nh; y++) {
        uint8_t *row = g_k.fb + (size_t)y * (size_t)g_k.stride;
        const uint8_t *brow = bayer4[y & 3];
        for (int x = nx; x < nx + nw; x++) {
            uint8_t lv = flip_panel ? (uint8_t)(255u - row[x]) : row[x];
            if (dark_ui) lv = (uint8_t)(255u - lv);

            uint8_t q;
            if (mode == SK_REFRESH_DU) {
                if (lv >= 0xF0u) {
                    q = 0xFFu;
                } else if (lv <= 0x6Eu) {
                    q = 0x00u;
                } else {
                    /* Ordered 4x4 Bayer dither keeps covered tiles distinct from white */
                    int thr = (int)brow[x & 3] * 16 + 8; /* 8..248 */
                    int norm = ((int)lv - 0x6E) * 255 / (0xF0 - 0x6E);
                    q = (norm > thr) ? 0xFFu : 0x00u;
                }
            } else {
                /* 4-level quantization for DU4 (and MTK GL16_FAST fallback) */
                if (lv >= 0xF2u)      q = 0xFFu;
                else if (lv >= 0xAAu) q = 0xAAu;
                else if (lv >= 0x55u) q = 0x55u;
                else                  q = 0x00u;
            }

            if (dark_ui) q = (uint8_t)(255u - q);
            row[x] = flip_panel ? (uint8_t)(255u - q) : q;
        }
    }
}

void sk_fb_refresh(const SK_Rect *rects, int count, SK_RefreshMode mode, bool wait_for_sync) {
    if (g_k.fbfd < 0 || !rects || count <= 0) return;
    FBInkConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.wfm_mode = map_waveform(mode);
    cfg.is_flashing = (mode == SK_REFRESH_CLEAR);

    for (int i = 0; i < count; i++) {
        int nx, ny, nw, nh;
        portrait_rect_to_native(rects[i], &nx, &ny, &nw, &nh);
        if (nw <= 0 || nh <= 0) continue;
        quantize_fb_rect(nx, ny, nw, nh, mode);
        fbink_refresh(g_k.fbfd, (uint32_t)ny, (uint32_t)nx, (uint32_t)nw, (uint32_t)nh, &cfg);
    }
    if (wait_for_sync) {
        fbink_wait_for_complete(g_k.fbfd, LAST_MARKER);
    }
}

void sk_fb_full_refresh(const uint8_t *src, int src_w, int src_h, int src_stride,
                        SK_RefreshMode mode) {
    sk_fb_blit_gray(src, src_w, src_h, src_stride, 0, 0, src_w, src_h);
    FBInkConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.wfm_mode = map_waveform(mode);
    cfg.is_flashing = (mode == SK_REFRESH_CLEAR);
    fbink_refresh(g_k.fbfd, 0, 0, 0, 0, &cfg);
    fbink_wait_for_complete(g_k.fbfd, LAST_MARKER);
}

void sk_platform_dump_frame(const char *name, const uint8_t *buf, int w, int h, int stride) {
    (void)name; (void)buf; (void)w; (void)h; (void)stride;
}

bool sk_platform_is_kindle(void) {
    return true;
}

const char *sk_storage_file(const char *filename, char *buf, int buf_size) {
    struct stat st;
    if (stat("/mnt/us/games/kindle-tictactoe", &st) == 0 && S_ISDIR(st.st_mode)) {
        snprintf(buf, (size_t)buf_size, "/mnt/us/games/kindle-tictactoe/%s", filename);
    } else if (mkdir("/mnt/us/games", 0755) == 0 ||
               (stat("/mnt/us/games", &st) == 0 && S_ISDIR(st.st_mode))) {
        mkdir("/mnt/us/games/kindle-tictactoe", 0755);
        snprintf(buf, (size_t)buf_size, "/mnt/us/games/kindle-tictactoe/%s", filename);
    } else {
        snprintf(buf, (size_t)buf_size, "/tmp/%s", filename);
    }
    return buf;
}

static bool lipc_get_int(const char *service, const char *prop, int *out_val) {
    char cmd[160];
    snprintf(cmd, sizeof(cmd), "lipc-get-prop %s %s 2>/dev/null", service, prop);
    FILE *p = popen(cmd, "r");
    if (!p) return false;
    char buf[64] = {0};
    bool got = (fgets(buf, sizeof(buf), p) != NULL);
    int rc = pclose(p);
    if (!got || rc != 0) return false;
    char *s = buf;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '\0' || *s == '\n' || *s == '\r') return false;
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (end == s) return false;
    while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') end++;
    if (*end != '\0') return false;
    *out_val = (int)v;
    return true;
}

static bool lipc_set_int(const char *service, const char *prop, int val) {
    char cmd[160];
    snprintf(cmd, sizeof(cmd), "lipc-set-prop -i %s %s %d >/dev/null 2>&1", service, prop, val);
    if (system(cmd) == 0) return true;
    snprintf(cmd, sizeof(cmd), "lipc-set-prop %s %s %d >/dev/null 2>&1", service, prop, val);
    return (system(cmd) == 0);
}

void sk_hw_probe(SK_HwState *out) {
    memset(out, 0, sizeof(*out));
    int v = 0, mx = 0;

    if (lipc_get_int("com.lab126.powerd", "flIntensity", &v) && v >= 0) {
        out->has_brightness = true;
        if (!lipc_get_int("com.lab126.powerd", "flMaxIntensity", &mx) || mx <= 0) mx = 24;
        if (v > mx) mx = v;
        out->brightness = v;
        out->brightness_max = mx;
    }

    const char *amber_keys[2] = { "currentAmberLevel", "schedAmberLevel" };
    for (int i = 0; i < 2; i++) {
        if (lipc_get_int("com.lab126.powerd", amber_keys[i], &v) && v >= 0) {
            out->has_warmth = true;
            snprintf(out->warmth_prop, sizeof(out->warmth_prop), "%s", amber_keys[i]);
            if (!lipc_get_int("com.lab126.powerd", "maxAmberLevel", &mx) || mx <= 0) mx = 24;
            if (v > mx) mx = v;
            out->warmth = v;
            out->warmth_max = mx;
            break;
        }
    }

    if (lipc_get_int("com.lab126.cmd", "wirelessEnable", &v) && (v == 0 || v == 1)) {
        out->has_airplane = true;
        out->airplane_on = (v == 0);
        snprintf(out->airplane_svc, sizeof(out->airplane_svc), "com.lab126.cmd");
        snprintf(out->airplane_prop, sizeof(out->airplane_prop), "wirelessEnable");
    } else if (lipc_get_int("com.lab126.wifid", "enable", &v) && (v == 0 || v == 1)) {
        out->has_airplane = true;
        out->airplane_on = (v == 0);
        snprintf(out->airplane_svc, sizeof(out->airplane_svc), "com.lab126.wifid");
        snprintf(out->airplane_prop, sizeof(out->airplane_prop), "enable");
    }
}

bool sk_hw_set_brightness(SK_HwState *hw, int val) {
    if (!hw || !hw->has_brightness) return false;
    if (val < 0) val = 0;
    if (val > hw->brightness_max) val = hw->brightness_max;
    if (!lipc_set_int("com.lab126.powerd", "flIntensity", val)) return false;
    hw->brightness = val;
    return true;
}

bool sk_hw_set_warmth(SK_HwState *hw, int val) {
    if (!hw || !hw->has_warmth || !hw->warmth_prop[0]) return false;
    if (val < 0) val = 0;
    if (val > hw->warmth_max) val = hw->warmth_max;
    if (!lipc_set_int("com.lab126.powerd", hw->warmth_prop, val)) return false;
    hw->warmth = val;
    return true;
}

bool sk_hw_set_airplane(SK_HwState *hw, bool on) {
    if (!hw || !hw->has_airplane || !hw->airplane_svc[0] || !hw->airplane_prop[0]) return false;
    int wire = on ? 0 : 1;
    bool ok = lipc_set_int(hw->airplane_svc, hw->airplane_prop, wire);
    if (!ok && strcmp(hw->airplane_svc, "com.lab126.cmd") == 0) {
        ok = lipc_set_int("com.lab126.wifid", "enable", wire);
        if (ok) {
            snprintf(hw->airplane_svc, sizeof(hw->airplane_svc), "com.lab126.wifid");
            snprintf(hw->airplane_prop, sizeof(hw->airplane_prop), "enable");
        }
    }
    if (!ok) return false;
    hw->airplane_on = on;
    return true;
}

const char *sk_platform_script_name(void) {
    return NULL;
}
