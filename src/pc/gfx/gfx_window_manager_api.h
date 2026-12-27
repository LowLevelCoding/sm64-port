#ifndef GFX_WINDOW_MANAGER_API_H
#define GFX_WINDOW_MANAGER_API_H

#include <stdint.h>
#include <stdbool.h>

// Keep the clock units fixed when switching between one and two draws per tick.
#ifdef __cplusplus
extern "C" {
#endif
extern bool gfx_interpolation_enabled;
#ifdef __cplusplus
}
#endif

#ifdef VERSION_EU
#define FRAME_INTERVAL_US_NUMERATOR (gfx_interpolation_enabled ? 20000 : 40000)
#define FRAME_INTERVAL_US_DENOMINATOR 1
#else
#define FRAME_INTERVAL_US_NUMERATOR (gfx_interpolation_enabled ? 50000 : 100000)
#define FRAME_INTERVAL_US_DENOMINATOR 3
#endif

struct GfxWindowManagerAPI {
    void (*init)(const char *game_name, bool start_in_fullscreen);
    void (*set_keyboard_callbacks)(bool (*on_key_down)(int scancode), bool (*on_key_up)(int scancode), void (*on_all_keys_up)(void));
    void (*set_fullscreen_changed_callback)(void (*on_fullscreen_changed)(bool is_now_fullscreen));
    void (*set_fullscreen)(bool enable);
    void (*main_loop)(void (*run_one_game_iter)(void));
    void (*get_dimensions)(uint32_t *width, uint32_t *height);
    void (*handle_events)(void);
    bool (*start_frame)(void);
    void (*swap_buffers_begin)(void);
    void (*swap_buffers_end)(void);
    double (*get_time)(void); // For debug
};

#endif
