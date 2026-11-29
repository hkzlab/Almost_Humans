/* The SDL3 video backend: window, renderer, texture and the two 8bpp pages.
 *
 * Indexed 320x200 (mode 13h) or 320x192 (mode X) through a palette LUT into
 * a 4:3 picture that is letterboxed and centred in a resizable window; the
 * shorter mode-X field is centred inside that picture (black borders) so it
 * keeps mode 13h's pixel aspect.  --aspect off makes the picture square
 * pixels (no vertical stretch) and --scale integer keeps whole-pixel scales.
 * The loop is paced by the tick gate, not vsync.
 * Port-only: it replaces the VGA/CRTC services the original programs directly.
 * Deviation: D-04 (flat pages; the mode-X model is core-side).
 */
#include "osystem.h"
#include "sdl3/sdl3.h"

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>
#if defined(HUMANSRE_TEST_PROBES)
#    include <stdlib.h> /* getenv: the present-rate probe */
#endif

static VideoMode _vid_mode = (VideoMode)-1;   // the core's last mode set
static ViewportMode _vid_viewport =
    VIEWPORT_CLASSIC; // the view the core was asked for
static int _vid_aspect = 1; // 4:3 correction on (the original's tall pixels)
static int _vid_integer;    // whole-pixel scales only in the fit

static SDL_Window *_win;
static SDL_Renderer *_ren;
static SDL_Texture *_tex;
static int32_t _tex_w = VIDEO_SCREEN_W; // the texture's width = the field
static int32_t _tex_rows = VIDEO_SCREEN_H; // the texture's height = the field
static uint8_t _pages[2][VIDEO_PAGE_BYTES];
static uint32_t _lut[256]; // the palette LUT, 6-bit expanded

/* The default window is the picture's own width at 3x (or 1.5x in wide mode);
 * the height follows the same ratio through _vid_box_rows(), so the first
 * frame has no bars (960x720 with aspect correction, 960x600 without). */
#define WINDOW_DEFAULT_WIDTH 960

/* The adjusted picture is 320x240 (scaled: 640x480): the 4:3 box the standard
 * 200-row field is stretched into.  VGA pixels are ~1.2 tall, so a shorter
 * field (mode X's 192 rows) is centred in that box with black borders instead
 * of being stretched by a different factor.  --aspect off uses the standard
 * field's own height as the box instead, so the pixels stay square.
 */
#define VID_ADJUSTED_H 240

void sdl3_video_set_viewport(ViewportMode mode)
{
#if HUMANSRE_VIEWPORT_WIDE
    _vid_viewport = mode == VIEWPORT_WIDE ? VIEWPORT_WIDE : VIEWPORT_CLASSIC;
#else
    (void)mode; // the classic build cannot double the viewport
    _vid_viewport = VIEWPORT_CLASSIC;
#endif
}

ViewportMode sdl3_video_viewport_mode(void) { return _vid_viewport; }

void sdl3_video_set_aspect(int on) { _vid_aspect = on != 0; }

void sdl3_video_set_integer_scale(int on) { _vid_integer = on != 0; }

/** @brief The viewport's pixel factor: 1 in classic mode, 2 in wide mode. */
static int32_t _vid_factor(void)
{ return _vid_viewport == VIEWPORT_WIDE ? 2 : 1; }

/** @brief The field's width: 320 in classic mode, 640 in wide mode.
 *
 * @return the width in pixels
 */
static int32_t _field_w(void)
{ return (int32_t)VIDEO_SCREEN_W * _vid_factor(); }

/** @brief The picture box's rows at factor 1: 240 (4:3) or 200 (square).
 *
 * @return the box height in logical rows
 */
static int32_t _vid_box_rows(void)
{ return _vid_aspect ? VID_ADJUSTED_H : (int32_t)VIDEO_SCREEN_H; }

#if defined(HUMANSRE_TEST_PROBES)
/* Test probe (HUMANSRE_TEST_PROBES): HUMANSRE_RATE_PROBE also reports the
 * present rate.  Never part of a release build. */
static int32_t _present_probe;
#endif


/**
 * @brief Expand a 6-bit DAC value to 8 bits (v * 4 + v / 16).
 *
 * @param v the 6-bit colour
 * @return the expanded 8-bit colour
 */
static uint8_t _expand6(uint8_t v) { return (uint8_t)((v << 2) | (v >> 4)); }

/** @brief The texture is exactly the field's size: a taller texture with a
 * sub-rect would let the linear filter sample the hidden rows (visible as
 * a one-row bleed of stale pixels at the bottom edge in mode X).
 *
 * @param w the field width
 * @param rows the row count
 */
static void _vid_make_texture(int32_t w, int32_t rows)
{
    if (_tex) SDL_DestroyTexture(_tex);
    _tex = SDL_CreateTexture(_ren, SDL_PIXELFORMAT_ARGB8888,
                             SDL_TEXTUREACCESS_STREAMING, w, rows);
    /* The default (linear) blurs every pixel of a 320-wide field upscaled 3x
     * or more; PIXELART keeps the source pixels crisp. */
#if SDL_VERSION_ATLEAST(3, 4, 0)
    SDL_SetTextureScaleMode(_tex, SDL_SCALEMODE_PIXELART);
#else
    SDL_SetTextureScaleMode(_tex, SDL_SCALEMODE_LINEAR);
#endif
    _tex_w = w;
    _tex_rows = rows;
}

/**
 * @brief Create the window, renderer and texture on the first mode set.
 */
static void _vid_init_video(void)
{
    /* the window is the picture's own ratio at the default width, so the very
     * first frame is the picture alone: 960x720 with aspect correction, or
     * 960x600 when it is off */
    const int32_t win_h =
        WINDOW_DEFAULT_WIDTH * _vid_box_rows() / (int32_t)VIDEO_SCREEN_W;

    if (!SDL_CreateWindowAndRenderer(HUMANSRE_PROJECT_TITLE,
                                     WINDOW_DEFAULT_WIDTH, win_h,
                                     SDL_WINDOW_RESIZABLE, &_win, &_ren))
        SDL_Log("window: %s", SDL_GetError());
    else SDL_Log("video: %s renderer", SDL_GetRendererName(_ren));

    /* No renderer vsync: the loop is paced by the tick gate (game_main's
     * tickSync, the [0x5AC8] equivalent).  The original's foreground never
     * blocks on the display either - the CRTC flip is latched at vsync by
     * the ISR - so a 60 Hz host display must not drag the 70 Hz flow. */

    _vid_make_texture(_field_w(), (int32_t)VIDEO_SCREEN_H * _vid_factor());
    for (uint32_t i = 0; i < 256u; i++) _lut[i] = 0xFF000000u; // opaque black
    /* the bars' colour, once: it persists across frames */
    if (_ren) SDL_SetRenderDrawColor(_ren, 0, 0, 0, 255);
#if defined(HUMANSRE_TEST_PROBES)
    _present_probe = getenv("HUMANSRE_RATE_PROBE") != NULL;
#endif
}

void sdl3_video_set_mode(VideoMode mode)
{
    if (!_win) _vid_init_video();
    if (mode == _vid_mode) return;
    _vid_mode = mode;
    SDL_Log("video: mode switched to %s (view %s)",
            mode == VIDEO_MODE_X ? "VGA mode X" : "VGA mode 13h",
            _vid_viewport == VIEWPORT_WIDE ? "wide" : "classic");
}

/**
 * @brief The i-th of the two display pages.
 *
 * @param which the page selector
 * @return the page, masked to 0 or 1
 */
static uint8_t *_vid_page(int32_t which) { return _pages[which & 1]; }

/**
 * @brief Present one page through the palette LUT.
 *
 * @param which the page selector
 * @param rows the field's row count
 */
static void _vid_present(int32_t which, int32_t rows)
{
#if defined(HUMANSRE_TEST_PROBES)
    const Uint64 started = SDL_GetTicksNS();
#endif
    int outW = 0, outH = 0;
    SDL_GetRenderOutputSize(_ren, &outW, &outH);

    const uint8_t *p = _pages[which & 1];
    const int32_t w = _field_w();
    static uint32_t argb[VIDEO_PAGE_BYTES];

    for (int32_t i = 0; i < w * rows; i++) argb[i] = _lut[p[i]];

    SDL_UpdateTexture(_tex, NULL, argb, (int)((uint32_t)w * 4u));
    SDL_RenderClear(_ren);

    /* Fit the picture into whatever window size the user picked: as large as
     * fits, centred, black bars on the free axis.  Scaling the destination
     * rect (not drawing at native size) keeps the source pixel grid intact for
     * PIXELART sampling; the draw is in pixels, so no render scale is set.
     * The box is the standard 200-row field: a shorter field (mode X's 192)
     * keeps the box's scale and is centred in it, the clear supplying the
     * black borders, so both modes present the same pixel aspect.  The box is
     * 4:3 by default; with aspect correction off it is the standard field's
     * own height, so 320x200 stays square and is not stretched. */
    const int32_t std = (int32_t)VIDEO_SCREEN_H * _vid_factor();
    const int32_t vh = _vid_box_rows() * _vid_factor();

    float scale = (float)outW / (float)w;
    if (scale * (float)vh > (float)outH) scale = (float)outH / (float)vh;
    /* --scale integer: whole device pixels only.  A window too small for one
     * keeps the fractional scale so the picture does not vanish. */
    if (_vid_integer && scale >= 1.0f) scale = (float)(int32_t)scale;
    const float dw = (float)w * scale;
    /* a taller field cannot come from the core (the contract's 192/200 rows,
     * doubled); the clamp only keeps one from drawing outside the box */
    const float dh =
        (float)vh * scale * (float)(rows < std ? rows : std) / (float)std;
    float dx = ((float)outW - dw) / 2.0f;
    float dy = ((float)outH - dh) / 2.0f;

    /* whole-pixel scales also get whole-pixel placement */
    if (_vid_integer) {
        dx = (float)(int32_t)dx;
        dy = (float)(int32_t)dy;
    }
    const SDL_FRect dst = { dx, dy, dw, dh };
    SDL_RenderTexture(_ren, _tex, NULL, &dst);
    SDL_RenderPresent(_ren);
#if defined(HUMANSRE_TEST_PROBES)
    if (_present_probe) {
        static uint32_t frames;
        static Uint64 windowStart, total, worst;
        const Uint64 done = SDL_GetTicksNS();
        frames++;
        total += done - started;
        if (done - started > worst) worst = done - started;
        if (!windowStart) {
            windowStart = done;
            return;
        }
        double s = (double)(done - windowStart) / 1e9;
        if (s >= 5.0) {
            /* Scene playback presents from its own loops too, so this can
             * exceed the tick rate: it is not the loop rate. */
            SDL_Log("present rate: %.2f Hz (videoPresent calls), mean %.2f ms, "
                    "worst %.2f ms, output %dx%d, field %dx%d, "
                    "picture %.0fx%.0f scale %.2f",
                    (double)frames / s, (double)total / (double)frames / 1e6,
                    (double)worst / 1e6, outW, outH, w, rows, dw, dh, scale);
            frames = 0;
            total = 0;
            worst = 0;
            windowStart = done;
        }
    }
#endif /* HUMANSRE_TEST_PROBES */
}

void sdl3_video_set_palette(const uint8_t *p6, uint32_t first, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        uint8_t r = _expand6(p6[i * 3]), g = _expand6(p6[i * 3 + 1]),
                b = _expand6(p6[i * 3 + 2]);
        _lut[first + i] =
            0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    }
}

/**
 * @brief Toggle the window between windowed and desktop fullscreen.
 *
 * No fullscreen mode is ever set on the window, so SDL3 makes this borderless
 * desktop fullscreen: the display mode is untouched.  The present re-reads the
 * output size every frame, so the 4:3 fit follows on the next one.
 */
void sdl3_video_toggle_fullscreen(void)
{
    bool on;

    if (!_win) return;
    on = (SDL_GetWindowFlags(_win) & SDL_WINDOW_FULLSCREEN) != 0;
    /* shortcut: the request is asynchronous on X11/Wayland, so one frame may
     * still present at the old output size; call SDL_SyncWindow if that shows */
    if (!SDL_SetWindowFullscreen(_win, !on))
        SDL_Log("fullscreen: %s", SDL_GetError());
    else SDL_Log("fullscreen: %s", on ? "windowed" : "desktop fullscreen");
}

uint8_t *sdl3_video_page(int32_t which) { return _vid_page(which); }

void sdl3_video_present(int32_t which, uint32_t rows)
{
    /* the core names the field; the texture is rebuilt only when it changes
     * (mode 13h 200, mode X 192, the wide level's whole page 400) */
    int32_t h = (int32_t)rows;

    if (!_win) _vid_init_video();
    if (h <= 0) return;
    if (h != _tex_rows || _field_w() != _tex_w)
        _vid_make_texture(_field_w(), h);
    _vid_present(which, h);
}
