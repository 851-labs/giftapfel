// The C interface between shell_mac.m, metal_mac.m and a11y_mac.m, on top of ../ui_host_abi.h.
#pragma once
#include "../ui_host_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

// TextRun.align backdrop polarity bits (bits 4..5; 0 = auto).
#ifndef UI_RUN_ON_LIGHT
#define UI_RUN_ON_LIGHT      0x10u
#endif
#ifndef UI_RUN_ON_DARK
#define UI_RUN_ON_DARK       0x20u
#endif

// The NSWindow of a host.
void *blood_mac_nswindow(uint64_t host);

// Default NSNotificationCenter names posted by UiWinDelegate when AppKit reports a failed
// full-screen transition via windowDidFailToEnterFullScreen: or windowDidFailToExitFullScreen:
// (AppKit defines no public NSWindow notification constants for those two delegate callbacks).
// Posted synchronously with `object = window` (and nil userInfo) after resetting in-flight
// shell flags and releasing the shell borrow.
#define UI_MAC_WINDOW_DID_FAIL_TO_ENTER_FULLSCREEN_NOTIFICATION \
    "BloodUiWindowDidFailToEnterFullScreenNotification"
#define UI_MAC_WINDOW_DID_FAIL_TO_EXIT_FULLSCREEN_NOTIFICATION \
    "BloodUiWindowDidFailToExitFullScreenNotification"

#ifdef __OBJC__
// What accessibility needs from the view that takes the text (shell_mac.m).
@protocol UiTextGeometry
- (BOOL)screenRect:(NSRect *)out ofText:(NSRange)range lines:(uint32_t)most;
- (NSRange)visibleText;
- (void)selectText:(NSRange)range;
- (void)replaceText:(NSRange)range with:(NSString *)text;
@end
#endif

// Native macOS accessibility adapter internal C interface (a11y_mac.m -> shell_mac.m).
typedef struct UiMacA11y UiMacA11y;
typedef void (*UiA11yActionCb)(void *ctx, uint32_t action, uint64_t node_id);
UiMacA11y *ui_mac_a11y_create(void *ns_view_or_null, UiA11yActionCb cb, void *ctx);
void       ui_mac_a11y_set_ui_scale(UiMacA11y *a, float ui_scale);
bool       ui_mac_a11y_update(
    UiMacA11y *a,
    const UiA11yNode *nodes, uint64_t node_count,
    const uint64_t *removed, uint64_t removed_count,
    const uint8_t *text_bytes, uint64_t text_len,
    uint64_t focus_id, bool focus_changed
);
bool       ui_mac_a11y_announce(UiMacA11y *a, const uint8_t *text, uint64_t text_len, bool polite);
void       ui_mac_a11y_reset_cursor_rects(UiMacA11y *a);
void       ui_mac_a11y_set_cursor_override(UiMacA11y *a, bool active);
void       ui_mac_a11y_sync_cursor_rects(UiMacA11y *a);
void      *ui_mac_a11y_root_children(UiMacA11y *a);
void      *ui_mac_a11y_focused_element(UiMacA11y *a);
// The text of the focused text area, or NULL.
void      *ui_mac_a11y_focused_text(UiMacA11y *a);
void      *ui_mac_a11y_hit_test(UiMacA11y *a, float screen_x, float screen_y);
uint64_t   ui_mac_a11y_node_count(UiMacA11y *a);
void       ui_mac_a11y_detach(UiMacA11y *a);
void       ui_mac_a11y_destroy(UiMacA11y *a);

// Metal renderer internal C interface (metal_mac.m -> shell_mac.m).
typedef struct UiMetal UiMetal;
UiMetal *ui_metal_create(void *ca_metal_layer_or_null, uint32_t width_pt, uint32_t height_pt, float scale, bool headless);
void     ui_metal_resize(UiMetal *m, uint32_t width_pt, uint32_t height_pt, float scale);
uint64_t ui_metal_render(
    UiMetal *m,
    const QuadInst *quads, uint32_t quad_count,
    const TextRun *runs, uint32_t run_count,
    const uint8_t *text_bytes, uint64_t text_len,
    const StrokeInst *strokes, uint32_t stroke_count,
    const ImageInst *images, uint32_t image_count,
    bool sync_transaction,
    float sidebar_w_pt
);
// UI_METAL_FRAME_NO_GLYPH_BUDGET suppresses per-frame cold-glyph deferral without forcing a
// synchronous CATransaction present.
#define UI_METAL_FRAME_SYNC            (1u << 0)
#define UI_METAL_FRAME_OFFSCREEN       (1u << 1)
#define UI_METAL_FRAME_NO_GLYPH_BUDGET (1u << 2)
// The full frame: clip slots 0..clip_count are the frame's clips, the ones StrokeInst.meta[0] and
// TriInst.meta[0] name; shaped text and icon clips take the slots after them.
uint64_t ui_metal_render_frame(
    UiMetal *m, const QuadInst *quads, uint32_t quad_count, const TriInst *tris, uint32_t tri_count,
    const IconRun *icons, uint32_t icon_count, const TextRun *runs, uint32_t run_count,
    const uint8_t *text_bytes, uint64_t text_len, const StrokeInst *strokes, uint32_t stroke_count,
    const ImageInst *images, uint32_t image_count, const ClipRect *clips, uint32_t clip_count,
    float sidebar_w_pt, uint32_t flags
);
bool     ui_metal_register_face(UiMetal *m, uint32_t face, const uint8_t *spec, uint64_t spec_len, uint32_t weight);
uint64_t ui_metal_field_offsets(UiMetal *m, const uint8_t *text, uint64_t len, float size, uint64_t face, const uint64_t *bytes, uint64_t count, float *out, uint64_t cap);
bool     ui_metal_measure_text_cached(UiMetal *m, const uint8_t *text, uint64_t text_len, float size_pt, uint32_t weight, float *width);
float    ui_metal_measure_text(UiMetal *m, const uint8_t *text, uint64_t text_len, float size_pt, uint32_t weight, const uint8_t *family, uint64_t family_len);
bool     ui_metal_font_metrics(UiMetal *m, float size_pt, uint32_t face, float out[4]);
uint32_t ui_metal_upload_image(UiMetal *m, uint32_t image, const uint8_t *rgba, uint64_t len, uint32_t w, uint32_t h);
void     ui_metal_release_image(UiMetal *m, uint32_t image);
void     ui_metal_set_icon_ready_cb(UiMetal *m, void (*cb)(void *), void *ctx);
// The opaque color, in sRGB, that every frame starts from. Without it they start transparent.
void     ui_metal_set_clear(UiMetal *m, double r, double g, double b);
void     ui_metal_set_overlay_layer(UiMetal *m, void *ca_metal_layer_or_null);
// From the next frame on, pixels show in the same transaction as other layer changes.
void     ui_metal_use_layer_contents(UiMetal *m);
bool     ui_metal_uses_layer_contents(const UiMetal *m);
// Lets go of the surfaces that a window at rest has no use for, but one. Gives the number of the next frame.
uint32_t ui_metal_trim_layer_contents(UiMetal *m);
// Lets go of everything that the next frame can make again, if that is still `frame`.
void     ui_metal_rest(UiMetal *m, uint32_t frame);
// Keeps the caret solid until it is let go.
void     ui_metal_hold_caret(UiMetal *m, bool held);
uint64_t ui_metal_dropped_frames(UiMetal *m);
uint64_t ui_metal_dropped_quads(UiMetal *m);
bool     ui_metal_trace_enabled(const UiMetal *m);
void     ui_metal_trace_sync_tx(UiMetal *m, uint32_t reason_mask, bool flushed, uint64_t flush_ns);
bool     ui_metal_save_png(UiMetal *m, const char *path);
uint64_t ui_metal_read_pixels(UiMetal *m, uint8_t *dst, uint64_t dst_cap);
// The pixels of a picture of View.picture by its number, as far as it is there.
struct CGImage *ui_metal_picture_image(UiMetal *m, uint32_t number) __attribute__((cf_returns_retained));
void     ui_metal_destroy(UiMetal *m);

#ifdef __cplusplus
}
#endif
