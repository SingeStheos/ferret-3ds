// leap.h - lightweight and cool framebuffer library
//
// version 1.6.0m
// cool update
//
// example:
//   #define LEAP_IMPLEMENTATION
//   #include "leap.h"
//
//   int main() {
//       LeapWindow* win = leap_create(640, 480, "My App");
//       while (leap_poll(win)) {
//           uint32_t* px = leap_pixels(win);
//           int w = leap_width(win), h = leap_height(win);
//           for (int y = 0; y < h; y++)
//               for (int x = 0; x < w; x++)
//                   px[y * w + x] = 0xFF000000 | (x ^ y);
//           leap_present(win);
//       }
//       leap_destroy(win);
//   }
//
// Pixel format: 0xAARRGGBB, row-major, top-left origin (y=0 is the top row).
// Only one translation unit should define LEAP_IMPLEMENTATION.
//
// Supported backends: Win32 (GDI), macOS (Cocoa), Linux/X11 (Xlib).
// Beta support for: Android (NativeActivity, see .zip file), Nintendo 3DS
// (libctru/devkitARM, see the 3ds/ folder and build-3ds.bat).
//
// MIT license. if you make something with this, credit and preserve this license.

#ifndef LEAP_H
#define LEAP_H

// POSIX names the Linux backend needs (CLOCK_MONOTONIC, nanosleep, usleep,
// useconds_t) are hidden by default under strict -std=c99 / -std=c11. Asking
// for them here fixes that for anyone who builds leap.h that way. It has to
// happen before the first system header is pulled in, which is why it sits
// above the includes below -- and why it only works when leap.h is the first
// header included in the file (otherwise pass -D_DEFAULT_SOURCE yourself).
#if defined(LEAP_IMPLEMENTATION) && !defined(_DEFAULT_SOURCE) && !defined(_WIN32) && !defined(__APPLE__)
#define _DEFAULT_SOURCE
#endif

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct LeapWindow LeapWindow;

// Key codes for leap_key_down / the key callback. Deliberately small: just
// enough for basic input. Printable ASCII keys use their ASCII value.
// LEAP_KEY_CTRL and LEAP_KEY_SHIFT report true if either the left or right
// key of that pair is held -- the two sides aren't distinguished.
enum {
    LEAP_KEY_ESCAPE = 256,
    LEAP_KEY_UP,
    LEAP_KEY_DOWN,
    LEAP_KEY_LEFT,
    LEAP_KEY_RIGHT,
    LEAP_KEY_SPACE,
    LEAP_KEY_ENTER,
    LEAP_KEY_CTRL,
    LEAP_KEY_SHIFT,
    LEAP_KEY_COUNT
};

// Create a window of the given size with the given title.
// Returns NULL on failure.
LeapWindow* leap_create(int width, int height, const char* title);

// Destroy the window and free all associated resources.
void leap_destroy(LeapWindow* win);

// Pump the OS event queue. Returns false when the window should close
// (user clicked the close button, pressed Alt+F4, etc).
bool leap_poll(LeapWindow* win);

// Get a pointer to the raw pixel buffer (width * height uint32_t, format
// 0xAARRGGBB). The pointer is valid until the next leap_poll() call if the
// window was resized; for a fixed-size window it never changes.
uint32_t* leap_pixels(LeapWindow* win);

// Current framebuffer dimensions. May change across leap_poll() if the
// window is resizable and was resized by the user.
int leap_width(LeapWindow* win);
int leap_height(LeapWindow* win);

// Push the current contents of the pixel buffer to the screen.
void leap_present(LeapWindow* win);

// True if the given key is currently held down. Use LEAP_KEY_* constants
// for special keys, or plain ASCII ('A'-'Z', '0'-'9', etc) for others.
// Letters are reported uppercase regardless of shift state.
bool leap_key_down(LeapWindow* win, int key);

// Mouse position in pixel coordinates (may be outside [0,width)x[0,height)
// if the cursor is outside the window), and button state.
// button: 0 = left, 1 = right, 2 = middle.
void leap_mouse_pos(LeapWindow* win, int* x, int* y);
bool leap_mouse_down(LeapWindow* win, int button);

// Sleep for the given number of milliseconds. Convenience helper so you
// don't need a separate platform sleep call for simple frame pacing.
void leap_sleep_ms(int ms);

// Returns seconds elapsed since leap_create() was first called in this
// process, as a monotonic clock. Useful for animation timing.
double leap_time(void);

// --- Delta time -------------------------------------------------------
//
// Call leap_delta_update() once per loop iteration (e.g. right at the top
// of your while(leap_poll(win)) loop). It measures how much time passed
// since the previous call and stores it, so everything below can use it.
//
// After calling it, read leap_deltasecond -- the elapsed time in seconds
// since the last frame -- and multiply your per-frame increments by it so
// motion speed no longer depends on framerate:
//
//   while (leap_poll(win)) {
//       leap_delta_update();
//       angleX += 1.2 * leap_deltasecond; // radians/sec, not radians/frame
//       ...
//   }
//
// leap_deltasecond is 0.0 until the second call to leap_delta_update()
// (there's no "previous frame" on the very first one).
extern double leap_deltasecond;
void leap_delta_update(void);

// "Do this in `ms` milliseconds or less": returns true once at least `ms`
// milliseconds have passed since this call last returned true (starting
// from program start), false otherwise. Meant to gate work inside a loop
// that may run faster than you want a particular thing to happen, e.g.:
//
//   while (leap_poll(win)) {
//       if (leap_delta_time(16)) { // at most ~60 times/sec
//           updatePhysics();
//       }
//       renderObject(win, ...); // still rendered every loop iteration
//   }
//
// Each *call site* (file + line) gets its own independent timer, so you
// can gate several different things at different rates without them
// interfering with each other. Implemented as a macro around
// leap__delta_time_impl(); don't call the impl function directly.
#define leap_delta_time(ms) leap__delta_time_impl(__FILE__, __LINE__, (ms))
bool leap__delta_time_impl(const char* file, int line, int ms);

// "Do this `fps` times a second": same as leap_delta_time(), just
// expressed as a rate instead of an interval -- leap_delta_fps(60) is
// exactly leap_delta_time(16) (1000/60, rounded down). Convenience for
// when thinking in "times per second" reads more naturally than
// "milliseconds between calls".
#define leap_delta_fps(fps) leap__delta_time_impl(__FILE__, __LINE__, 1000 / (fps))

// Blocks until it's time for the next frame at the given target `fps`,
// then returns -- an efficient alternative to spinning a while(leap_poll())
// loop with `if (!leap_delta_fps(60)) continue;`, which busy-spins the CPU
// at 100% on one core while it waits.
//
// Internally this sleeps in coarse ~1ms chunks (yielding to the OS, so the
// core is free for other work) until it's close to the deadline, then spins
// tightly for the last ~1-2ms -- OS sleep calls are only accurate to about
// that granularity, so a plain sleep-until-deadline call would frequently
// overshoot and miss frames; the short final spin makes up the difference
// without wasting CPU for the whole wait like a pure busy-loop would.
//
// Has its own independent timer per call site (same as leap_delta_time()),
// so call it once per frame at a fixed spot in your loop:
//
//   while (leap_poll(win)) {
//       leap_frame_wait(60); // blocks until ~1/60th sec has passed
//       leap_delta_update();
//       ... render frame ...
//   }
//
// Fires immediately (no wait) on its first call, same as leap_delta_time().
#define leap_frame_wait(fps) leap__frame_wait_impl(__FILE__, __LINE__, (fps))
void leap__frame_wait_impl(const char* file, int line, int fps);

// If true, the window will be resizable by the user (default: false).
// Must be called before leap_create().
void leap_set_resizable(bool resizable);

// leap_set_layered - window transparency

// If true, the window is created borderless and per-pixel-alpha composited
// with the desktop: pixels with alpha < 255 show whatever is behind the
// window, like old WinAmp/WMP skins. There is no titlebar and no close
// button drawn anywhere. Must be called before leap_create().
//
// Supported on Windows, macOS, and Linux/X11 (the last requires a running
// compositing manager -- picom, KWin, Mutter, etc -- or the window will
// just look opaque; there's no way for the library to detect this ahead of
// time, so treat X11 layered windows as "transparent if the user's desktop
// supports it, opaque fallback otherwise"). On Android this is a no-op and
// the window is created normally.
//
// Pixel format is 0xAARRGGBB straight (non-premultiplied) alpha on macOS
// and Linux, same as every other pixel you write with this library --
// nothing platform-specific to do there. IMPORTANT EXCEPTION: on Windows
// this mode specifically requires premultiplied alpha -- multiply your R,
// G, B by A/255 before writing each pixel there, or translucent areas will
// look wrong (too bright/fringed). Fully opaque (A=255) and fully
// transparent (A=0) pixels don't need premultiplying on Windows either,
// since the math is a no-op at those extremes.
//
// Dragging the window: Windows wires up left-click-drag anywhere to move
// the window (like dragging by a titlebar). macOS gets the same behavior
// for free from AppKit (setMovableByWindowBackground). X11 does not
// currently wire this up -- use leap_move_by() yourself (e.g. bound to a
// key combo) if you need to reposition a layered X11 window.
//
// Closing: on Windows and macOS the window still has a taskbar/Dock entry,
// and closing it from there fires the normal close path even with no
// visible titlebar, same as any other window. X11 layered windows
// are created override_redirect (unmanaged by the window manager), so there
// is no WM_DELETE_WINDOW and no taskbar close: close them from your own code
// (e.g. exit your loop on Escape) or by calling leap_destroy().
void leap_set_layered(bool layered);

// If true, a layered window (see leap_set_layered()) also ignores the mouse:
// clicks pass straight through it to whatever is behind it. This is the
// classic "desktop overlay / HUD" behaviour, but it means the window can
// never be clicked or dragged, and leap_mouse_down()/leap_mouse_pos() stop
// updating. Default is false, so layered windows can be dragged by their
// background like any other borderless window. Must be called before
// leap_create(). Windows only -- on every other platform this is a no-op
// (Linux/X11 layered windows are already input-transparent in the usual
// compositing setups, and iOS/Android/3DS have no such concept).
void leap_set_click_through(bool click_through);

// Move the window by (dx, dy) pixels from its current position -- positive
// dx moves right, positive dy moves down (same convention as the pixel
// buffer's coordinate system). Mainly useful for layered windows (see
// leap_set_layered()) that don't have another way to be repositioned: on
// Windows, click-through (WS_EX_TRANSPARENT) layered windows can't be
// dragged with the mouse at all, so the caller is expected to wire this up
// to a key combo (e.g. Ctrl+Shift+Arrow) in its own loop; on X11 nothing
// wires up drag-to-move for layered windows either, so this is the only way
// to reposition one there too. macOS layered windows already support
// dragging out of the box, but leap_move_by() still works there if you want
// programmatic control instead. Implemented (non-no-op) on Windows, macOS,
// and Linux/X11; a no-op on Android, which has no concept of a
// user-positioned app window.
void leap_move_by(LeapWindow* win, int dx, int dy);

// Change the window's titlebar text after creation. No-op in layered mode
// (there is no titlebar to update).
void leap_set_title(LeapWindow* win, const char* title);

// Set the window/taskbar icon from raw RGBA8 pixel data (row-major,
// top-left origin, 4 bytes per pixel: R,G,B,A -- NOT the same byte order
// as the 0xAARRGGBB framebuffer). width/height are typically small
// (16x16, 32x32, 48x48...); most platforms will scale as needed.
//
// This takes decoded pixels instead of a PNG/ICO/etc file so the library
// doesn't need an image decoder built in. To embed an icon in your source,
// decode it once at build time (e.g. with a small script or `stb_image`)
// and bake the resulting RGBA bytes into a `static const unsigned char[]`
// array, or decode a base64-embedded PNG at startup with your own/a
// third-party decoder and pass the resulting pixels here. Can be called
// before or after leap_create(); if called before, it's applied to every
// window created afterward until changed again.
void leap_set_icon(LeapWindow* win, int width, int height, const unsigned char* rgba);

// If true, draws a small blocky "FPS: xx / xx" readout in the top-left
// corner of the framebuffer every leap_present() call (default: false).
//
// The first number is the measured current FPS (updated once per second);
// the second is the target set with leap_set_target_fps(), or omitted if
// no target has been set. Can be toggled at any time, before or after
// leap_create(). The overlay is drawn directly into the pixel buffer as
// part of leap_present().
void leap_set_show_fps(bool show);

// Sets the target FPS shown alongside the current FPS when the overlay
// is enabled (e.g. leap_set_target_fps(60.0)). purely cosmetic -- this
// does NOT throttle or cap your loop; it's just a number to compare
// against. Pass 0 to stop showing a target (default: 0, i.e. unset).
void leap_set_target_fps(double target);

// --- Stereoscopic 3D (Nintendo 3DS) -------------------------------------

// How far up the 3D slider is: 0.0 = off, 1.0 = all the way up. Always 0.0
// on every other platform, so code that checks it simply stays flat there.
float leap_3d_slider(void);

// 3D needs two pictures. This picks which one leap_pixels() returns. Draw
// both eyes on every frame you want in 3D, and only draw the right eye when
// the slider is above 0:
//
//   float slider = leap_3d_slider();
//   leap_set_eye(win, LEAP_EYE_LEFT);
//   drawScene(leap_pixels(win), -halfSeparation * slider);
//   if (slider > 0.0f) {
//       leap_set_eye(win, LEAP_EYE_RIGHT);
//       drawScene(leap_pixels(win), +halfSeparation * slider);
//   }
//   leap_present(win);
//
// leap_present() shows the pair in 3D if the right eye was selected since the
// previous present (otherwise both eyes get the left picture), then goes back
// to the left eye. Elsewhere than the 3DS there is only one picture and
// leap_set_eye() does nothing.
enum { LEAP_EYE_LEFT = 0, LEAP_EYE_RIGHT = 1 };
void leap_set_eye(LeapWindow* win, int eye);

// Optional speed-up, only used on the 3DS. Promises that everything outside
// this rectangle of the current eye's picture is plain background (the same
// background as earlier frames), so leap_present() can copy less to the
// screen. Lasts until the next present; without it the whole picture is copied.
void leap_set_content_rect(LeapWindow* win, int x, int y, int w, int h);

// --- Android ------------------------------------------------------------
//
// These only exist on Android (guarded by __ANDROID__), same as this
// header's platform-specific behavior differences are documented inline
// rather than exposed as separate functions on every platform.
#ifdef __ANDROID__
#include <android_native_app_glue.h>

// You must set this to the struct android_app* your entry point received
// *before* calling leap_create() -- leap_create() has no other way to
// reach it, since its signature is shared with every other platform and
// can't take an Android-specific parameter. Typical usage in your
// android_main(struct android_app* app):
//
//   void android_main(struct android_app* app) {
//       leap_android_app = app;
//       LeapWindow* win = leap_create(0, 0, NULL); // size/title ignored on Android
//       while (leap_poll(win)) { ... }
//       leap_destroy(win);
//   }
extern struct android_app* leap_android_app;

// True while the app is paused/backgrounded. leap_present() already
// no-ops during this automatically; use this if you want to also skip
// CPU-heavy work between leap_poll() and leap_present() while paused.
bool leap_android_is_paused(void);

// Enter Picture-in-Picture mode: shrinks the activity down to a small
// floating overlay window that stays on screen over other apps. Requires
// API 26 (Android 8.0) or later and the activity to be configured for PIP
// (see the project skeleton -- android:supportsPictureInPicture="true" and
// android:resizeableActivity="true" on the <activity> manifest entry).
// Returns false if PIP isn't supported (API too low, feature missing, or
// the activity rejected entering it).
//
// The system draws its own overlay controls on the PIP window -- an
// expand-back-to-fullscreen tap target and a close ("X") button -- with no
// extra work on your end; this call does not add any custom actions of its
// own, just requests the transition. leap_poll() keeps returning true while
// in PIP (it isn't treated as a pause), so keep rendering; the system
// scales your presented frame down to fit the small overlay window itself.
bool leap_android_enter_pip(void);

// Post a short toast notification (the small popup text bubble that
// appears near the bottom of the screen for a couple seconds, standard
// Android UI for "something happened" style messages). Safe to call from
// any thread -- internally this hops onto the UI thread, since Android
// requires Toast.show() to be called there. Fire-and-forget: returns
// immediately without waiting for the toast to actually display or finish.
void leap_android_toast(const char* text);
#endif

#ifdef __cplusplus
}
#endif

#endif // LEAP_H

// ============================================================================
// IMPLEMENTATION
// ============================================================================

#ifdef LEAP_IMPLEMENTATION

#include <string.h>
#include <stdlib.h>
#include <stdio.h> // for snprintf, used by the FPS overlay text formatting

static bool leap__resizable = false;
void leap_set_resizable(bool resizable) { leap__resizable = resizable; }

// Only the 3DS has a stereoscopic screen; its real versions are further down.
#if !defined(__3DS__) && !defined(_3DS)
float leap_3d_slider(void) { return 0.0f; }
void leap_set_eye(LeapWindow* win, int eye) { (void)win; (void)eye; }
void leap_set_content_rect(LeapWindow* win, int x, int y, int w, int h) {
    (void)win; (void)x; (void)y; (void)w; (void)h;
}
#endif

// ---------------------------------------------------------------------------
// Shared input state layout (used by all backends)
// ---------------------------------------------------------------------------
#define LEAP__MAX_KEYS LEAP_KEY_COUNT

typedef struct {
    bool keys[LEAP__MAX_KEYS];
    bool mouse_buttons[3];
    int mouse_x, mouse_y;
} LeapInputState;

// Forget every key and mouse button that is currently held. Called when the
// window loses focus: the release events for whatever was down at that moment
// are delivered to whichever window gained focus instead of to us, so without
// this the key would read as pressed forever (the "stuck key" bug). The mouse
// position is deliberately left alone -- it's the last known position and
// nothing depends on it being zeroed.
static void leap__input_clear_held(LeapInputState* input) {
    if (!input) return;
    memset(input->keys, 0, sizeof(input->keys));
    memset(input->mouse_buttons, 0, sizeof(input->mouse_buttons));
}

// ---------------------------------------------------------------------------
// FPS overlay: tiny blocky bitmap font + frame timing, shared by all
// backends. Drawn straight into the pixel buffer at the end of
// leap_present(), so no platform-specific text rendering is needed.
// ---------------------------------------------------------------------------
static bool leap__show_fps = false;
static double leap__target_fps = 0.0;

void leap_set_show_fps(bool show) { leap__show_fps = show; }
void leap_set_target_fps(double target) { leap__target_fps = target; }

// Per-window FPS counting state, tracked separately from LeapWindow so it
// doesn't need to be threaded through every backend's struct definition.
// Keyed by pointer identity of the LeapWindow; a handful of windows at most
// in any realistic program, so linear lookup is fine.
#define LEAP__MAX_FPS_TRACKERS 16
typedef struct {
    void* win;
    double windowStart;   // leap_time() at the start of the current 1-second window
    int windowFrames;     // frames presented so far in the current window
    double currentFps;    // last completed window's measured FPS
    bool haveTime;
} LEAP__FpsTracker;
static LEAP__FpsTracker leap__fps_trackers[LEAP__MAX_FPS_TRACKERS];
static int leap__fps_tracker_count = 0;

static LEAP__FpsTracker* leap__get_fps_tracker(void* win) {
    for (int i = 0; i < leap__fps_tracker_count; i++)
        if (leap__fps_trackers[i].win == win) return &leap__fps_trackers[i];
    if (leap__fps_tracker_count < LEAP__MAX_FPS_TRACKERS) {
        LEAP__FpsTracker* t = &leap__fps_trackers[leap__fps_tracker_count++];
        t->win = win;
        t->windowStart = 0.0;
        t->windowFrames = 0;
        t->currentFps = 0.0;
        t->haveTime = false;
        return t;
    }
    return NULL; // more than LEAP__MAX_FPS_TRACKERS live windows; overlay just won't update for the overflow
}

// Called once per leap_present(). now comes from leap_time(), which every
// backend already provides, so this needs no platform-specific clock.
static void leap__fps_tick(void* win, double now) {
    LEAP__FpsTracker* t = leap__get_fps_tracker(win);
    if (!t) return;
    if (!t->haveTime) {
        t->windowStart = now;
        t->haveTime = true;
    }
    t->windowFrames++;
    double elapsed = now - t->windowStart;
    if (elapsed >= 1.0) {
        t->currentFps = t->windowFrames / elapsed;
        t->windowFrames = 0;
        t->windowStart = now;
    }
}

// ---------------------------------------------------------------------------
// Delta time: leap_delta_update()/leap_deltasecond, and the leap_delta_time()/
// leap_delta_fps() rate-gating helpers. Both build on leap_time(), so like
// leap_time() they only give meaningful values after leap_create() has run.
// ---------------------------------------------------------------------------
double leap_deltasecond = 0.0;
static double leap__delta_last = -1.0; // leap_time() at the previous leap_delta_update() call; -1 = never called yet

void leap_delta_update(void) {
    double now = leap_time();
    if (leap__delta_last < 0.0) {
        // First call: no previous frame to diff against yet.
        leap_deltasecond = 0.0;
    } else {
        leap_deltasecond = now - leap__delta_last;
    }
    leap__delta_last = now;
}

// One independent gate timer per call site (file+line), so leap_delta_time()
// and leap_delta_fps() calls at different places in your code don't share
// state. A handful of call sites in any realistic program, so linear lookup
// is fine -- same tradeoff as the FPS tracker table above.
#define LEAP__MAX_DELTA_TIMERS 32
typedef struct {
    const char* file;
    int line;
    double lastFire;  // leap_time() the last time this call site returned true
    bool haveFired;
} LEAP__DeltaTimer;
static LEAP__DeltaTimer leap__delta_timers[LEAP__MAX_DELTA_TIMERS];
static int leap__delta_timer_count = 0;

static LEAP__DeltaTimer* leap__get_delta_timer(const char* file, int line) {
    for (int i = 0; i < leap__delta_timer_count; i++)
        if (leap__delta_timers[i].line == line && leap__delta_timers[i].file == file)
            return &leap__delta_timers[i];
    if (leap__delta_timer_count < LEAP__MAX_DELTA_TIMERS) {
        LEAP__DeltaTimer* t = &leap__delta_timers[leap__delta_timer_count++];
        t->file = file;
        t->line = line;
        t->lastFire = 0.0;
        t->haveFired = false;
        return t;
    }
    return NULL; // more than LEAP__MAX_DELTA_TIMERS call sites; extras always return true
}

bool leap__delta_time_impl(const char* file, int line, int ms) {
    double now = leap_time();
    LEAP__DeltaTimer* t = leap__get_delta_timer(file, line);
    if (!t) return true; // table full -- fail open rather than silently never firing

    if (!t->haveFired) {
        t->lastFire = now;
        t->haveFired = true;
        return true; // fire immediately on first call, like the FPS tracker's first window
    }
    if ((now - t->lastFire) * 1000.0 >= (double)ms) {
        t->lastFire = now;
        return true;
    }
    return false;
}

// Coarse sleep granularity to leave slack for: sleep can wake up late (OS
// scheduler quantum, typically ~1ms on Linux/macOS and can be worse on
// Windows), so we stop coarse-sleeping this many ms before the deadline and
// spin-wait the remainder instead of risking an overshoot into the next frame.
#define LEAP__FRAME_WAIT_SPIN_MARGIN_MS 2.0

void leap__frame_wait_impl(const char* file, int line, int fps) {
    double frameSeconds = 1.0 / (double)fps;
    LEAP__DeltaTimer* t = leap__get_delta_timer(file, line);
    if (!t) return; // table full -- fail open (no wait) rather than block forever

    double now = leap_time();
    if (!t->haveFired) {
        // First call: nothing to pace against yet, so don't wait.
        t->lastFire = now;
        t->haveFired = true;
        return;
    }

    double deadline = t->lastFire + frameSeconds;

    // If the deadline is more than one whole frame in the past, the program
    // stalled (a hitch, a debugger break, the OS suspending us). Catching up
    // would mean running a burst of frames back to back with no wait at all,
    // so resync the schedule to now instead -- the delay is simply dropped.
    if (now - deadline > frameSeconds) {
        t->lastFire = now;
        return;
    }

    // Coarse phase: sleep 1ms at a time (yielding to the OS, so this core is
    // free for other work) while there's more than the spin margin left.
    for (;;) {
        now = leap_time();
        double remainingMs = (deadline - now) * 1000.0;
        if (remainingMs <= LEAP__FRAME_WAIT_SPIN_MARGIN_MS) break;
        leap_sleep_ms(1);
    }

    // Spin phase: busy-wait the last couple ms, since a sleep call here
    // could easily overshoot past the deadline instead of landing on it.
    while (leap_time() < deadline) {
        // intentionally empty
    }

    // Set the next deadline relative to *this* deadline, not to "now" --
    // this way a frame that runs slightly long doesn't push every future
    // frame later too; we stay locked to the original schedule rather than
    // drifting.
    t->lastFire = deadline;
}

// 3x5 blocky glyphs, one bit per pixel, MSB-first per row (bits 4..0 used).
// Covers just what the overlay needs: digits, "FPS", "/", ":", space.
static const unsigned char leap__font3x5[][5] = {
    /* '0' */ {0x7,0x5,0x5,0x5,0x7},
    /* '1' */ {0x2,0x6,0x2,0x2,0x7},
    /* '2' */ {0x7,0x1,0x7,0x4,0x7},
    /* '3' */ {0x7,0x1,0x7,0x1,0x7},
    /* '4' */ {0x5,0x5,0x7,0x1,0x1},
    /* '5' */ {0x7,0x4,0x7,0x1,0x7},
    /* '6' */ {0x7,0x4,0x7,0x5,0x7},
    /* '7' */ {0x7,0x1,0x1,0x1,0x1},
    /* '8' */ {0x7,0x5,0x7,0x5,0x7},
    /* '9' */ {0x7,0x5,0x7,0x1,0x7},
    /* 'F' */ {0x7,0x4,0x7,0x4,0x4},
    /* 'P' */ {0x7,0x5,0x7,0x4,0x4},
    /* 'S' */ {0x7,0x4,0x7,0x1,0x7},
    /* '/' */ {0x1,0x1,0x2,0x4,0x4},
    /* ':' */ {0x0,0x2,0x0,0x2,0x0},
    /* ' ' */ {0x0,0x0,0x0,0x0,0x0},
};

static int leap__font_index(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    switch (c) {
        case 'F': return 10;
        case 'P': return 11;
        case 'S': return 12;
        case '/': return 13;
        case ':': return 14;
        default:  return 15; // space / unknown
    }
}

// Returns true if glyph `c`'s 3x5 bitmap has an opaque cell at (col,row).
static bool leap__glyph_cell(char c, int col, int row) {
    int idx = leap__font_index(c);
    unsigned char bits = leap__font3x5[idx][row];
    return (bits & (1 << (2 - col))) != 0;
}

// Draws one glyph at (x,y) top-left, 3x5 pixels scaled by `scale`, as
// solid black fill with a 1-pixel-equivalent white outline all the way
// around (checked against the glyph's own neighboring cells, not just
// offset diagonally) for legibility over any background. Bounds-checked
// against bufW/bufH so it never writes out of the pixel buffer.
//
// Two full passes are used deliberately: first every outline pixel for
// the glyph, then every fill pixel, so fill from one part of the glyph
// can never be overwritten by outline from another part (that ordering
// bug is what caused the shattered/garbled look in an earlier version).
static void leap__draw_glyph(uint32_t* px, int bufW, int bufH, int x, int y, char c, int scale) {
    // Pass 1: white outline. For every lit cell, stamp a scale-sized
    // white block at each of its 4-neighbors (and itself) that is NOT
    // itself lit -- this traces the silhouette without touching interior
    // fill pixels, which pass 2 will draw solid black over anyway.
    static const int dx[5] = {0, -1, 1, 0, 0};
    static const int dy[5] = {0, 0, 0, -1, 1};
    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 3; col++) {
            if (!leap__glyph_cell(c, col, row)) continue;
            for (int n = 0; n < 5; n++) {
                int nc = col + dx[n], nr = row + dy[n];
                bool neighborLit = (nc >= 0 && nc < 3 && nr >= 0 && nr < 5) && leap__glyph_cell(c, nc, nr);
                if (neighborLit) continue; // interior, pass 2 covers it
                int ox = x + nc * scale, oy = y + nr * scale;
                for (int sy = 0; sy < scale; sy++) {
                    for (int sx = 0; sx < scale; sx++) {
                        int px_o = ox + sx, py_o = oy + sy;
                        if (px_o >= 0 && px_o < bufW && py_o >= 0 && py_o < bufH)
                            px[py_o * bufW + px_o] = 0xFFFFFFFF; // white outline
                    }
                }
            }
        }
    }
    // Pass 2: solid black fill, drawn on top of the outline everywhere
    // the glyph itself is actually lit.
    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 3; col++) {
            if (!leap__glyph_cell(c, col, row)) continue;
            int ox = x + col * scale, oy = y + row * scale;
            for (int sy = 0; sy < scale; sy++) {
                for (int sx = 0; sx < scale; sx++) {
                    int px_f = ox + sx, py_f = oy + sy;
                    if (px_f >= 0 && px_f < bufW && py_f >= 0 && py_f < bufH)
                        px[py_f * bufW + px_f] = 0xFF000000; // black fill
                }
            }
        }
    }
}

static void leap__draw_text(uint32_t* px, int bufW, int bufH, int x, int y, const char* s, int scale) {
    // Glyph is 3 cells wide; outline can extend 1 cell further left/right,
    // so leave a 2-cell gap between glyph origins beyond the glyph width
    // itself to keep neighboring outlines from touching.
    int advance = (3 * scale) + (2 * scale);
    int cx = x + scale; // leading margin so the first glyph's left outline isn't clipped
    for (const char* c = s; *c; c++) {
        leap__draw_glyph(px, bufW, bufH, cx, y + scale, *c, scale);
        cx += advance;
    }
}

// Formats "FPS: <cur>" or "FPS: <cur>/<target>" into buf (digits only,
// no float/snprintf dependency beyond what's already pulled in).
static void leap__format_fps(char* buf, size_t bufSize, double curFps, double targetFps) {
    int cur = (int)(curFps + 0.5);
    if (targetFps > 0.0) {
        int target = (int)(targetFps + 0.5);
        snprintf(buf, bufSize, "FPS:%d/%d", cur, target);
    } else {
        snprintf(buf, bufSize, "FPS:%d", cur);
    }
}

// Draws the overlay, if enabled, without counting a frame. Separate from
// leap__fps_overlay() so the 3DS can stamp it on the second eye too.
static void leap__fps_draw(void* win, uint32_t* pixels, int w, int h) {
    if (!pixels || !leap__show_fps) return;
    LEAP__FpsTracker* t = leap__get_fps_tracker(win);
    double curFps = t ? t->currentFps : 0.0;
    char buf[32];
    leap__format_fps(buf, sizeof(buf), curFps, leap__target_fps);
    leap__draw_text(pixels, w, h, 4, 4, buf, 2);
}

// Call from each backend's leap_present(), after the caller's pixels are
// already in the buffer (win/pixels/w/h/now), to tick the counter and
// draw the overlay if enabled.
static void leap__fps_overlay(void* win, uint32_t* pixels, int w, int h, double now) {
    if (!pixels) return;
    leap__fps_tick(win, now);
    leap__fps_draw(win, pixels, w, h);
}

// Converts straight-alpha 0xAARRGGBB pixels to premultiplied alpha, into a
// separate destination buffer (the caller's own pixels are never modified).
// Used by the macOS and X11 layered paths, which both composite premultiplied
// data; Windows layered mode instead asks the caller to premultiply.
static inline void leap__premultiply(const uint32_t* src, uint32_t* dst, size_t count) {
    for (size_t i = 0; i < count; i++) {
        uint32_t p = src[i];
        uint32_t a = p >> 24;
        if (a == 255) { dst[i] = p; continue; }
        if (a == 0)   { dst[i] = 0; continue; }
        uint32_t r = (((p >> 16) & 0xFF) * a + 127) / 255;
        uint32_t g = (((p >> 8)  & 0xFF) * a + 127) / 255;
        uint32_t b = ((p         & 0xFF) * a + 127) / 255;
        dst[i] = (a << 24) | (r << 16) | (g << 8) | b;
    }
}

// ============================================================================
// WINDOWS (Win32 + GDI)
// ============================================================================
#if defined(_WIN32)

#include <windows.h>
#include <windowsx.h> // for GET_X_LPARAM / GET_Y_LPARAM

struct LeapWindow {
    HWND hwnd;
    HDC memDC;
    HBITMAP bitmap;
    HBITMAP oldBitmap;
    uint32_t* pixels;
    int width, height;
    bool shouldClose;
    bool layered;
    LeapInputState input;
};

static bool leap__layered = false;
void leap_set_layered(bool layered) { leap__layered = layered; }

static bool leap__click_through = false;
void leap_set_click_through(bool click_through) { leap__click_through = click_through; }

static LARGE_INTEGER leap__perf_start;
static LARGE_INTEGER leap__perf_freq;
static bool leap__timer_init = false;

static int leap__vk_to_leapkey(int vk) {
    switch (vk) {
        case VK_ESCAPE: return LEAP_KEY_ESCAPE;
        case VK_UP:     return LEAP_KEY_UP;
        case VK_DOWN:   return LEAP_KEY_DOWN;
        case VK_LEFT:   return LEAP_KEY_LEFT;
        case VK_RIGHT:  return LEAP_KEY_RIGHT;
        case VK_SPACE:  return LEAP_KEY_SPACE;
        case VK_RETURN: return LEAP_KEY_ENTER;
        case VK_CONTROL: return LEAP_KEY_CTRL;
        case VK_SHIFT:   return LEAP_KEY_SHIFT;
        default:
            if (vk >= 'A' && vk <= 'Z') return vk;
            if (vk >= '0' && vk <= '9') return vk;
            return -1;
    }
}

static LRESULT CALLBACK leap__wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    LeapWindow* win = (LeapWindow*)GetWindowLongPtrA(hwnd, GWLP_USERDATA);

    switch (msg) {
        case WM_CLOSE:
            if (win) win->shouldClose = true;
            return 0;
        case WM_KEYDOWN:
        case WM_KEYUP: {
            if (win) {
                int k = leap__vk_to_leapkey((int)wp);
                if (k >= 0 && k < LEAP__MAX_KEYS) win->input.keys[k] = (msg == WM_KEYDOWN);
            }
            return 0;
        }
        case WM_KILLFOCUS:
            // Focus went to another window: the key-up for anything held
            // right now lands somewhere else, so clear our state instead of
            // leaving those keys stuck down.
            if (win) leap__input_clear_held(&win->input);
            return 0;
        case WM_LBUTTONDOWN:
            if (win) win->input.mouse_buttons[0] = true;
            // In layered mode there's no titlebar, so treat any left-click
            // drag as moving the window -- this is what the old skinned
            // WinAmp/WMP windows did too. Releasing DefWindowProc into
            // HTCAPTION-style dragging via WM_NCLBUTTONDOWN is the standard
            // trick: tell Windows "pretend this click was on the caption".
            if (win && win->layered) {
                ReleaseCapture();
                SendMessageA(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
                win->input.mouse_buttons[0] = false; // drag consumed the click
            }
            return 0;
        case WM_LBUTTONUP:   if (win) win->input.mouse_buttons[0] = false; return 0;
        case WM_RBUTTONDOWN: if (win) win->input.mouse_buttons[1] = true; return 0;
        case WM_RBUTTONUP:   if (win) win->input.mouse_buttons[1] = false; return 0;
        case WM_MBUTTONDOWN: if (win) win->input.mouse_buttons[2] = true; return 0;
        case WM_MBUTTONUP:   if (win) win->input.mouse_buttons[2] = false; return 0;
        case WM_MOUSEMOVE:
            if (win) {
                win->input.mouse_x = GET_X_LPARAM(lp);
                win->input.mouse_y = GET_Y_LPARAM(lp);
            }
            return 0;
        case WM_DESTROY:
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static void leap__resize_buffer(LeapWindow* win, int w, int h) {
    if (win->bitmap) {
        SelectObject(win->memDC, win->oldBitmap);
        DeleteObject(win->bitmap);
    }
	BITMAPV5HEADER bi;
	memset(&bi, 0, sizeof(bi));
	bi.bV5Size = sizeof(BITMAPV5HEADER);
	bi.bV5Width = w;
	bi.bV5Height = -h; // top-down
	bi.bV5Planes = 1;
	bi.bV5BitCount = 32;
	bi.bV5Compression = BI_BITFIELDS;
	bi.bV5RedMask   = 0x00FF0000;
	bi.bV5GreenMask = 0x0000FF00;
	bi.bV5BlueMask  = 0x000000FF;
	bi.bV5AlphaMask = 0xFF000000;

	void* bits = NULL;
	win->bitmap = CreateDIBSection(win->memDC, (BITMAPINFO*)&bi, DIB_RGB_COLORS, &bits, NULL, 0);
    win->oldBitmap = (HBITMAP)SelectObject(win->memDC, win->bitmap);
    win->pixels = (uint32_t*)bits;
    win->width = w;
    win->height = h;
}

LeapWindow* leap_create(int width, int height, const char* title) {
    if (!leap__timer_init) {
        QueryPerformanceFrequency(&leap__perf_freq);
        QueryPerformanceCounter(&leap__perf_start);
        leap__timer_init = true;
    }

    static bool classRegistered = false;
    const char* className = "LeapWindowClass";
    if (!classRegistered) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = leap__wndproc;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.lpszClassName = className;
        wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
        RegisterClassA(&wc);
        classRegistered = true;
    }

    DWORD style, exStyle = 0;
    if (leap__layered) {
        // No frame, no titlebar visible -- but WS_SYSMENU keeps the hidden
        // system menu alive, so Alt+Space still opens it (Move/Size/Close)
        // even with no titlebar to click for it. That's how you reposition
        // a click-through window: Alt+Space, M, arrow keys, Enter.
        // WS_EX_TOPMOST keeps the window above all non-topmost windows at
        // all times -- this is purely a z-order flag and does not request
        // or hold keyboard focus on its own.
        //
        // WS_EX_TRANSPARENT is NOT set by default: it makes Windows route
        // all mouse input to whatever is underneath, which would make the
        // window impossible to click or drag and would stop
        // leap_mouse_down()/leap_mouse_pos() from ever updating. Ask for it
        // explicitly with leap_set_click_through(true) if that's what you
        // want (e.g. a desktop HUD that must never catch the mouse).
        style = WS_POPUP | WS_SYSMENU;
        exStyle = WS_EX_LAYERED | WS_EX_TOPMOST;
        if (leap__click_through) exStyle |= WS_EX_TRANSPARENT;
    } else {
        style = leap__resizable
            ? (WS_OVERLAPPEDWINDOW)
            : (WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX);
    }

    RECT rect = {0, 0, width, height};
    AdjustWindowRectEx(&rect, style, FALSE, exStyle);

    HWND hwnd = CreateWindowExA(exStyle, className, title, style,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top,
        NULL, NULL, GetModuleHandleA(NULL), NULL);

    if (!hwnd) return NULL;

    LeapWindow* win = (LeapWindow*)calloc(1, sizeof(LeapWindow));
    win->hwnd = hwnd;
    win->memDC = CreateCompatibleDC(NULL);
    win->shouldClose = false;
    win->layered = leap__layered;
    leap__resize_buffer(win, width, height);

    SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)win);
    // SW_SHOWNOACTIVATE for layered windows: shows (and, combined with
    // WS_EX_TOPMOST above, keeps it on top of) the window without giving
    // it keyboard focus or activating it -- whatever the user was
    // previously focused on stays focused. Non-layered windows keep the
    // normal SW_SHOW behavior, which does activate/focus as usual.
    ShowWindow(hwnd, win->layered ? SW_SHOWNOACTIVATE : SW_SHOW);
    UpdateWindow(hwnd);

    return win;
}

void leap_destroy(LeapWindow* win) {
    if (!win) return;
    if (win->bitmap) {
        SelectObject(win->memDC, win->oldBitmap);
        DeleteObject(win->bitmap);
    }
    DeleteDC(win->memDC);
    DestroyWindow(win->hwnd);
    free(win);
}

bool leap_poll(LeapWindow* win) {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    RECT rect;
    GetClientRect(win->hwnd, &rect);
    int w = rect.right - rect.left;
    int h = rect.bottom - rect.top;
    if (leap__resizable && w > 0 && h > 0 && (w != win->width || h != win->height)) {
        leap__resize_buffer(win, w, h);
    }

    return !win->shouldClose;
}

uint32_t* leap_pixels(LeapWindow* win) { return win->pixels; }
int leap_width(LeapWindow* win) { return win->width; }
int leap_height(LeapWindow* win) { return win->height; }

void leap_present(LeapWindow* win) {
    leap__fps_overlay(win, win->pixels, win->width, win->height, leap_time());
    if (win->layered) {
        // Per-pixel alpha blend against the desktop/other windows, same
        // mechanism classic WinAmp/WMP skins used.
        SIZE size = { win->width, win->height };
        POINT srcPos = { 0, 0 };
        POINT dstPos;
        RECT windowRect;
        GetWindowRect(win->hwnd, &windowRect);
        dstPos.x = windowRect.left;
        dstPos.y = windowRect.top;

        BLENDFUNCTION blend = {0};
        blend.BlendOp = AC_SRC_OVER;
        blend.SourceConstantAlpha = 255; // per-pixel alpha only, no extra dim
        blend.AlphaFormat = AC_SRC_ALPHA;

        UpdateLayeredWindow(win->hwnd, NULL, &dstPos, &size, win->memDC,
            &srcPos, 0, &blend, ULW_ALPHA);
    } else {
        HDC hdc = GetDC(win->hwnd);
        BitBlt(hdc, 0, 0, win->width, win->height, win->memDC, 0, 0, SRCCOPY);
        ReleaseDC(win->hwnd, hdc);
    }
}

void leap_move_by(LeapWindow* win, int dx, int dy) {
    if (!win) return;
    // GetWindowRect() is in screen coordinates already, so the deltas apply
    // directly. SWP_NOSIZE/NOZORDER/NOACTIVATE keep the size, the stacking
    // order and the focus exactly as they were -- this only moves the window.
    RECT r;
    if (!GetWindowRect(win->hwnd, &r)) return;
    SetWindowPos(win->hwnd, NULL, r.left + dx, r.top + dy, 0, 0,
        SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void leap_set_title(LeapWindow* win, const char* title) {
    if (win->layered) return; // no titlebar to update in this mode
    SetWindowTextA(win->hwnd, title);
}

// Builds an HICON from top-left-origin RGBA8 pixels. Windows icon DIBs are
// stored bottom-up and want premultiplied, byte-order BGRA, so we convert
// as we copy rather than requiring the caller to know any of that.
static HICON leap__create_hicon(int width, int height, const unsigned char* rgba) {
    BITMAPV5HEADER bi;
    memset(&bi, 0, sizeof(bi));
    bi.bV5Size = sizeof(BITMAPV5HEADER);
    bi.bV5Width = width;
    bi.bV5Height = height; // positive: DIB expects bottom-up rows
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask   = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask  = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;

    HDC hdc = GetDC(NULL);
    void* bits = NULL;
    HBITMAP color = CreateDIBSection(hdc, (BITMAPINFO*)&bi, DIB_RGB_COLORS, &bits, NULL, 0);
    ReleaseDC(NULL, hdc);
    if (!color) return NULL;

    uint32_t* dst = (uint32_t*)bits;
    for (int y = 0; y < height; y++) {
        const unsigned char* srcRow = rgba + (size_t)y * width * 4;
        uint32_t* dstRow = dst + (size_t)(height - 1 - y) * width; // flip to bottom-up
        for (int x = 0; x < width; x++) {
            unsigned char r = srcRow[x * 4 + 0];
            unsigned char g = srcRow[x * 4 + 1];
            unsigned char b = srcRow[x * 4 + 2];
            unsigned char a = srcRow[x * 4 + 3];
            // Premultiply, since icon masks/alpha blending expect it.
            r = (unsigned char)((r * a) / 255);
            g = (unsigned char)((g * a) / 255);
            b = (unsigned char)((b * a) / 255);
            dstRow[x] = ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        }
    }

    HBITMAP mask = CreateBitmap(width, height, 1, 1, NULL); // unused with 32bpp alpha, but required

    ICONINFO ii;
    memset(&ii, 0, sizeof(ii));
    ii.fIcon = TRUE;
    ii.hbmColor = color;
    ii.hbmMask = mask;

    HICON icon = CreateIconIndirect(&ii);

    DeleteObject(color);
    DeleteObject(mask);

    return icon;
}

void leap_set_icon(LeapWindow* win, int width, int height, const unsigned char* rgba) {
    if (!win || !rgba || width <= 0 || height <= 0) return;

    HICON icon = leap__create_hicon(width, height, rgba);
    if (!icon) return;

    // Use the same icon for both small (titlebar) and large (Alt+Tab/taskbar)
    // slots; Windows will scale it as needed.
    HICON oldSmall = (HICON)SendMessageA(win->hwnd, WM_SETICON, ICON_SMALL, (LPARAM)icon);
    HICON oldBig   = (HICON)SendMessageA(win->hwnd, WM_SETICON, ICON_BIG, (LPARAM)icon);
    if (oldSmall) DestroyIcon(oldSmall);
    if (oldBig && oldBig != oldSmall) DestroyIcon(oldBig);
}

bool leap_key_down(LeapWindow* win, int key) {
    if (key >= 0 && key < LEAP__MAX_KEYS) return win->input.keys[key];
    return false;
}

void leap_mouse_pos(LeapWindow* win, int* x, int* y) {
    if (x) *x = win->input.mouse_x;
    if (y) *y = win->input.mouse_y;
}

bool leap_mouse_down(LeapWindow* win, int button) {
    if (button >= 0 && button < 3) return win->input.mouse_buttons[button];
    return false;
}

void leap_sleep_ms(int ms) { Sleep((DWORD)ms); }

double leap_time(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (double)(now.QuadPart - leap__perf_start.QuadPart) / (double)leap__perf_freq.QuadPart;
}

// ============================================================================
// MACOS (Cocoa) -- compile .mm in this case because macos is weird
// ============================================================================

#elif defined(__APPLE__)

#import <Cocoa/Cocoa.h>
#include <mach/mach_time.h>

@interface LeapAppDelegate : NSObject <NSApplicationDelegate>
@end
@implementation LeapAppDelegate
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender { return YES; }
@end

// CGDataProvider's release callback for leap_set_icon(): CGImageCreate() is
// handed a copy of the caller's pixels, and this frees it once the image is
// done with them. The info pointer is the block to free.
static void leap__cgimage_release_bytes(void* info, const void* data, size_t size) {
    (void)data; (void)size;
    free(info);
}

@interface LeapWindowDelegate : NSObject <NSWindowDelegate>
@property (assign) bool* shouldCloseFlag;
@property (assign) LeapInputState* input;
@end
@implementation LeapWindowDelegate
- (BOOL)windowShouldClose:(NSWindow *)sender {
    if (self.shouldCloseFlag) *self.shouldCloseFlag = true;
    return NO; // we close it ourselves in leap_destroy
}
// The window is no longer key: whatever was held has its key-up delivered to
// the window that took focus, so drop the held state here or those keys
// would stay down forever.
- (void)windowDidResignKey:(NSNotification *)notification {
    leap__input_clear_held(self.input);
}
@end

@interface LeapView : NSView
@property (assign) uint32_t* pixels;
@property (assign) int pxWidth;
@property (assign) int pxHeight;
@property (assign) LeapInputState* input;
@property (assign) bool layered;
@end

@implementation LeapView
- (BOOL)isFlipped { return YES; } // top-left origin like every other backend
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)isOpaque { return !self.layered; } // tells AppKit not to bother erasing behind us when opaque

- (void)drawRect:(NSRect)dirtyRect {
    if (!self.pixels) return;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    // Our buffer is 0xAARRGGBB, straight (non-premultiplied) alpha -- same
    // as every other backend. CGBitmapContextCreate only accepts
    // premultiplied alpha, so in layered mode we premultiply into a scratch
    // copy here (rather than requiring the caller to do it, like the Windows
    // layered path does). That keeps the pixel format identical across all
    // three desktop backends. The opaque path is unchanged from 1.4.0m.
    uint32_t* scratch = NULL;
    void* src = self.pixels;
    if (self.layered) {
        size_t count = (size_t)self.pxWidth * self.pxHeight;
        scratch = (uint32_t*)malloc(count * 4);
        if (scratch) { leap__premultiply(self.pixels, scratch, count); src = scratch; }
    }
    CGContextRef ctx = CGBitmapContextCreate(src, self.pxWidth, self.pxHeight, 8,
        self.pxWidth * 4, cs, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    // Byte order note: our pixels are 0xAARRGGBB, so the bytes in memory are
    // B, G, R, A on a little-endian machine. "AlphaPremultipliedFirst" says
    // the alpha byte comes first *in the word*, and ByteOrder32Little says
    // the word is stored little-endian -- together that reads BGRX exactly as
    // we wrote it. Big-endian (the old kCGBitmapByteOrder32Big here) read
    // those same bytes as A, R, G, B, which swapped the red and blue channels
    // and put alpha where blue belongs.
    CGImageRef img = CGBitmapContextCreateImage(ctx);
    CGContextRef windowCtx = [[NSGraphicsContext currentContext] CGContext];
    if (self.layered) {
        // Clear whatever was drawn last frame first -- otherwise
        // transparent pixels would just reveal the previous frame's
        // content instead of the desktop behind the window.
        CGContextClearRect(windowCtx, NSRectToCGRect(self.bounds));
    }
    // CGContextDrawImage() always treats its destination with the origin at
    // the bottom-left, but this view is flipped (isFlipped returns YES) so
    // its y axis already points down. Drawing straight would therefore show
    // the image upside down -- flip the context for the duration of the draw
    // instead of reordering the rows in memory.
    CGContextSaveGState(windowCtx);
    CGContextTranslateCTM(windowCtx, 0, self.pxHeight);
    CGContextScaleCTM(windowCtx, 1, -1);
    CGContextDrawImage(windowCtx, CGRectMake(0, 0, self.pxWidth, self.pxHeight), img);
    CGContextRestoreGState(windowCtx);
    CGImageRelease(img);
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    free(scratch);
}

static int leap__keycode_to_leapkey(unsigned short kc, NSString* chars) {
    switch (kc) {
        case 53: return LEAP_KEY_ESCAPE;
        case 126: return LEAP_KEY_UP;
        case 125: return LEAP_KEY_DOWN;
        case 123: return LEAP_KEY_LEFT;
        case 124: return LEAP_KEY_RIGHT;
        case 49: return LEAP_KEY_SPACE;
        case 36: return LEAP_KEY_ENTER;
        // Modifiers. macOS sends these through flagsChanged:, not keyDown:/
        // keyUp:, so they're handled separately below -- they're listed here
        // too so a modifier combined with a normal key in the same event
        // still resolves.
        case 59: case 62: return LEAP_KEY_CTRL;   // left / right Control
        case 56: case 60: return LEAP_KEY_SHIFT;  // left / right Shift
        default:
            if (chars.length > 0) {
                unichar c = [[chars uppercaseString] characterAtIndex:0];
                if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return c;
            }
            return -1;
    }
}

- (void)keyDown:(NSEvent *)event {
    int k = leap__keycode_to_leapkey(event.keyCode, event.characters);
    if (k >= 0 && k < LEAP__MAX_KEYS && self.input) self.input->keys[k] = true;
}
- (void)keyUp:(NSEvent *)event {
    int k = leap__keycode_to_leapkey(event.keyCode, event.characters);
    if (k >= 0 && k < LEAP__MAX_KEYS && self.input) self.input->keys[k] = false;
}

// Modifier keys never produce keyDown:/keyUp: on macOS -- AppKit reports
// them only as a change of the event's modifier flags. Without this the
// LEAP_KEY_CTRL / LEAP_KEY_SHIFT bits would stay false forever.
- (void)flagsChanged:(NSEvent *)event {
    if (!self.input) return;
    NSEventModifierFlags f = event.modifierFlags;
    self.input->keys[LEAP_KEY_SHIFT] = (f & NSEventModifierFlagShift) != 0;
    self.input->keys[LEAP_KEY_CTRL]  = (f & NSEventModifierFlagControl) != 0;
}
- (void)mouseMoved:(NSEvent *)event { [self updateMouse:event]; }
- (void)mouseEntered:(NSEvent *)event { [self updateMouse:event]; }
- (void)mouseDragged:(NSEvent *)event { [self updateMouse:event]; }
- (void)rightMouseDragged:(NSEvent *)event { [self updateMouse:event]; }
- (void)otherMouseDragged:(NSEvent *)event { [self updateMouse:event]; }
- (void)updateMouse:(NSEvent *)event {
    if (!self.input) return;
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    self.input->mouse_x = (int)p.x;
    self.input->mouse_y = (int)p.y;
}
- (void)mouseDown:(NSEvent *)event { if (self.input) self.input->mouse_buttons[0] = true; [self updateMouse:event]; }
- (void)mouseUp:(NSEvent *)event { if (self.input) self.input->mouse_buttons[0] = false; [self updateMouse:event]; }
- (void)rightMouseDown:(NSEvent *)event { if (self.input) self.input->mouse_buttons[1] = true; [self updateMouse:event]; }
- (void)rightMouseUp:(NSEvent *)event { if (self.input) self.input->mouse_buttons[1] = false; [self updateMouse:event]; }
- (void)otherMouseDown:(NSEvent *)event { if (self.input) self.input->mouse_buttons[2] = true; [self updateMouse:event]; }
- (void)otherMouseUp:(NSEvent *)event { if (self.input) self.input->mouse_buttons[2] = false; [self updateMouse:event]; }
@end

struct LeapWindow {
    NSWindow* nswindow;
    LeapView* view;
    LeapWindowDelegate* delegate;
    uint32_t* pixels;
    int width, height;
    bool shouldClose;
    bool layered;
    LeapInputState input;
};

static bool leap__layered = false;
void leap_set_layered(bool layered) { leap__layered = layered; }

void leap_set_click_through(bool click_through) {
    (void)click_through; // no-op: only meaningful on Windows, see the header
}

static uint64_t leap__mach_start = 0;
static mach_timebase_info_data_t leap__timebase;

LeapWindow* leap_create(int width, int height, const char* title) {
    if (leap__mach_start == 0) {
        mach_timebase_info(&leap__timebase);
        leap__mach_start = mach_absolute_time();
    }

    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    static LeapAppDelegate* appDelegate = nil;
    if (!appDelegate) {
        appDelegate = [[LeapAppDelegate alloc] init];
        [NSApp setDelegate:appDelegate];
    }

    NSUInteger styleMask;
    if (leap__layered) {
        // Borderless: no titlebar, no close button, same visual as the
        // Windows layered path. NSWindowStyleMaskResizable is deliberately
        // left off even if leap_set_resizable(true) was called -- with no
        // titlebar there are no resize-by-dragging-the-chrome affordances
        // anyway, and the corner/edge resize regions look wrong on a
        // borderless window, so layered mode always wins over resizable.
        styleMask = NSWindowStyleMaskBorderless;
    } else {
        styleMask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
        if (leap__resizable) styleMask |= NSWindowStyleMaskResizable;
    }

    NSRect frame = NSMakeRect(0, 0, width, height);
    NSWindow* nswindow = [[NSWindow alloc] initWithContentRect:frame
                                                       styleMask:styleMask
                                                         backing:NSBackingStoreBuffered
                                                           defer:NO];
    [nswindow setTitle:[NSString stringWithUTF8String:title]];
    [nswindow center];

    if (leap__layered) {
        // The standard recipe for a per-pixel-alpha Cocoa window: make the
        // window itself transparent so its own background doesn't show
        // through, and float it above normal windows like the Windows
        // WS_EX_TOPMOST path does. Unlike Windows, this is NOT click-through
        // by default -- clicks still reach the view/window normally, so
        // dragging by clicking-and-holding anywhere works out of the box
        // via NSWindow's built-in move-by-background-drag below.
        [nswindow setOpaque:NO];
        [nswindow setBackgroundColor:[NSColor clearColor]];
        [nswindow setHasShadow:NO];
        [nswindow setLevel:NSFloatingWindowLevel];
        [nswindow setMovableByWindowBackground:YES];
    }

    LeapWindow* win = (LeapWindow*)calloc(1, sizeof(LeapWindow));
    win->pixels = (uint32_t*)malloc(width * height * 4);
    memset(win->pixels, 0, width * height * 4);
    win->width = width;
    win->height = height;
    win->shouldClose = false;
    win->layered = leap__layered;
    win->nswindow = nswindow;

    LeapView* view = [[LeapView alloc] initWithFrame:frame];
    view.pixels = win->pixels;
    view.pxWidth = width;
    view.pxHeight = height;
    view.input = &win->input;
    view.layered = leap__layered;
    win->view = view;

    [nswindow setContentView:view];
    [nswindow makeFirstResponder:view];
    [nswindow setAcceptsMouseMovedEvents:YES];

    LeapWindowDelegate* delegate = [[LeapWindowDelegate alloc] init];
    delegate.shouldCloseFlag = &win->shouldClose;
    delegate.input = &win->input;
    win->delegate = delegate;
    [nswindow setDelegate:delegate];

    [nswindow makeKeyAndOrderFront:nil];
    if (!leap__layered) [NSApp activateIgnoringOtherApps:YES];

    return win;
}

void leap_destroy(LeapWindow* win) {
    if (!win) return;
    [win->nswindow close];
    free(win->pixels);
    free(win);
}

bool leap_poll(LeapWindow* win) {
    @autoreleasepool {
        NSEvent* event;
        while ((event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                            untilDate:[NSDate distantPast]
                                               inMode:NSDefaultRunLoopMode
                                              dequeue:YES])) {
            [NSApp sendEvent:event];
        }

        NSRect contentRect = [win->nswindow contentRectForFrameRect:win->nswindow.frame];
        int w = (int)contentRect.size.width;
        int h = (int)contentRect.size.height;
        if (leap__resizable && w > 0 && h > 0 && (w != win->width || h != win->height)) {
            free(win->pixels);
            win->pixels = (uint32_t*)calloc(w * h, 4);
            win->width = w;
            win->height = h;
            win->view.pixels = win->pixels;
            win->view.pxWidth = w;
            win->view.pxHeight = h;
            [win->view setFrame:NSMakeRect(0, 0, w, h)];
        }
    }
    return !win->shouldClose;
}

uint32_t* leap_pixels(LeapWindow* win) { return win->pixels; }
int leap_width(LeapWindow* win) { return win->width; }
int leap_height(LeapWindow* win) { return win->height; }

void leap_present(LeapWindow* win) {
    leap__fps_overlay(win, win->pixels, win->width, win->height, leap_time());
    [win->view setNeedsDisplay:YES];
    // Force a synchronous redraw so present() shows the latest buffer now.
    [win->view displayIfNeeded];
}

bool leap_key_down(LeapWindow* win, int key) {
    if (key >= 0 && key < LEAP__MAX_KEYS) return win->input.keys[key];
    return false;
}

void leap_mouse_pos(LeapWindow* win, int* x, int* y) {
    if (x) *x = win->input.mouse_x;
    if (y) *y = win->input.mouse_y;
}

bool leap_mouse_down(LeapWindow* win, int button) {
    if (button >= 0 && button < 3) return win->input.mouse_buttons[button];
    return false;
}

void leap_sleep_ms(int ms) {
    [NSThread sleepForTimeInterval:(ms / 1000.0)];
}

double leap_time(void) {
    uint64_t now = mach_absolute_time();
    uint64_t elapsed = now - leap__mach_start;
    return (double)elapsed * leap__timebase.numer / leap__timebase.denom / 1e9;
}

// Moves the window by (dx, dy) in the top-left-origin coordinate convention
// the rest of this library uses -- positive dy moves the window DOWN.
// AppKit's screen coordinates are bottom-left-origin (Y grows upward), so dy
// is negated when building the new frame origin.
void leap_move_by(LeapWindow* win, int dx, int dy) {
    if (!win) return;
    NSRect frame = [win->nswindow frame];
    frame.origin.x += dx;
    frame.origin.y -= dy;
    [win->nswindow setFrameOrigin:frame.origin];
}

void leap_set_title(LeapWindow* win, const char* title) {
    if (win->layered) return; // no titlebar to update in this mode, same as Windows
    [win->nswindow setTitle:[NSString stringWithUTF8String:title]];
}

// macOS windows don't have a per-window titlebar icon; this sets the
// process/dock icon instead, which is the closest equivalent (and also
// shows in Cmd+Tab and the Dock). `win` is accepted for API symmetry with
// the other backends but is unused -- the icon is process-wide.
void leap_set_icon(LeapWindow* win, int width, int height, const unsigned char* rgba) {
    (void)win;
    if (!rgba || width <= 0 || height <= 0) return;

    // The caller hands us straight (non-premultiplied) RGBA. A bitmap context
    // can't hold that -- CGBitmapContextCreate() only accepts premultiplied
    // alpha, and asking it for kCGImageAlphaLast makes it return NULL, which
    // is why this function used to do nothing at all. CGImageCreate() has no
    // such restriction, so build the image directly from the pixels instead.
    size_t pixelBytes = (size_t)width * (size_t)height * 4;
    unsigned char* copy = (unsigned char*)malloc(pixelBytes);
    if (!copy) return;
    memcpy(copy, rgba, pixelBytes);

    // The release callback frees our copy once the image no longer needs it.
    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, copy, pixelBytes,
        leap__cgimage_release_bytes);
    if (!provider) { free(copy); return; }

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGImageRef cgImage = CGImageCreate((size_t)width, (size_t)height, 8, 32, (size_t)width * 4,
        cs, kCGImageAlphaLast | kCGBitmapByteOrderDefault, provider, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(provider);
    CGColorSpaceRelease(cs);
    if (!cgImage) return;

    // CGImage keeps row 0 at the top, which is the same top-left-origin
    // layout our pixel buffers use everywhere else -- so no manual vertical
    // flip is needed here (the old code flipped it and would have shown the
    // icon upside down had it ever managed to create an image).
    NSImage* image = [[NSImage alloc] initWithCGImage:cgImage size:NSMakeSize(width, height)];
    CGImageRelease(cgImage);

    [NSApp setApplicationIconImage:image];
}

// ============================================================================
// ANDROID (NativeActivity + ANativeWindow)
// ============================================================================
//
// This backend is architecturally different from the desktop ones, because
// Android is architecturally different from a desktop OS. A few things to
// know before using leap.h on Android:
//
// 1. There is no leap-owned main(). Your entry point is still `main()` (the
//    NDK's `android_native_app_glue` provides a real `main()` that calls
//    ANativeActivity_onCreate under the hood via glue code compiled into
//    your .so), but the process is spawned and torn down by the Android
//    framework whenever it wants, not just when your loop exits.
//
// 2. leap_create() does NOT create a new OS window. Android hands your app
//    exactly one window/surface for its lifetime, delivered asynchronously
//    via lifecycle callbacks (APP_CMD_INIT_WINDOW). leap_create() blocks,
//    pumping the app-glue event loop, until that window arrives, then wraps
//    it. width/height/title are accepted for API compatibility but title is
//    ignored (Android apps have no titlebar) and width/height are ignored in
//    favor of whatever size the OS actually gives the surface -- read back
//    leap_width()/leap_height() after leap_create() returns.
//
// 3. leap_poll() pumps Android lifecycle + input events (via the app-glue
//    looper) instead of an X11/Win32-style message queue. It returns false
//    when the activity is being destroyed (APP_CMD_DESTROY) -- there is no
//    user-clicked-close-button equivalent. IMPORTANT: unlike the desktop
//    backends, Android can also *pause* your app (app switch, screen off,
//    incoming call) without destroying it. leap_poll() keeps returning true
//    through a pause and simply stops presenting frames until resumed (see
//    leap_present() below) -- your loop keeps running but won't be able to
//    draw, so CPU-bound work should ideally check leap_android_is_paused().
//
// 4. There's no mouse. leap_mouse_pos()/leap_mouse_down() are driven by
//    single-finger touch (button 0 only; buttons 1/2 are always false).
//    leap_key_down() only sees anything on devices with a physical/attached
//    keyboard (Bluetooth keyboard, emulator, Chromebook) -- most phones and
//    tablets will simply never report key presses, which is expected.
//
// 5. leap_set_resizable(), leap_set_layered(), and leap_move_by() are no-ops
//    here, same as they are as stubs on platforms without an implementation
//    -- Android doesn't have a concept of a movable/resizable app window.
//
// 6. This backend does not include any Java/Kotlin code or build files --
//    those live outside this header, same as this header doesn't include a
//    .vcxproj or Xcode project for the other platforms. See the accompanying
//    project skeleton for the Gradle/NDK/manifest scaffolding needed to
//    actually produce an APK.
//
// 7. leap_android_enter_pip() and leap_android_toast() both call into a
//    small Java helper class (LeapHelper.java, in the project skeleton)
//    over JNI, since NativeActivity itself exposes no way to enter PIP or
//    show a Toast from pure C. Add LeapHelper.java to your app and set
//    android:supportsPictureInPicture="true" plus
//    android:resizeableActivity="true" on your <activity> manifest entry
//    to use leap_android_enter_pip(). The PIP window shows only the
//    system's own default overlay controls (expand + close) -- no custom
//    action buttons are wired up.
//
// ============================================================================
// NINTENDO 3DS (libctru / devkitARM)
// ============================================================================
//
// Built with devkitARM's arm-none-eabi-gcc, linked against libctru. Pass
// -D__3DS__ on the compiler command line (the devkitPro 3DS makefile does
// this for you -- see 3ds/Makefile): that is the macro this block looks for.
// See the 3ds/ folder for the makefile and a small example program, and
// build-3ds.bat in the project root to build it in one step.
//
// How this backend maps the desktop model onto a 3DS:
//
// 1. The top screen is your window. Its physical framebuffer is 240 wide and
//    400 tall (the panel is portrait, rotated 90 degrees), while the same
//    screen drawn the way you look at it is 400 wide and 240 tall. leap_create()
//    takes the *visible* size -- normally 400 x 240 -- and leap_present()
//    rotates the pixels into the framebuffer, so every pixel you write at
//    (x, y) appears where you expect it on the screen you are holding.
//
// 2. The framebuffer is BGR8: three bytes per pixel -- blue, green, red --
//    with no alpha channel and no padding (the top and bottom screens both
//    default to this format). leap_present() converts from the library's
//    0xAARRGGBB pixels on every frame and throws the alpha away.
//
// 3. Input: the D-pad, A, X, L/ZL, R/ZR and SELECT are what this backend
//    maps. A is LEAP_KEY_ENTER, X is LEAP_KEY_SPACE, L or ZL is
//    LEAP_KEY_SHIFT, R or ZR is LEAP_KEY_CTRL, and SELECT is LEAP_KEY_ESCAPE.
//    START closes the program (see leap_poll). The touchscreen stands in for
//    the mouse: touching it is a left-button press, and leap_mouse_pos()
//    reports the pixel you touched on the bottom screen. There are no letter
//    keys, so plain ASCII key codes never report true. The circle pad and
//    C-stick are analog and are not read here -- libctru exposes them through
//    hidCircleRead()/hidCstickRead(), which give a position rather than a
//    button, so they do not fit the key model.
//
// 4. leap_poll() calls aptMainLoop(), which is what lets the HOME button,
//    the sleep lid and the 3DS HOME menu work -- without it the system
//    treats the app as hung. It returns false once you press START or the
//    system asks the app to close (HOME menu -> Close).
//
// 5. There are no window decorations on a 3DS, so leap_set_title(),
//    leap_move_by(), leap_set_icon(), leap_set_layered() and
//    leap_set_click_through() do nothing here. leap_set_resizable() is the
//    library's shared implementation: it records the flag, but there is no
//    window for it to affect.
//
// 6. The top screen is stereoscopic. leap_3d_slider() reads the 3D slider and
//    leap_set_eye() selects the left or right picture; see the public
//    declarations above. A program that never selects the right eye behaves
//    as a flat one.
//
// Requires linking against: -lctru -lm (both are in the standard 3DS
// makefile's LIBS).
//
#elif defined(__3DS__) || defined(_3DS)

#include <3ds.h>
#include <string.h>

typedef struct { int x0, y0, x1, y1; } leap__Rect; // x1, y1 are exclusive

struct LeapWindow {
    leap__Rect content[2];  // per eye, from leap_set_content_rect()
    bool hasContent[2];
    u8* fbSeen[4];          // framebuffers written so far (2 eyes x 2 buffers)
    leap__Rect fbContent[4];// the non-background area each one is holding
    uint32_t* pixels;      // left eye, and the only picture when flat
    uint32_t* rightPixels; // right eye; NULL until first selected
    bool rightSelected;    // leap_pixels() currently returns rightPixels
    bool rightDrawn;       // right eye selected since the last present
    int width, height;
    bool shouldClose;
    LeapInputState input;
};

// leap_time() is a monotonic clock in seconds: it only ever counts up, and it
// is unaffected by the user changing the clock in System Settings.
//
// osGetTime() would have been the obvious choice, but it returns the wall
// clock ("milliseconds since 1st Jan 1900 00:00"), so it jumps backwards
// whenever the clock is changed or the system resyncs it -- which would break
// the frame pacing in leap_delta_update(). The 3DS's own tick counter is the
// fix: svcGetSystemTick() counts from boot and is immune to that.
//
// The libctru wrapper around that counter works in per-interval steps:
// osTickCounterUpdate() takes a new reading and stores how far it moved,
// then osTickCounterRead() reports *that* interval in milliseconds -- not
// the total since the counter started. So the intervals have to be added up
// here to get an absolute clock.
static TickCounter leap__3ds_ticks;
static bool leap__3ds_ticks_started = false;
static double leap__3ds_total_ms = 0.0;

double leap_time(void) {
    if (!leap__3ds_ticks_started) return 0.0;
    osTickCounterUpdate(&leap__3ds_ticks);
    leap__3ds_total_ms += osTickCounterRead(&leap__3ds_ticks);
    return leap__3ds_total_ms / 1000.0;
}

void leap_sleep_ms(int ms) {
    if (ms > 0) svcSleepThread((s64)ms * 1000000LL); // nanoseconds
}

LeapWindow* leap_create(int width, int height, const char* title) {
    (void)title; // no titlebar to put it in

    // Default sizes: the top screen as the user sees it. Anything the caller
    // passes is honoured as the *visible* size; leap_present() fits it to the
    // screen (cropping or padding) rather than stretching, so a 400x240
    // request is pixel-exact.
    if (width  <= 0) width  = 400;
    if (height <= 0) height = 240;

    // Brings up the LCD framebuffers, the GPU service and the HID service.
    // The default formats are BGR8 for both screens and 3D is off, which is
    // exactly the layout this backend draws into. Calling it twice (a second
    // leap_create()) is safe -- libctru refcounts the services.
    gfxInitDefault();

    LeapWindow* win = (LeapWindow*)calloc(1, sizeof(LeapWindow));
    if (!win) return NULL;

    win->width = width;
    win->height = height;
    win->shouldClose = false;
    win->pixels = (uint32_t*)calloc((size_t)width * (size_t)height, sizeof(uint32_t));
    if (!win->pixels) {
        free(win);
        return NULL;
    }

    // Start the clock now, so the first leap_time() inside the app's loop
    // reads a small number rather than however long libctru took to boot.
    osTickCounterStart(&leap__3ds_ticks);
    leap__3ds_total_ms = 0.0;
    leap__3ds_ticks_started = true;
    return win;
}

void leap_destroy(LeapWindow* win) {
    if (!win) return;
    free(win->pixels);
    free(win->rightPixels);
    free(win);
    // Tear the LCD/GPU services back down, so the next program that runs
    // starts from a clean slate. libctru refcounts them, so a second
    // leap_create()/leap_destroy() pair in the same program is fine.
    gfxExit();
    leap__3ds_ticks_started = false;
}

uint32_t* leap_pixels(LeapWindow* win) {
    return win->rightSelected ? win->rightPixels : win->pixels;
}
int leap_width(LeapWindow* win)  { return win->width; }
int leap_height(LeapWindow* win) { return win->height; }

bool leap_poll(LeapWindow* win) {
    if (!win) return false;

    // hidScanInput() latches the button state for this frame; hidKeysHeld()
    // and hidTouchRead() then read from that latched snapshot. It must be
    // called once per frame, before anything reads the keys -- that is what
    // leap_poll() is for here.
    hidScanInput();
    u32 keys = hidKeysHeld();

    // No keyboard on a 3DS, so every key starts from "up" each frame and
    // then only the buttons that are actually mapped get set. This is the
    // one place the 3DS backend differs from the event-driven backends:
    // there is no key-up event to wait for, the state is polled.
    memset(win->input.keys, 0, sizeof(win->input.keys));
    if (keys & KEY_UP)    win->input.keys[LEAP_KEY_UP]    = true;
    if (keys & KEY_DOWN)  win->input.keys[LEAP_KEY_DOWN]  = true;
    if (keys & KEY_LEFT)  win->input.keys[LEAP_KEY_LEFT]  = true;
    if (keys & KEY_RIGHT) win->input.keys[LEAP_KEY_RIGHT] = true;
    if (keys & KEY_A)     win->input.keys[LEAP_KEY_ENTER] = true;
    if (keys & KEY_X)     win->input.keys[LEAP_KEY_SPACE] = true;
    if (keys & (KEY_L | KEY_ZL)) win->input.keys[LEAP_KEY_SHIFT] = true;
    if (keys & (KEY_R | KEY_ZR)) win->input.keys[LEAP_KEY_CTRL]  = true;
    if (keys & KEY_SELECT) win->input.keys[LEAP_KEY_ESCAPE] = true;

    // Touchscreen as the mouse. The touchscreen is physically the *bottom*
    // screen (240 wide, 320 tall); those coordinates are passed through
    // untouched so leap_mouse_pos() reports where on that panel you touched.
    // A touch reads as left-button-down.
    //
    // hid.h flags KEY_TOUCH as "Not actually provided by HID", so the touch
    // position itself is the reliable signal: when nothing is touching the
    // panel, px and py both come back 0. Either check counts as a press.
    touchPosition touch;
    hidTouchRead(&touch);
    win->input.mouse_x = (int)touch.px;
    win->input.mouse_y = (int)touch.py;
    win->input.mouse_buttons[0] = (keys & KEY_TOUCH) != 0 || touch.px != 0 || touch.py != 0;

    // START closes the program, the way the close button does on a desktop.
    if (keys & KEY_START) win->shouldClose = true;

    // aptMainLoop() gives the HOME button and the sleep lid a chance to work
    // and returns false when the system wants us gone (HOME menu -> Close,
    // or the battery going critical). Skipping it makes the 3DS think the
    // app has frozen.
    if (!aptMainLoop()) win->shouldClose = true;

    return !win->shouldClose;
}

float leap_3d_slider(void) { return osGet3DSliderState(); }

void leap_set_eye(LeapWindow* win, int eye) {
    if (!win) return;
    win->rightSelected = false;
    if (eye != LEAP_EYE_RIGHT) return;

    // Allocated on first use, so flat programs don't pay for it.
    if (!win->rightPixels) {
        win->rightPixels = (uint32_t*)calloc((size_t)win->width * (size_t)win->height,
                                             sizeof(uint32_t));
        if (!win->rightPixels) return; // out of memory: stay on the left eye
    }
    win->rightSelected = true;
    win->rightDrawn = true;
}

void leap_set_content_rect(LeapWindow* win, int x, int y, int w, int h) {
    if (!win) return;
    const int eye = win->rightSelected ? 1 : 0;
    const leap__Rect r = { x, y, x + w, y + h };
    win->content[eye] = r;
    win->hasContent[eye] = true;
}

// The FPS readout's corner. Its pixels are saved and put back around each
// present, so old digits don't pile up in a picture that is only partly cleared.
#define LEAP__HUD_W 140
#define LEAP__HUD_H 20
static uint32_t leap__hud_save[2][LEAP__HUD_W * LEAP__HUD_H];

static void leap__3ds_hud(const LeapWindow* win, uint32_t* pixels, int eye, bool restore) {
    const int w = win->width  < LEAP__HUD_W ? win->width  : LEAP__HUD_W;
    const int h = win->height < LEAP__HUD_H ? win->height : LEAP__HUD_H;
    for (int y = 0; y < h; y++) {
        uint32_t* p = pixels + (size_t)y * win->width;
        uint32_t* s = leap__hud_save[eye] + y * LEAP__HUD_W;
        memcpy(restore ? p : s, restore ? s : p, (size_t)w * sizeof(uint32_t));
    }
}

// Rotates one rectangle of a 0xAARRGGBB picture into a top-screen framebuffer.
static void leap__3ds_copy_rect(u8* fb, int fbW, const uint32_t* pixels, int stride, leap__Rect r) {
    for (int x0 = r.x0; x0 < r.x1; x0 += 8) {        // 8 columns at a time
        const int n = r.x1 - x0 < 8 ? r.x1 - x0 : 8;
        const uint32_t* src = pixels + (size_t)r.y0 * stride + x0;
        for (int vy = r.y0; vy < r.y1; vy++, src += stride) {
            u8* dst = fb + (x0 * fbW + (fbW - 1 - vy)) * 3;
            for (int i = 0; i < n; i++, dst += fbW * 3) {
                const uint32_t p = src[i];
                dst[0] = (u8)p; dst[1] = (u8)(p >> 8); dst[2] = (u8)(p >> 16);
            }
        }
    }
}

static leap__Rect leap__rect_clip(leap__Rect r, int w, int h) {
    if (r.x0 < 0) r.x0 = 0;
    if (r.y0 < 0) r.y0 = 0;
    if (r.x1 > w) r.x1 = w;
    if (r.y1 > h) r.y1 = h;
    return r;
}

static leap__Rect leap__rect_union(leap__Rect a, leap__Rect b) {
    if (a.x0 >= a.x1 || a.y0 >= a.y1) return b;
    if (b.x0 >= b.x1 || b.y0 >= b.y1) return a;
    if (b.x0 < a.x0) a.x0 = b.x0;
    if (b.y0 < a.y0) a.y0 = b.y0;
    if (b.x1 > a.x1) a.x1 = b.x1;
    if (b.y1 > a.y1) a.y1 = b.y1;
    return a;
}

// Puts one eye's picture into its framebuffer on the top screen.
static void leap__3ds_blit(LeapWindow* win, const uint32_t* pixels, int eye, gfx3dSide_t side) {
    u16 fbWidth = 0, fbHeight = 0;
    u8* fb = gfxGetFramebuffer(GFX_TOP, side, &fbWidth, &fbHeight);
    if (!fb) return;

    // fbWidth/fbHeight are the *physical* framebuffer dimensions, so for the
    // top screen they come back as 240 wide x 400 tall -- portrait, because
    // the panel is a portrait LCD mounted on its side ("rotated 90 degrees
    // counterclockwise", as gfx.h puts it).
    //
    // So the landscape picture you actually see (400 wide x 240 tall) is the
    // portrait framebuffer turned 90 degrees. Undoing that: the visible pixel
    // (vx, vy) lives in the framebuffer at column (fbWidth - 1 - vy) and row
    // vx. Rows are fbWidth pixels apart:
    //
    //   pixel index = vx * fbWidth + (fbWidth - 1 - vy)
    //
    // The default format is GSP_BGR8_OES, which is 3 bytes per pixel -- blue,
    // green, red, with no alpha and no padding (the enum says "(3 bytes)").
    // So the byte offset is that pixel index * 3. This is the same
    // rotate-by-90 the devkitPro examples do to their PNGs at build time with
    // ImageMagick ("convert <in>.png -rotate 90 <out>.bgr"), only done here
    // per frame.
    //
    // The visible picture is therefore fbHeight (400) wide and fbWidth (240)
    // tall. Only the overlap with our pixel buffer is drawn; anything the
    // caller's buffer doesn't cover is left black.
    // Locals on purpose: a u8 store may alias *win, so the compiler would
    // otherwise reload win->width on every pixel.
    const int stride = win->width, fbW = fbWidth;
    const int copyW = stride < (int)fbHeight ? stride : (int)fbHeight;
    const int copyH = win->height < fbW ? win->height : fbW;

    const leap__Rect full = { 0, 0, copyW, copyH };
    const leap__Rect now = win->hasContent[eye]
        ? leap__rect_clip(win->content[eye], copyW, copyH) : full;

    // The screen is double buffered, so this framebuffer still holds an older
    // frame. Copy the old area as well as the new one, to erase the old image.
    int k = 0;
    while (k < 4 && win->fbSeen[k] && win->fbSeen[k] != fb) k++;
    leap__Rect area = full;
    if (k < 4) {
        if (win->fbSeen[k] == fb) area = leap__rect_union(now, win->fbContent[k]);
        win->fbSeen[k] = fb;
        win->fbContent[k] = now;
    }

    leap__3ds_copy_rect(fb, fbW, pixels, stride, area);
    const leap__Rect whole = { 0, 0, LEAP__HUD_W, LEAP__HUD_H };
    leap__3ds_copy_rect(fb, fbW, pixels, stride, leap__rect_clip(whole, copyW, copyH));
}

void leap_present(LeapWindow* win) {
    if (!win) return;

    // 3D only if the program drew a right eye this frame and the slider is
    // still up.
    bool stereo = win->rightDrawn && leap_3d_slider() > 0.0f;

    leap__3ds_hud(win, win->pixels, 0, false);
    if (stereo) leap__3ds_hud(win, win->rightPixels, 1, false);

    leap__fps_overlay(win, win->pixels, win->width, win->height, leap_time());
    // Same position in both eyes, so the readout sits flat on the screen.
    if (stereo) leap__fps_draw(win, win->rightPixels, win->width, win->height);

    // This has to come before asking for the GFX_RIGHT framebuffer: while 3D
    // is off, libctru hands back the left one for either side.
    gfxSet3D(stereo);

    leap__3ds_blit(win, win->pixels, 0, GFX_LEFT);
    if (stereo) leap__3ds_blit(win, win->rightPixels, 1, GFX_RIGHT);

    leap__3ds_hud(win, win->pixels, 0, true);
    if (stereo) leap__3ds_hud(win, win->rightPixels, 1, true);
    win->hasContent[0] = win->hasContent[1] = false;

    // gfxFlushBuffers() writes the CPU's data cache back to the framebuffer
    // memory the GPU reads from. Without it you see stale pixels or bands.
    gfxFlushBuffers();

    // Swap both screens' buffers. For the top screen, hasStereo says whether
    // there is a separate right-eye image; if not, the left one is shown to
    // both eyes. (The explicit gfxScreenSwapBuffers form is used rather than
    // gfxSwapBuffers(), which always passes hasStereo=true.) Exactly one swap
    // per screen per frame, or the display glitches.
    gfxScreenSwapBuffers(GFX_TOP, stereo);
    gfxScreenSwapBuffers(GFX_BOTTOM, false);

    // Wait for the swap to actually happen (VBlank). Without this the loop
    // would spin as fast as the CPU can write pixels, tearing and pinning the
    // GPU -- this is the pairing the official examples use for the same
    // reason.
    gspWaitForVBlank();

    // Each frame starts on the left eye, so a flat frame stays flat.
    win->rightSelected = false;
    win->rightDrawn = false;
}

bool leap_key_down(LeapWindow* win, int key) {
    if (key >= 0 && key < LEAP__MAX_KEYS) return win->input.keys[key];
    return false;
}

void leap_mouse_pos(LeapWindow* win, int* x, int* y) {
    if (x) *x = win->input.mouse_x;
    if (y) *y = win->input.mouse_y;
}

bool leap_mouse_down(LeapWindow* win, int button) {
    if (button >= 0 && button < 3) return win->input.mouse_buttons[button];
    return false;
}

// No window manager: the app owns the whole screen, so there is nothing to
// move, rename, resize, layer or iconise.
void leap_move_by(LeapWindow* win, int dx, int dy) { (void)win; (void)dx; (void)dy; }
void leap_set_title(LeapWindow* win, const char* title) { (void)win; (void)title; }
void leap_set_icon(LeapWindow* win, int width, int height, const unsigned char* rgba) {
    (void)win; (void)width; (void)height; (void)rgba;
}
void leap_set_layered(bool layered) { (void)layered; }
void leap_set_click_through(bool click_through) { (void)click_through; }

// ============================================================================
// ANDROID (NativeActivity + EGL + OpenGL ES)
// ============================================================================
//
#elif defined(__ANDROID__)

#include <android/log.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <android/input.h>
#include <android_native_app_glue.h>
#include <time.h>
#include <pthread.h>

#define LEAP__LOG_TAG "leap"
#define LEAP__LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LEAP__LOG_TAG, __VA_ARGS__)

struct LeapWindow {
    struct android_app* app;      // set by leap_create() from the global leap__android_app
    ANativeWindow* nativeWindow;   // valid once APP_CMD_INIT_WINDOW has fired
    uint32_t* pixels;              // our own CPU-side buffer; blitted into the ANativeWindow_Buffer on present
    int width, height;
    bool shouldClose;
    bool paused;                   // true between APP_CMD_PAUSE and APP_CMD_RESUME (or before first resume)
    bool hasWindow;                // true once we have a live ANativeWindow
    LeapInputState input;
};

// android_native_app_glue's convention: the engine populates app->userData
// and app->onAppCmd/onInputEvent. We only ever have (at most) one live
// LeapWindow in a NativeActivity process -- Android doesn't support
// multiple windows per activity -- so a single global pointer here mirrors
// how leap__resizable/leap__layered are single global flags on desktop.
static LeapWindow* leap__android_win = NULL;

// Set by the real main() (provided by android_native_app_glue) before it
// calls the user's leap_main()-equivalent code. See the "entry point" note
// in the project skeleton -- android_native_app_glue's main() receives the
// struct android_app* from the framework and this is how leap_create()
// gets access to it without changing its own signature.
struct android_app* leap_android_app = NULL;

static struct timespec leap__start_time;
static bool leap__time_init = false;

static int leap__akeycode_to_leapkey(int32_t keyCode) {
    switch (keyCode) {
        case AKEYCODE_ESCAPE:     return LEAP_KEY_ESCAPE;
        case AKEYCODE_DPAD_UP:    return LEAP_KEY_UP;
        case AKEYCODE_DPAD_DOWN:  return LEAP_KEY_DOWN;
        case AKEYCODE_DPAD_LEFT:  return LEAP_KEY_LEFT;
        case AKEYCODE_DPAD_RIGHT: return LEAP_KEY_RIGHT;
        case AKEYCODE_SPACE:      return LEAP_KEY_SPACE;
        case AKEYCODE_ENTER:      return LEAP_KEY_ENTER;
        case AKEYCODE_CTRL_LEFT:
        case AKEYCODE_CTRL_RIGHT: return LEAP_KEY_CTRL;
        case AKEYCODE_SHIFT_LEFT:
        case AKEYCODE_SHIFT_RIGHT: return LEAP_KEY_SHIFT;
        default:
            if (keyCode >= AKEYCODE_A && keyCode <= AKEYCODE_Z)
                return 'A' + (keyCode - AKEYCODE_A);
            if (keyCode >= AKEYCODE_0 && keyCode <= AKEYCODE_9)
                return '0' + (keyCode - AKEYCODE_0);
            return -1;
    }
}

static void leap__android_resize_buffer(LeapWindow* win, int w, int h) {
    free(win->pixels);
    win->pixels = (uint32_t*)malloc((size_t)w * h * 4);
    memset(win->pixels, 0, (size_t)w * h * 4);
    win->width = w;
    win->height = h;
}

static int32_t leap__handle_input(struct android_app* app, AInputEvent* event) {
    LeapWindow* win = (LeapWindow*)app->userData;
    if (!win) return 0;

    int32_t type = AInputEvent_getType(event);

    if (type == AINPUT_EVENT_TYPE_MOTION) {
        int32_t action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
        // Single-finger tracking only, mapped to "mouse button 0" -- see
        // the backend header comment above re: no real mouse on Android.
        win->input.mouse_x = (int)AMotionEvent_getX(event, 0);
        win->input.mouse_y = (int)AMotionEvent_getY(event, 0);
        switch (action) {
            case AMOTION_EVENT_ACTION_DOWN:
            case AMOTION_EVENT_ACTION_POINTER_DOWN:
                win->input.mouse_buttons[0] = true;
                break;
            case AMOTION_EVENT_ACTION_UP:
            case AMOTION_EVENT_ACTION_POINTER_UP:
            case AMOTION_EVENT_ACTION_CANCEL:
                win->input.mouse_buttons[0] = false;
                break;
            // ACTION_MOVE: position already updated above, nothing else to do.
        }
        return 1;
    } else if (type == AINPUT_EVENT_TYPE_KEY) {
        int32_t keyCode = AKeyEvent_getKeyCode(event);
        int32_t action = AKeyEvent_getAction(event);
        int k = leap__akeycode_to_leapkey(keyCode);
        if (k >= 0 && k < LEAP__MAX_KEYS)
            win->input.keys[k] = (action == AKEY_EVENT_ACTION_DOWN);
        // Don't claim the back button -- let the OS handle it normally
        // (app switch / activity finish) rather than swallowing it.
        return (keyCode == AKEYCODE_BACK) ? 0 : 1;
    }
    return 0;
}

static void leap__handle_cmd(struct android_app* app, int32_t cmd) {
    LeapWindow* win = (LeapWindow*)app->userData;
    if (!win) return;

    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            if (app->window) {
                win->nativeWindow = app->window;
                int w = ANativeWindow_getWidth(app->window);
                int h = ANativeWindow_getHeight(app->window);
                ANativeWindow_setBuffersGeometry(app->window, w, h, WINDOW_FORMAT_RGBA_8888);
                leap__android_resize_buffer(win, w, h);
                win->hasWindow = true;
            }
            break;
        case APP_CMD_TERM_WINDOW:
            // Surface is being taken away (e.g. app backgrounded hard enough
            // to lose it). Stop presenting until APP_CMD_INIT_WINDOW fires
            // again with a new one.
            win->hasWindow = false;
            win->nativeWindow = NULL;
            break;
        case APP_CMD_PAUSE:
            win->paused = true;
            break;
        case APP_CMD_RESUME:
            win->paused = false;
            break;
        case APP_CMD_DESTROY:
            win->shouldClose = true;
            break;
    }
}

LeapWindow* leap_create(int width, int height, const char* title) {
    (void)width; (void)height; (void)title; // see backend header comment: Android controls actual surface size

    if (!leap_android_app) {
        LEAP__LOGE("leap_create: leap_android_app is NULL -- did you forget to set it "
                   "from your android_main(struct android_app* app) before calling leap_create()?");
        return NULL;
    }
    if (leap__android_win) {
        LEAP__LOGE("leap_create: a LeapWindow already exists -- Android supports only one window per activity");
        return NULL;
    }

    if (!leap__time_init) {
        clock_gettime(CLOCK_MONOTONIC, &leap__start_time);
        leap__time_init = true;
    }

    LeapWindow* win = (LeapWindow*)calloc(1, sizeof(LeapWindow));
    win->app = leap_android_app;
    win->app->userData = win;
    win->app->onAppCmd = leap__handle_cmd;
    win->app->onInputEvent = leap__handle_input;
    leap__android_win = win;

    // Block, pumping the glue's event loop, until the OS actually hands us
    // a window. On a cold start this is normally near-instant, but it's a
    // real asynchronous handoff, not a formality.
    while (!win->hasWindow && !win->shouldClose) {
        int events;
        struct android_poll_source* source = NULL;
        // ALooper_pollAll() was removed in NDK r27; ALooper_pollOnce() is the
        // supported call. It handles one event per call, so the loop's own
        // condition does the repeating that pollAll used to do internally.
        int result = ALooper_pollOnce(-1 /* block until something happens */, NULL, &events, (void**)&source);
        if (result == ALOOPER_POLL_ERROR) {
            // The looper itself is broken -- nothing more will ever arrive,
            // so give up and let leap_create() report failure.
            win->shouldClose = true;
            break;
        }
        if (source) source->process(win->app, source);
    }

    if (win->shouldClose) {
        // Destroyed before ever getting a window (rare, but possible on a
        // very fast app-switch-away-during-launch).
        free(win->pixels);
        free(win);
        leap__android_win = NULL;
        return NULL;
    }

    return win;
}

void leap_destroy(LeapWindow* win) {
    if (!win) return;
    free(win->pixels);
    if (win == leap__android_win) leap__android_win = NULL;
    free(win);
}

bool leap_poll(LeapWindow* win) {
    int events;
    struct android_poll_source* source = NULL;
    // Non-blocking: unlike the initial wait in leap_create(), once running
    // we want to return to the caller's loop every frame, not block here.
    // pollOnce() with a 0 timeout returns ALOOPER_POLL_TIMEOUT once the
    // queue is empty, which is what ends this drain loop (pollAll() used to
    // return a negative value there -- the call no longer exists in NDK r27).
    for (;;) {
        int result = ALooper_pollOnce(0, NULL, &events, (void**)&source);
        if (result == ALOOPER_POLL_TIMEOUT || result == ALOOPER_POLL_ERROR) break;
        if (source) source->process(win->app, source);
        if (win->app->destroyRequested != 0) win->shouldClose = true;
    }
    return !win->shouldClose;
}

uint32_t* leap_pixels(LeapWindow* win) { return win->pixels; }
int leap_width(LeapWindow* win) { return win->width; }
int leap_height(LeapWindow* win) { return win->height; }

void leap_present(LeapWindow* win) {
    leap__fps_overlay(win, win->pixels, win->width, win->height, leap_time());

    // Skip the actual blit while paused/windowless -- there's nowhere to
    // present to (see APP_CMD_PAUSE / APP_CMD_TERM_WINDOW above). The
    // caller's loop keeps running (leap_poll() still returns true), it
    // just won't visibly draw until resumed. This mirrors how the Win32
    // layered-window no-op or the X11 leap_set_layered() stub let the
    // caller keep running without erroring on a not-yet-supported path.
    if (win->paused || !win->hasWindow || !win->nativeWindow) return;

    // If the surface was resized (rotation, multi-window resize) since our
    // last present, pick that up now -- Android doesn't send a dedicated
    // "resize" command the way X11 sends ConfigureNotify; the buffer
    // geometry can simply change out from under us between frames.
    int curW = ANativeWindow_getWidth(win->nativeWindow);
    int curH = ANativeWindow_getHeight(win->nativeWindow);
    if (curW != win->width || curH != win->height) {
        ANativeWindow_setBuffersGeometry(win->nativeWindow, curW, curH, WINDOW_FORMAT_RGBA_8888);
        leap__android_resize_buffer(win, curW, curH);
        // This frame's pixels were sized for the old buffer; skip
        // presenting and let the caller redraw at the new size next frame.
        return;
    }

    ANativeWindow_Buffer buffer;
    if (ANativeWindow_lock(win->nativeWindow, &buffer, NULL) < 0) return;

    // ANativeWindow_Buffer rows can be padded (buffer.stride >= width), so
    // this can't be a single memcpy of the whole thing -- copy row by row.
    // Also: ANativeWindow's RGBA_8888 is byte order R,G,B,A in memory,
    // which on a little-endian device (all supported Android ABIs) reads
    // back as the same 0xAABBGGRR word order 32-bit stores would produce
    // -- NOT the 0xAARRGGBB the framebuffer format is documented as above.
    // So R and B are swapped per-pixel here to convert.
    uint32_t* dst = (uint32_t*)buffer.bits;
    for (int y = 0; y < win->height; y++) {
        uint32_t* srcRow = win->pixels + y * win->width;
        uint32_t* dstRow = dst + y * buffer.stride;
        for (int x = 0; x < win->width; x++) {
            uint32_t p = srcRow[x];
            uint32_t a = (p >> 24) & 0xFF, r = (p >> 16) & 0xFF, g = (p >> 8) & 0xFF, b = p & 0xFF;
            dstRow[x] = (a << 24) | (b << 16) | (g << 8) | r;
        }
    }

    ANativeWindow_unlockAndPost(win->nativeWindow);
}

bool leap_key_down(LeapWindow* win, int key) {
    if (key >= 0 && key < LEAP__MAX_KEYS) return win->input.keys[key];
    return false;
}

void leap_mouse_pos(LeapWindow* win, int* x, int* y) {
    if (x) *x = win->input.mouse_x;
    if (y) *y = win->input.mouse_y;
}

bool leap_mouse_down(LeapWindow* win, int button) {
    if (button >= 0 && button < 3) return win->input.mouse_buttons[button];
    return false;
}

void leap_sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

double leap_time(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (now.tv_sec - leap__start_time.tv_sec) + (now.tv_nsec - leap__start_time.tv_nsec) / 1e9;
}

void leap_set_layered(bool layered) {
    (void)layered; // no-op: Android has no per-pixel-alpha desktop compositing to hook into
}

void leap_set_click_through(bool click_through) {
    (void)click_through; // no-op: only meaningful on Windows, see the header
}

void leap_move_by(LeapWindow* win, int dx, int dy) {
    (void)win; (void)dx; (void)dy; // no-op: Android app windows aren't user-positioned
}

void leap_set_title(LeapWindow* win, const char* title) {
    (void)win; (void)title; // no-op: no titlebar on Android
}

void leap_set_icon(LeapWindow* win, int width, int height, const unsigned char* rgba) {
    (void)win; (void)width; (void)height; (void)rgba;
    // No-op: the app icon on Android is set at package level (the
    // <application android:icon=...> manifest attribute / mipmap
    // resources), not something an app changes at runtime the way a
    // taskbar icon can be swapped on desktop.
}

// True while the activity is paused (backgrounded, screen off, etc) --
// leap_present() already no-ops during this, but callers doing CPU-heavy
// work between leap_poll() and leap_present() may want to check this too
// and skip that work, since there's nothing on screen to show for it.
bool leap_android_is_paused(void) {
    return leap__android_win ? leap__android_win->paused : false;
}

// --- PIP + Toast: JNI helpers --------------------------------------------
//
// NativeActivity gives us no Java-side hooks of our own to extend, so both
// of these features work the same way: grab the JavaVM from the
// ANativeActivity struct, attach the calling thread, then call straight
// into the android.app.Activity / android.widget.Toast Java APIs via JNI.
// Everything here must run on the UI thread (Android requires it for both
// entering PIP and showing a Toast), so we post a Runnable to the
// activity's own Looper/Handler rather than call through directly --
// leap_poll()/leap_present() are typically called from the app-glue's
// native thread, not the UI thread.
//
// We implement "run this on the UI thread" via
// Activity.runOnUiThread(Runnable), and build the Runnable as a tiny
// dynamic proxy... except JNI has no clean way to synthesize a Runnable
// from pure C. Instead we reuse NativeActivity's own
// `NativeActivity.mNativeContentView`-style trick: no such trick is
// exposed publicly, so we take the simpler, well-supported route used by
// most native engines -- call back into a small Java helper class shipped
// as part of the project skeleton (LeapHelper.java, see the
// accompanying .zip), which exposes static methods safe to call directly
// from JNI and which internally take care of hopping onto the UI thread
// themselves. This keeps leap.h itself pure C/JNI with no bytecode
// generation trickery.
//
// LeapHelper is expected to expose:
//   public static boolean enterPip(Activity activity);
//   public static void showToast(Activity activity, String text);
// both static, both safe to call from any thread (they hop to the UI
// thread internally before touching any Android UI API).

static JNIEnv* leap__android_jni_env(bool* attached) {
    *attached = false;
    if (!leap_android_app || !leap_android_app->activity) return NULL;
    JavaVM* vm = leap_android_app->activity->vm;
    if (!vm) return NULL;

    JNIEnv* env = NULL;
    int getEnvResult = (*vm)->GetEnv(vm, (void**)&env, JNI_VERSION_1_6);
    if (getEnvResult == JNI_EDETACHED) {
        if ((*vm)->AttachCurrentThread(vm, &env, NULL) != 0) return NULL;
        *attached = true;
    } else if (getEnvResult != JNI_OK) {
        return NULL;
    }
    return env;
}

static void leap__android_jni_release(bool attached) {
    if (attached && leap_android_app && leap_android_app->activity) {
        JavaVM* vm = leap_android_app->activity->vm;
        if (vm) (*vm)->DetachCurrentThread(vm);
    }
}

// Find the LeapHelper class the Java side provides.
//
// FindClass() resolves names through the class loader attached to the
// *current* thread. On a thread that Android created for us (anything that
// isn't the Java UI thread, so including the NativeActivity thread this
// library runs on) there is no loader in scope, and FindClass() fails with
// ClassNotFoundException even though the class exists in the APK. The fix is
// to go through the activity's own loader: get the Activity's Class object,
// ask it for getClassLoader(), and call loadClass() on that.
static jclass leap__android_find_helper_class(JNIEnv* env) {
    if (!leap_android_app || !leap_android_app->activity) return NULL;

    jobject activity = leap_android_app->activity->clazz;
    if (!activity) return NULL;

    jclass activityClass = (*env)->GetObjectClass(env, activity);
    if (!activityClass) { (*env)->ExceptionClear(env); return NULL; }

    // Class.getClassLoader() lives on java.lang.Class, not on the subclass.
    jclass classClass = (*env)->FindClass(env, "java/lang/Class");
    if (!classClass) { (*env)->ExceptionClear(env); (*env)->DeleteLocalRef(env, activityClass); return NULL; }

    jmethodID getClassLoader = (*env)->GetMethodID(env, classClass, "getClassLoader",
        "()Ljava/lang/ClassLoader;");
    jclass classLoaderClass = (*env)->FindClass(env, "java/lang/ClassLoader");
    jmethodID loadClass = NULL;
    if (classLoaderClass) {
        loadClass = (*env)->GetMethodID(env, classLoaderClass, "loadClass",
            "(Ljava/lang/String;)Ljava/lang/Class;");
    }

    jclass helperClass = NULL;
    if (getClassLoader && classLoaderClass && loadClass) {
        jobject loader = (*env)->CallObjectMethod(env, activityClass, getClassLoader);
        if (!(*env)->ExceptionCheck(env) && loader) {
            jstring name = (*env)->NewStringUTF(env, "com.leap.LeapHelper");
            if (name) {
                // loadClass() returns a Class; it's already a jclass.
                helperClass = (jclass)(*env)->CallObjectMethod(env, loader, loadClass, name);
                (*env)->DeleteLocalRef(env, name);
            }
            (*env)->DeleteLocalRef(env, loader);
        }
        // ClassNotFoundException is thrown as a checked exception here;
        // clear it so it doesn't propagate into the caller's JNI calls and
        // let it fall through to the FindClass() attempt below.
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
            helperClass = NULL;
        }
    }

    if (classLoaderClass) (*env)->DeleteLocalRef(env, classLoaderClass);
    (*env)->DeleteLocalRef(env, classClass);
    (*env)->DeleteLocalRef(env, activityClass);

    if (helperClass) return helperClass;

    // Last resort: the original lookup. This works if we happen to be on a
    // thread FindClass() can resolve on (e.g. one the app started itself).
    helperClass = (*env)->FindClass(env, "com/leap/LeapHelper");
    if (!helperClass && (*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    return helperClass;
}

bool leap_android_enter_pip(void) {
    if (!leap_android_app || !leap_android_app->activity) return false;

    bool attached;
    JNIEnv* env = leap__android_jni_env(&attached);
    if (!env) return false;

    bool ok = false;
    jclass helperClass = leap__android_find_helper_class(env);
    if (helperClass) {
        jmethodID enterPip = (*env)->GetStaticMethodID(
            env, helperClass, "enterPip", "(Landroid/app/Activity;)Z");
        if (enterPip) {
            jobject activity = leap_android_app->activity->clazz;
            ok = (*env)->CallStaticBooleanMethod(env, helperClass, enterPip, activity);
        }
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
            ok = false;
        }
        (*env)->DeleteLocalRef(env, helperClass);
    } else {
        (*env)->ExceptionClear(env);
        LEAP__LOGE("leap_android_enter_pip: LeapHelper class not found -- "
                   "did you add LeapHelper.java from the project skeleton to your app?");
    }

    leap__android_jni_release(attached);
    return ok;
}

void leap_android_toast(const char* text) {
    if (!text || !leap_android_app || !leap_android_app->activity) return;

    bool attached;
    JNIEnv* env = leap__android_jni_env(&attached);
    if (!env) return;

    jclass helperClass = leap__android_find_helper_class(env);
    if (helperClass) {
        jmethodID showToast = (*env)->GetStaticMethodID(
            env, helperClass, "showToast", "(Landroid/app/Activity;Ljava/lang/String;)V");
        if (showToast) {
            jobject activity = leap_android_app->activity->clazz;
            jstring jtext = (*env)->NewStringUTF(env, text);
            (*env)->CallStaticVoidMethod(env, helperClass, showToast, activity, jtext);
            (*env)->DeleteLocalRef(env, jtext);
        }
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
        }
        (*env)->DeleteLocalRef(env, helperClass);
    } else {
        (*env)->ExceptionClear(env);
        LEAP__LOGE("leap_android_toast: LeapHelper class not found -- "
                   "did you add LeapHelper.java from the project skeleton to your app?");
    }

    leap__android_jni_release(attached);
}

// ============================================================================
// LINUX (Xlib)
// ============================================================================
//
// Requires linking against: -lX11 -lXrender
//
// -lXrender is not optional: the layered-window path calls XRenderFindStandardFormat(),
// XRenderFindVisualFormat(), XRenderCreatePicture(), XRenderComposite() and
// XRenderFreePicture(), so the linker needs it even if your program never calls
// leap_set_layered(). Linking with only -lX11 fails with undefined references
// to those XRender* functions. Both libraries ship with the usual X11
// development packages (libx11-dev and libxrender-dev on Debian/Ubuntu,
// libX11-devel and libXrender-devel on Fedora).
//
#else

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/extensions/Xrender.h>
#include <time.h>
#include <unistd.h>
#include <stdio.h>

struct LeapWindow {
    Display* display;
    Window window;
    GC gc;
    XImage* ximage;
    uint32_t* pixels;
    int width, height;
    bool shouldClose;
    bool layered;
    Atom wmDeleteMessage;
    // Only used when layered:
    Visual* argbVisual;
    Colormap argbColormap;
    uint32_t* premul; // premultiplied copy of pixels; this is what the XImage points at
    Pixmap pixmap;
    Picture pixmapPicture;
    Picture windowPicture;
    LeapInputState input;
};

static bool leap__layered = false;
void leap_set_layered(bool layered) { leap__layered = layered; }

void leap_set_click_through(bool click_through) {
    (void)click_through; // no-op: only meaningful on Windows, see the header
}

static struct timespec leap__start_time;
static bool leap__time_init = false;

static int leap__keysym_to_leapkey(KeySym ks) {
    switch (ks) {
        case XK_Escape: return LEAP_KEY_ESCAPE;
        case XK_Up:     return LEAP_KEY_UP;
        case XK_Down:   return LEAP_KEY_DOWN;
        case XK_Left:   return LEAP_KEY_LEFT;
        case XK_Right:  return LEAP_KEY_RIGHT;
        case XK_space:  return LEAP_KEY_SPACE;
        case XK_Return: return LEAP_KEY_ENTER;
        // Modifiers: either side maps to the same key. XLookupKeysym() is
        // called with index 0 (unshifted), so the *_L / *_R variants are what
        // actually arrive -- the plain XK_Control_L-style names are listed
        // too because a remapped keyboard can report them.
        case XK_Control_L: case XK_Control_R: return LEAP_KEY_CTRL;
        case XK_Shift_L:   case XK_Shift_R:   return LEAP_KEY_SHIFT;
        default:
            if (ks >= XK_a && ks <= XK_z) return 'A' + (ks - XK_a);
            if (ks >= XK_0 && ks <= XK_9) return '0' + (ks - XK_0);
            return -1;
    }
}

static void leap__resize_ximage(LeapWindow* win, int w, int h) {
    if (win->ximage) {
        // ximage owns win->pixels via its data pointer; free carefully.
        win->ximage->data = NULL; // prevent XDestroyImage from freeing our buffer twice
        XDestroyImage(win->ximage);
    }
    free(win->pixels);
    free(win->premul);
    win->premul = NULL;
    win->pixels = (uint32_t*)malloc((size_t)w * h * 4);
    memset(win->pixels, 0, (size_t)w * h * 4);
    if (win->layered) {
        win->premul = (uint32_t*)calloc((size_t)w * h, 4);
    }

    Visual* visual = win->layered ? win->argbVisual : DefaultVisual(win->display, DefaultScreen(win->display));
    int depth = win->layered ? 32 : DefaultDepth(win->display, DefaultScreen(win->display));
    win->ximage = XCreateImage(win->display, visual, depth, ZPixmap, 0,
        (char*)(win->layered ? win->premul : win->pixels), w, h, 32, 0);
    win->width = w;
    win->height = h;

    if (win->layered) {
        // The XImage above only ever lives off-screen in memory; for a
        // layered window we also need an on-server Pixmap of the same
        // ARGB depth to XPutImage into, and an XRender Picture wrapping
        // that pixmap so leap_present() can composite it onto the window.
        if (win->pixmapPicture) XRenderFreePicture(win->display, win->pixmapPicture);
        if (win->pixmap) XFreePixmap(win->display, win->pixmap);

        win->pixmap = XCreatePixmap(win->display, win->window, w, h, 32);
        XRenderPictFormat* fmt = XRenderFindStandardFormat(win->display, PictStandardARGB32);
        win->pixmapPicture = XRenderCreatePicture(win->display, win->pixmap, fmt, 0, NULL);
    }
}

LeapWindow* leap_create(int width, int height, const char* title) {
    if (!leap__time_init) {
        clock_gettime(CLOCK_MONOTONIC, &leap__start_time);
        leap__time_init = true;
    }

    Display* display = XOpenDisplay(NULL);
    if (!display) return NULL;

    int screen = DefaultScreen(display);
    Window root = RootWindow(display, screen);

    Visual* argbVisual = NULL;
    Colormap argbColormap = 0;
    Window window;

    if (leap__layered) {
        // Find a 32-bit-depth TrueColor visual with an alpha channel.
        // XMatchVisualInfo with depth 32 + TrueColor reliably finds this on
        // any X server with the Composite/Render extensions available,
        // which is effectively every modern one.
        XVisualInfo vinfo;
        if (!XMatchVisualInfo(display, screen, 32, TrueColor, &vinfo)) {
            // No ARGB visual available at all (very old/unusual server) --
            // fall back to creating a normal opaque window rather than
            // failing outright, same spirit as the "no compositor running"
            // case below where it just looks opaque.
            leap__layered = false;
        } else {
            argbVisual = vinfo.visual;
            argbColormap = XCreateColormap(display, root, argbVisual, AllocNone);
        }
    }

    if (leap__layered) {
        XSetWindowAttributes attrs;
        memset(&attrs, 0, sizeof(attrs));
        attrs.colormap = argbColormap;
        attrs.background_pixel = 0; // fully transparent ARGB, not "black"
        attrs.border_pixel = 0;
        attrs.override_redirect = True; // borderless: bypass the WM's own decorations entirely
        window = XCreateWindow(display, root, 0, 0, width, height, 0, 32, InputOutput,
            argbVisual, CWColormap | CWBackPixel | CWBorderPixel | CWOverrideRedirect, &attrs);
    } else {
        window = XCreateSimpleWindow(display, root, 0, 0, width, height, 0,
            BlackPixel(display, screen), BlackPixel(display, screen));
    }

    XSelectInput(display, window,
        ExposureMask | KeyPressMask | KeyReleaseMask |
        ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
        StructureNotifyMask | FocusChangeMask);

    XStoreName(display, window, title);

    if (!leap__resizable && !leap__layered) {
        XSizeHints* hints = XAllocSizeHints();
        hints->flags = PMinSize | PMaxSize;
        hints->min_width = hints->max_width = width;
        hints->min_height = hints->max_height = height;
        XSetWMNormalHints(display, window, hints);
        XFree(hints);
    }

    // override_redirect windows aren't managed by the WM, so WM_DELETE_WINDOW
    // won't be sent -- closing a layered window is left to the app itself
    // (e.g. watching for an Escape keypress) or leap_destroy() being called
    // directly, same limitation as "no visible close button" mentioned in
    // leap_set_layered()'s docs.
    Atom wmDelete = 0;
    if (!leap__layered) {
        wmDelete = XInternAtom(display, "WM_DELETE_WINDOW", False);
        XSetWMProtocols(display, window, &wmDelete, 1);
    }

    XMapWindow(display, window);
    XFlush(display);

    LeapWindow* win = (LeapWindow*)calloc(1, sizeof(LeapWindow));
    win->display = display;
    win->window = window;
    win->layered = leap__layered;
    win->argbVisual = argbVisual;
    win->argbColormap = argbColormap;
    win->gc = XCreateGC(display, window, 0, NULL);
    win->wmDeleteMessage = wmDelete;
    win->shouldClose = false;
    win->ximage = NULL;
    win->pixels = NULL;
    win->premul = NULL;
    win->pixmap = 0;
    win->pixmapPicture = 0;
    win->windowPicture = 0;
    leap__resize_ximage(win, width, height);

    if (win->layered) {
        XRenderPictFormat* fmt = XRenderFindVisualFormat(display, argbVisual);
        win->windowPicture = XRenderCreatePicture(display, window, fmt, 0, NULL);
    }

    return win;
}

void leap_destroy(LeapWindow* win) {
    if (!win) return;
    if (win->windowPicture) XRenderFreePicture(win->display, win->windowPicture);
    if (win->pixmapPicture) XRenderFreePicture(win->display, win->pixmapPicture);
    if (win->pixmap) XFreePixmap(win->display, win->pixmap);
    if (win->argbColormap) XFreeColormap(win->display, win->argbColormap);
    if (win->ximage) {
        win->ximage->data = NULL;
        XDestroyImage(win->ximage);
    }
    free(win->pixels);
    free(win->premul);
    XFreeGC(win->display, win->gc);
    XDestroyWindow(win->display, win->window);
    XCloseDisplay(win->display);
    free(win);
}

bool leap_poll(LeapWindow* win) {
    while (XPending(win->display)) {
        XEvent event;
        XNextEvent(win->display, &event);
        switch (event.type) {
            case ClientMessage:
                if (win->wmDeleteMessage && (Atom)event.xclient.data.l[0] == win->wmDeleteMessage)
                    win->shouldClose = true;
                break;
            case ConfigureNotify: {
                int w = event.xconfigure.width;
                int h = event.xconfigure.height;
                if (leap__resizable && w > 0 && h > 0 && (w != win->width || h != win->height)) {
                    leap__resize_ximage(win, w, h);
                }
                break;
            }
            case KeyPress:
            case KeyRelease: {
                KeySym ks = XLookupKeysym(&event.xkey, 0);
                int k = leap__keysym_to_leapkey(ks);
                if (k >= 0 && k < LEAP__MAX_KEYS)
                    win->input.keys[k] = (event.type == KeyPress);
                break;
            }
            case ButtonPress:
            case ButtonRelease: {
                bool down = (event.type == ButtonPress);
                if (event.xbutton.button == Button1) win->input.mouse_buttons[0] = down;
                else if (event.xbutton.button == Button3) win->input.mouse_buttons[1] = down;
                else if (event.xbutton.button == Button2) win->input.mouse_buttons[2] = down;
                break;
            }
            case MotionNotify:
                win->input.mouse_x = event.xmotion.x;
                win->input.mouse_y = event.xmotion.y;
                break;
            case FocusOut:
                // Focus left for another window, so any key-up for whatever
                // is held now is delivered elsewhere: clear instead of
                // leaving those keys stuck down.
                leap__input_clear_held(&win->input);
                break;
        }
    }
    return !win->shouldClose;
}

uint32_t* leap_pixels(LeapWindow* win) { return win->pixels; }
int leap_width(LeapWindow* win) { return win->width; }
int leap_height(LeapWindow* win) { return win->height; }

void leap_present(LeapWindow* win) {
    leap__fps_overlay(win, win->pixels, win->width, win->height, leap_time());
    if (win->layered) {
        // Push our pixel buffer into the off-screen ARGB pixmap, then let
        // XRender composite that pixmap's alpha onto the (also ARGB)
        // window Picture. PictOpSrc replaces the window's contents outright
        // rather than blending against whatever was drawn last frame --
        // same idea as clearing before redraw on the other backends, just
        // done as part of the composite instead of a separate clear step.
        // XRender's ARGB32 format is premultiplied, but the library's pixel
        // format is straight alpha, so convert into the XImage's buffer first.
        leap__premultiply(win->pixels, win->premul, (size_t)win->width * win->height);
        XPutImage(win->display, win->pixmap, win->gc, win->ximage, 0, 0, 0, 0, win->width, win->height);
        XRenderComposite(win->display, PictOpSrc, win->pixmapPicture, None, win->windowPicture,
            0, 0, 0, 0, 0, 0, win->width, win->height);
    } else {
        XPutImage(win->display, win->window, win->gc, win->ximage, 0, 0, 0, 0, win->width, win->height);
    }
    XFlush(win->display);
}

bool leap_key_down(LeapWindow* win, int key) {
    if (key >= 0 && key < LEAP__MAX_KEYS) return win->input.keys[key];
    return false;
}

void leap_mouse_pos(LeapWindow* win, int* x, int* y) {
    if (x) *x = win->input.mouse_x;
    if (y) *y = win->input.mouse_y;
}

bool leap_mouse_down(LeapWindow* win, int button) {
    if (button >= 0 && button < 3) return win->input.mouse_buttons[button];
    return false;
}

void leap_sleep_ms(int ms) { usleep((useconds_t)ms * 1000); }

double leap_time(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (now.tv_sec - leap__start_time.tv_sec) + (now.tv_nsec - leap__start_time.tv_nsec) / 1e9;
}

// Moves the window by (dx, dy) in the top-left-origin coordinate convention
// the rest of this library uses. override_redirect (layered) windows aren't
// placed by the window manager, so this just repositions the X window
// directly -- no dragging is wired up for layered X11 windows the way it is
// on Windows/macOS, so this is the primary way to reposition one.
void leap_move_by(LeapWindow* win, int dx, int dy) {
    if (!win) return;

    // XMoveWindow() takes coordinates of the window's top-left corner
    // *relative to its parent*, which under a reparenting window manager is
    // the WM's frame, not the screen. So the position has to be read back
    // the same way it will be written, and any decoration the WM wrapped
    // around us has to be accounted for:
    //
    //   1. Translate our corner to root (screen) coordinates.
    //   2. Subtract the frame extents the WM publishes in
    //      _NET_FRAME_EXTENTS (left, right, top, bottom) -- the (left, top)
    //      pair is how far the visible window sits inside its frame.
    //   3. Translate back into the parent's space and move there.
    //
    // Without the round trip, a window with a titlebar drifts by the width of
    // the decoration on every call. A WM that doesn't publish _NET_FRAME_EXTENTS
    // (or no WM at all, as for layered windows) gives extents of 0, in which
    // case this reduces to a plain root-relative move.
    Window root = RootWindow(win->display, DefaultScreen(win->display));

    int sx = 0, sy = 0;
    Window child;
    if (!XTranslateCoordinates(win->display, win->window, root, 0, 0, &sx, &sy, &child)) return;

    long frameLeft = 0, frameTop = 0;
    Atom frameExtentsAtom = XInternAtom(win->display, "_NET_FRAME_EXTENTS", True);
    if (frameExtentsAtom != None) {
        Atom actualType;
        int actualFormat;
        unsigned long nitems, bytesAfter;
        unsigned char* data = NULL;
        // The property is 4 CARDINALs: left, right, top, bottom.
        if (XGetWindowProperty(win->display, win->window, frameExtentsAtom, 0, 4, False,
                XA_CARDINAL, &actualType, &actualFormat, &nitems, &bytesAfter, &data) == Success && data) {
            if (nitems >= 4) {
                long* extents = (long*)data;
                frameLeft = extents[0];
                frameTop  = extents[2];
            }
            XFree(data);
        }
    }

    XMoveWindow(win->display, win->window, sx + dx - (int)frameLeft, sy + dy - (int)frameTop);
    XFlush(win->display);
}

void leap_set_title(LeapWindow* win, const char* title) {
    if (win->layered) return; // no titlebar to update in this mode, same as Windows/macOS
    XStoreName(win->display, win->window, title);
}

// Sets the window/taskbar icon via the _NET_WM_ICON property (EWMH), which
// is what modern Linux desktop environments (GNOME, KDE, XFCE, etc) read
// for titlebar/taskbar/alt-tab icons. The property is an array of
// uint32 CARDINALs: width, height, then width*height pixels as packed
// 0xAARRGGBB -- the same order our RGBA8 input uses, just repacked.
void leap_set_icon(LeapWindow* win, int width, int height, const unsigned char* rgba) {
    if (!win || !rgba || width <= 0 || height <= 0) return;

    size_t count = 2 + (size_t)width * height;
    // _NET_WM_ICON wants an array of `long` on the wire in Xlib's world
    // (Xlib widens CARDINAL/32 properties to `long`, even on LP64 systems).
    long* data = (long*)malloc(count * sizeof(long));
    if (!data) return;

    data[0] = width;
    data[1] = height;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const unsigned char* px = rgba + ((size_t)y * width + x) * 4;
            uint32_t argb = ((uint32_t)px[3] << 24) | ((uint32_t)px[0] << 16) |
                            ((uint32_t)px[1] << 8) | px[2];
            data[2 + (size_t)y * width + x] = (long)argb;
        }
    }

    Atom netWmIcon = XInternAtom(win->display, "_NET_WM_ICON", False);
    Atom cardinal = XInternAtom(win->display, "CARDINAL", False);
    XChangeProperty(win->display, win->window, netWmIcon, cardinal, 32,
        PropModeReplace, (unsigned char*)data, (int)count);
    XFlush(win->display);

    free(data);
}

#endif // platform selection

#endif // LEAP_IMPLEMENTATION
