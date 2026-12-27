#pragma once
#include <SDL2/SDL.h>
#include <cstdio>

namespace store {
namespace video {

// The UI uses a fixed coordinate system, independent of the output surface.
constexpr int logical_width = 1920;
constexpr int logical_height = 1080;

struct Output {
    int width;
    int height;
    const char* source;
};

inline bool valid_mode(const SDL_DisplayMode& m) {
    // Limit allocations if a driver reports zero or corrupt dimensions.
    return m.w >= 320 && m.h >= 240 && m.w <= 4096 && m.h <= 2160;
}

inline Output output_mode() {
    SDL_DisplayMode m{};
    if (SDL_GetCurrentDisplayMode(0, &m) == 0 && valid_mode(m))
        return {m.w, m.h, "current"};
    m = SDL_DisplayMode{};
    if (SDL_GetDesktopDisplayMode(0, &m) == 0 && valid_mode(m))
        return {m.w, m.h, "desktop"};
    // Same default as the OpenOrbis video driver. Keep the explicit origin
    // even on this fallback so a smaller framebuffer cannot wrap x or y.
    return {logical_width, logical_height, "fallback"};
}

using Trace = void (*)(const char*, const char*);

inline SDL_Window* create_window(Trace trace) {
    const Output o = output_mode();
    char msg[100];
    std::snprintf(msg, sizeof(msg), "%s %dx%d", o.source, o.width, o.height);
    trace("VIDEO_MODE", msg);
    // SDL_WINDOWPOS_UNDEFINED centres a full-HD window offscreen at 720p.
    // The PS4 backend interprets negative offsets as large unsigned values.
    return SDL_CreateWindow("PSXPloits Store", 0, 0, o.width, o.height, 0);
}

inline bool configure(SDL_Window* window, SDL_Surface* surface,
                      SDL_Renderer* renderer, Trace trace) {
    int x = 0, y = 0;
    SDL_GetWindowPosition(window, &x, &y);
    char msg[144];
    std::snprintf(msg, sizeof(msg), "surface=%dx%d origin=%d,%d logical=%dx%d",
                  surface->w, surface->h, x, y, logical_width, logical_height);
    trace("VIDEO_SURFACE", msg);
    if (SDL_RenderSetLogicalSize(renderer, logical_width, logical_height) != 0) {
        trace("SDL_SCALE_FAILED", SDL_GetError());
        return false;
    }
    return true;
}

class Presenter {
    bool first = true;
    bool failed = false;
public:
    void present(SDL_Window* window, SDL_Renderer* renderer, Trace trace) {
        SDL_RenderPresent(renderer);
        if (SDL_UpdateWindowSurface(window) != 0) {
            // Retry on a subsequent redraw. Avoid fsync on every failed frame.
            if (!failed) trace("SDL_UPDATE_FAILED", SDL_GetError());
            failed = true;
            return;
        }
        if (failed) trace("SDL_UPDATE_RECOVERED", nullptr);
        if (first) trace("FIRST_FRAME_PRESENTED", nullptr);
        failed = false;
        first = false;
    }
};

} // namespace video
} // namespace store
