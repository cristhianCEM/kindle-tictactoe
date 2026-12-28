#ifndef SK_PLATFORM_H
#define SK_PLATFORM_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * Kindle Sudoku - Portrait-First E-Ink Platform Abstraction
 * Always exposes logical portrait coordinates (screen_w <= screen_h).
 * ============================================================================ */

#define SK_MAX_TOUCHES     10
#define SK_MAX_DIRTY_RECTS 16

typedef enum {
    SK_REFRESH_DU = 0,         /* WFM_DU: fastest B&W (~150-200ms) */
    SK_REFRESH_DU4 = 1,        /* WFM_DU4: fast 4-level grayscale (~200-260ms) */
    SK_REFRESH_GL16 = 2,       /* WFM_GL16_FAST: crisp 16-level paper grayscale */
    SK_REFRESH_CLEAR = 3,      /* WFM_GC16 flashing: full anti-ghosting clear */
    SK_REFRESH_SOFT_CLEAR = 4  /* WFM_GC16 non-flashing: quiet clean refresh */
} SK_RefreshMode;

typedef struct {
    int x;
    int y;
    int w;
    int h;
} SK_Rect;

typedef struct {
    bool active;
    bool just_pressed;
    bool just_released;
    int id;
    int x;
    int y;
    int down_x;
    int down_y;
    uint64_t down_us;
} SK_TouchPoint;

typedef enum {
    SK_KEY_NONE   = 0,
    SK_KEY_UP     = 1u << 0,
    SK_KEY_DOWN   = 1u << 1,
    SK_KEY_LEFT   = 1u << 2,
    SK_KEY_RIGHT  = 1u << 3,
    SK_KEY_ENTER  = 1u << 4,
    SK_KEY_BACK   = 1u << 5,
    SK_KEY_QUIT   = 1u << 6
} SK_KeyMask;

typedef struct {
    SK_TouchPoint touches[SK_MAX_TOUCHES];
    uint32_t keys_held;
    uint32_t keys_pressed;
    bool quit_requested;
} SK_InputState;

typedef struct {
    int screen_w;        /* Portrait width */
    int screen_h;        /* Portrait height */
    int bpp;
    bool is_mtk;
    bool is_color;
    bool is_portrait_fb;
    bool flip_180;
    char device_name[64];
} SK_DisplayInfo;

typedef struct {
    bool flip_180;
    bool no_grab;
    bool probe_only;
    /* Headless options */
    int headless_w;
    int headless_h;
    const char *dump_dir;
    const char *script_name;
} SK_PlatformConfig;

bool sk_platform_init(const SK_PlatformConfig *cfg, SK_DisplayInfo *out_info);
void sk_platform_shutdown(void);
void sk_platform_toggle_flip_180(SK_DisplayInfo *out_info);

uint64_t sk_now_us(void);
void sk_sleep_us(uint64_t us);
void sk_input_wait(int timeout_ms);
void sk_input_poll(SK_InputState *state);

/* Blit a full-resolution portrait grayscale buffer rect directly into /dev/fb0 */
void sk_fb_blit_gray(const uint8_t *src, int src_w, int src_h, int src_stride,
                     int rx, int ry, int rw, int rh);
void sk_fb_refresh(const SK_Rect *rects, int count, SK_RefreshMode mode, bool wait_for_sync);
void sk_fb_full_refresh(const uint8_t *src, int src_w, int src_h, int src_stride,
                        SK_RefreshMode mode);

/* Software Dark Mode inversion applied at blit time: 0=Claro, 1=Oscuro */
void    sk_fb_set_contrast(uint8_t mode);
uint8_t sk_fb_get_contrast(void);

/* Real Kindle hardware controls via com.lab126.powerd / com.lab126.cmd (LIPC) */
typedef struct {
    bool has_brightness;
    int  brightness;       /* 0..brightness_max */
    int  brightness_max;

    bool has_warmth;
    int  warmth;           /* 0..warmth_max */
    int  warmth_max;
    char warmth_prop[32];  /* Runtime-detected LIPC property name */

    bool has_airplane;
    bool airplane_on;      /* true = wirelessEnable == 0 (or wifid enable == 0) */
    char airplane_svc[32]; /* Runtime-detected service */
    char airplane_prop[32];/* Runtime-detected property */
} SK_HwState;

void sk_hw_probe(SK_HwState *out);
bool sk_hw_set_brightness(SK_HwState *hw, int val);
bool sk_hw_set_warmth(SK_HwState *hw, int val);
bool sk_hw_set_airplane(SK_HwState *hw, bool on);

void sk_platform_dump_frame(const char *name, const uint8_t *buf, int w, int h, int stride);
bool sk_platform_is_kindle(void);
const char *sk_storage_file(const char *filename, char *buf, int buf_size);

/* Headless test helper: returns scripted action name if running headless */
const char *sk_platform_script_name(void);

#ifdef __cplusplus
}
#endif

#endif /* SK_PLATFORM_H */
