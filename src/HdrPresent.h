// HdrPresent: showing an OpenGL picture on an HDR display (Windows).
//
// Windows OpenGL has no dependable HDR output, so the picture is drawn into a float canvas, converted
// into a texture shared with Direct3D 11 (WGL_NV_DX_interop2) and presented through a scRGB flip-model
// swapchain.  The swapchain sits on a child window covering the SDL window, which itself (and its
// OpenGL context) stays as it is.  The canvas holds what a window holds: sRGB encoded values, 1.0 =
// Windows' SDR white, with room above that for HDR.
#ifndef HDRPRESENT_H
#define HDRPRESENT_H

#include <SDL3/SDL.h>

class HdrPresent {
public:
    // Main thread, with an OpenGL context current.  nullptr when the display is not in HDR mode or
    // something is missing: the window is then drawn as usual.
    static HdrPresent *attach(SDL_Window *window, SDL_DisplayID display);
    ~HdrPresent();          // main thread, after release_gl()

    // Render thread, in the context that draws.  begin() binds the canvas (the size of the window) as
    // the framebuffer; false: draw into the window as usual.  present() replaces SDL_GL_SwapWindow().
    bool begin();
    void present();
    void release_gl();
    // has something gone wrong for good?  Then swap the OpenGL window as without HDR.
    bool failed() const;

    // For the control window, whose code draws to "framebuffer 0" all over the place: from here on, in
    // `context` with this window current, binding 0 binds the canvas.  Call once, then begin().  Such a
    // window is presented without waiting for vsync (the main loop paces itself).
    void make_screen(SDL_GLContext context);
    // Is the canvas standing in for the screen here?  (glDrawBuffer(GL_BACK) is then an error)
    static bool on_canvas();

    // The nits that 1.0 in the working space stands for when HDR video is converted: Windows' SDR white of the
    // control window's display (else an output's), so that HDR comes out at the file's own levels.  203 while
    // no HDR display has been presented to.
    static float reference_nits();

private:
    HdrPresent() = default;
    struct Impl;
    Impl *d = nullptr;
};

#endif
