#include "HdrPresent.h"

#if defined(_WIN32) && !defined(USE_GLES)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "GL/glew.h"
#include "GL/wglew.h"

#include <d3d11.h>
#include <dxgi1_4.h>

#include <atomic>
#include <cstdio>
#include <cwchar>
#include <string>
#include <vector>

namespace {

// ---- the control window's canvas as "framebuffer 0" -------------------------------------------

SDL_GLContext screenContext = nullptr;
SDL_Window *screenWindow = nullptr;
GLuint screenCanvas = 0;
PFNGLBINDFRAMEBUFFERPROC realBindFramebuffer = nullptr;

bool screen_here() {
    return screenCanvas && SDL_GL_GetCurrentContext() == screenContext && SDL_GL_GetCurrentWindow() == screenWindow;
}

// stands in for glBindFramebuffer (GLEW's function pointer), so that every bind of 0 is caught
void GLAPIENTRY bind_framebuffer(GLenum target, GLuint fbo) {
    if (fbo == 0 && screen_here()) fbo = screenCanvas;
    realBindFramebuffer(target, fbo);
}

// ---- Windows' SDR white -----------------------------------------------------------------------

// for HdrPresent::reference_nits(): SDR white as last seen by the control window and by an output, 0 = not yet
std::atomic<float> controlNits{0.0f}, outputNits{0.0f};

// SDR white of the display the window is on, in scRGB units (1.0 = 80 nits); 0 when HDR is off there.
// Asked from Windows itself: SDL's window property can stay that of another display.
float sdr_white(HWND window) {
    MONITORINFOEXW monitor = {};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) return 0.0f;
    UINT32 npaths = 0, nmodes = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &npaths, &nmodes) != ERROR_SUCCESS) return 0.0f;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(npaths);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(nmodes);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &npaths, paths.data(), &nmodes, modes.data(), nullptr) !=
        ERROR_SUCCESS) return 0.0f;
    for (UINT32 i = 0; i < npaths; i++) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source = {};
        source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        source.header.size = sizeof(source);
        source.header.adapterId = paths[i].sourceInfo.adapterId;
        source.header.id = paths[i].sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS ||
            wcscmp(source.viewGdiDeviceName, monitor.szDevice) != 0) continue;
        DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO color = {};
        color.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO;
        color.header.size = sizeof(color);
        color.header.adapterId = paths[i].targetInfo.adapterId;
        color.header.id = paths[i].targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&color.header) != ERROR_SUCCESS || !color.advancedColorEnabled) return 0.0f;
        DISPLAYCONFIG_SDR_WHITE_LEVEL white = {};
        white.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL;
        white.header.size = sizeof(white);
        white.header.adapterId = paths[i].targetInfo.adapterId;
        white.header.id = paths[i].targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&white.header) != ERROR_SUCCESS) return 0.0f;
        return white.SDRWhiteLevel / 1000.0f;
    }
    return 0.0f;
}

const char *VS = R"(#version 330 core
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// sRGB encoded (values above 1.0 continue the curve) -> linear scRGB.  The canvas has row 0 at the
// bottom, Direct3D's texture has it at the top.
const char *FS = R"(#version 330 core
uniform sampler2D canvas;
uniform float sdrWhite;
uniform int height;
out vec4 FragColor;
void main() {
    vec3 c = max(texelFetch(canvas, ivec2(int(gl_FragCoord.x), height - 1 - int(gl_FragCoord.y)), 0).rgb, 0.0);
    vec3 lin = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
    FragColor = vec4(lin * sdrWhite, 1.0);
}
)";

template <class T> void drop(T *&p) {
    if (p) p->Release();
    p = nullptr;
}

GLuint make_program() {
    GLuint program = glCreateProgram();
    const GLenum types[2] = {GL_VERTEX_SHADER, GL_FRAGMENT_SHADER};
    const char *sources[2] = {VS, FS};
    for (int i = 0; i < 2; i++) {
        GLuint s = glCreateShader(types[i]);
        glShaderSource(s, 1, &sources[i], nullptr);
        glCompileShader(s);
        glAttachShader(program, s);
        glDeleteShader(s);
    }
    glLinkProgram(program);
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

}

struct HdrPresent::Impl {
    HWND parent = nullptr;
    HWND child = nullptr;
    SDL_Window *window = nullptr;
    bool screen = false;                 // the control window (make_screen)
    GLuint depth = 0;                    // ... whose canvas also needs a depth buffer
    float white = 1.0f;                  // SDR white of the display it is on
    int whiteAge = 0;                    // presents since that was asked
    ID3D11Device *device = nullptr;
    ID3D11DeviceContext *context = nullptr;
    IDXGISwapChain3 *chain = nullptr;
    ID3D11Texture2D *back = nullptr;
    ID3D11Texture2D *shared = nullptr;

    // OpenGL side, made in the render thread
    HANDLE interop = nullptr;
    HANDLE object = nullptr;
    GLuint program = 0, vao = 0;
    GLuint canvas = 0, canvasfbo = 0;
    GLuint target = 0, targetfbo = 0;
    GLint sdrWhiteLoc = -1, heightLoc = -1;
    int w = 0, h = 0;
    bool failed = false;

    bool fail(const char *what) {
        printf("HDR output: %s failed (0x%08lX), this window stays SDR\n", what, GetLastError());
        failed = true;
        release_targets();
        ShowWindowAsync(child, SW_HIDE);        // uncover the OpenGL window
        return false;
    }

    void release_targets() {
        if (object) wglDXUnregisterObjectNV(interop, object);
        object = nullptr;
        if (target) glDeleteTextures(1, &target);
        if (targetfbo) glDeleteFramebuffers(1, &targetfbo);
        if (canvas) glDeleteTextures(1, &canvas);
        if (canvasfbo) glDeleteFramebuffers(1, &canvasfbo);
        if (depth) glDeleteRenderbuffers(1, &depth);
        if (screen) screenCanvas = 0;
        target = targetfbo = canvas = canvasfbo = depth = 0;
        drop(shared);
        w = h = 0;
    }

    // canvas, shared texture and swapchain buffers of the window's current size
    bool make_targets(int width, int height) {
        release_targets();
        drop(back);
        context->ClearState();
        context->Flush();
        if (FAILED(chain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0))) return fail("ResizeBuffers");
        if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&back)))) return fail("GetBuffer");

        D3D11_TEXTURE2D_DESC td = {};
        td.Width = width;
        td.Height = height;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device->CreateTexture2D(&td, nullptr, &shared))) return fail("CreateTexture2D");

        GLint otex = 0, ofbo = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &otex);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &ofbo);
        glGenTextures(1, &canvas);
        glBindTexture(GL_TEXTURE_2D, canvas);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, width, height);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindTexture(GL_TEXTURE_2D, otex);
        glGenFramebuffers(1, &canvasfbo);
        glBindFramebuffer(GL_FRAMEBUFFER, canvasfbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, canvas, 0);
        if (screen) {
            // the interface is drawn with a depth test
            GLint orb = 0;
            glGetIntegerv(GL_RENDERBUFFER_BINDING, &orb);
            glGenRenderbuffers(1, &depth);
            glBindRenderbuffer(GL_RENDERBUFFER, depth);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
            glBindRenderbuffer(GL_RENDERBUFFER, orb);
            const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
            glClearBufferfv(GL_COLOR, 0, black);
        }

        glGenTextures(1, &target);
        object = wglDXRegisterObjectNV(interop, shared, target, GL_TEXTURE_2D, WGL_ACCESS_WRITE_DISCARD_NV);
        if (!object) return fail("wglDXRegisterObjectNV");
        if (!wglDXLockObjectsNV(interop, 1, &object)) return fail("wglDXLockObjectsNV");
        glGenFramebuffers(1, &targetfbo);
        glBindFramebuffer(GL_FRAMEBUFFER, targetfbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);
        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        wglDXUnlockObjectsNV(interop, 1, &object);
        glBindFramebuffer(GL_FRAMEBUFFER, ofbo);
        if (status != GL_FRAMEBUFFER_COMPLETE) return fail("drawing into the shared texture");
        w = width;
        h = height;
        if (screen) screenCanvas = canvasfbo;
        return true;
    }
};

HdrPresent *HdrPresent::attach(SDL_Window *window, SDL_DisplayID display) {
    if (!window) return nullptr;
    if (!SDL_GetBooleanProperty(SDL_GetDisplayProperties(display), SDL_PROP_DISPLAY_HDR_ENABLED_BOOLEAN, false)) {
        printf("HDR output: the display is not in HDR mode, this window stays SDR\n");
        return nullptr;
    }
    if (!wglDXOpenDeviceNV || !wglDXRegisterObjectNV || !wglDXLockObjectsNV) {
        printf("HDR output: the graphics driver has no WGL_NV_DX_interop\n");
        return nullptr;
    }

    HdrPresent *self = new HdrPresent;
    self->d = new Impl;
    Impl &d = *self->d;
    d.window = window;
    d.parent = (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER,
                                            nullptr);
    auto give_up = [&](const char *what) -> HdrPresent* {
        printf("HDR output: %s failed, this window stays SDR\n", what);
        delete self;
        return nullptr;
    };
    if (!d.parent) return give_up("getting the window handle");

    // a disabled child: mouse input goes to the window under it, as before
    static ATOM atom = 0;
    if (!atom) {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"EWOCvj2 HDR";
        atom = RegisterClassW(&wc);
    }
    RECT rc = {};
    GetClientRect(d.parent, &rc);
    d.child = CreateWindowExW(WS_EX_NOPARENTNOTIFY, L"EWOCvj2 HDR", L"", WS_CHILD | WS_VISIBLE | WS_DISABLED, 0, 0,
                              rc.right, rc.bottom, d.parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!d.child) return give_up("creating the child window");

    IDXGIFactory2 *factory = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return give_up("CreateDXGIFactory1");
    // the adapter OpenGL renders on
    const std::string renderer = (const char*)glGetString(GL_RENDERER);
    IDXGIAdapter1 *adapter = nullptr, *found = nullptr;
    for (UINT i = 0; !found && factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; i++) {
        DXGI_ADAPTER_DESC1 ad;
        adapter->GetDesc1(&ad);
        char name[256] = {0};
        WideCharToMultiByte(CP_UTF8, 0, ad.Description, -1, name, sizeof(name) - 1, nullptr, nullptr);
        if (renderer.find(name) != std::string::npos) found = adapter;
        else adapter->Release();
    }
    HRESULT hr = D3D11CreateDevice(found, found ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                   D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &d.device,
                                   nullptr, &d.context);
    drop(found);
    IDXGISwapChain1 *chain = nullptr;
    if (SUCCEEDED(hr)) {
        DXGI_SWAP_CHAIN_DESC1 sd = {};
        sd.Width = rc.right > 0 ? rc.right : 1;
        sd.Height = rc.bottom > 0 ? rc.bottom : 1;
        sd.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = 2;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        hr = factory->CreateSwapChainForHwnd(d.device, d.child, &sd, nullptr, nullptr, &chain);
        if (SUCCEEDED(hr)) factory->MakeWindowAssociation(d.child, DXGI_MWA_NO_ALT_ENTER);
    }
    factory->Release();
    if (SUCCEEDED(hr)) hr = chain->QueryInterface(IID_PPV_ARGS(&d.chain));
    drop(chain);
    if (SUCCEEDED(hr)) hr = d.chain->SetColorSpace1(DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709);
    if (FAILED(hr)) return give_up("setting up the HDR swapchain");
    printf("HDR output: on\n");
    return self;
}

HdrPresent::~HdrPresent() {
    if (!d) return;
    drop(d->back);
    drop(d->shared);
    drop(d->chain);
    drop(d->context);
    drop(d->device);
    if (d->child) DestroyWindow(d->child);      // (already gone if the parent was destroyed first)
    delete d;
}

bool HdrPresent::begin() {
    if (d->failed) return false;
    RECT rc = {};
    if (!GetClientRect(d->parent, &rc) || rc.right <= 0 || rc.bottom <= 0) return false;
    if (!d->interop) {
        d->interop = wglDXOpenDeviceNV(d->device);
        if (!d->interop) return d->fail("wglDXOpenDeviceNV");
        d->program = make_program();
        if (!d->program) return d->fail("the conversion shader");
        d->sdrWhiteLoc = glGetUniformLocation(d->program, "sdrWhite");
        d->heightLoc = glGetUniformLocation(d->program, "height");
        glGenVertexArrays(1, &d->vao);
    }
    if (rc.right != d->w || rc.bottom != d->h) {
        // async: the window belongs to the main thread, which must not be waited for here
        SetWindowPos(d->child, nullptr, 0, 0, rc.right, rc.bottom,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
        if (!d->make_targets(rc.right, rc.bottom)) return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, d->canvasfbo);
    return true;
}

void HdrPresent::present() {
    if (d->failed || !d->w) return;
    if (!wglDXLockObjectsNV(d->interop, 1, &d->object)) {
        d->fail("wglDXLockObjectsNV");
        return;
    }
    // the caller's program, vertex array and texture stay as they were
    GLint oprogram = 0, ovao = 0, oactive = 0, otex = 0, oviewport[4];
    glGetIntegerv(GL_CURRENT_PROGRAM, &oprogram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &ovao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &oactive);
    glGetIntegerv(GL_VIEWPORT, oviewport);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &otex);
    // whatever the caller left on must not touch the conversion
    const GLboolean oblend = glIsEnabled(GL_BLEND), oscissor = glIsEnabled(GL_SCISSOR_TEST),
                    odepth = glIsEnabled(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    if (d->whiteAge-- <= 0) {
        const float white = sdr_white(d->parent);
        d->white = white > 0.0f ? white : 1.0f;
        (d->screen ? controlNits : outputNits) = white * 80.0f;
        d->whiteAge = 60;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, d->targetfbo);
    glViewport(0, 0, d->w, d->h);
    glUseProgram(d->program);
    glUniform1i(glGetUniformLocation(d->program, "canvas"), 0);
    glUniform1f(d->sdrWhiteLoc, d->white);
    glUniform1i(d->heightLoc, d->h);
    glBindTexture(GL_TEXTURE_2D, d->canvas);
    glBindVertexArray(d->vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    if (oblend) glEnable(GL_BLEND);
    if (oscissor) glEnable(GL_SCISSOR_TEST);
    if (odepth) glEnable(GL_DEPTH_TEST);
    glBindTexture(GL_TEXTURE_2D, otex);
    glActiveTexture(oactive);
    glBindVertexArray(ovao);
    glUseProgram(oprogram);
    glViewport(oviewport[0], oviewport[1], oviewport[2], oviewport[3]);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    wglDXUnlockObjectsNV(d->interop, 1, &d->object);

    d->context->CopyResource(d->back, d->shared);
    d->chain->Present(d->screen ? 0 : 1, 0);
}

bool HdrPresent::failed() const { return d->failed; }

float HdrPresent::reference_nits() {
    const float control = controlNits, output = outputNits;
    return control > 0.0f ? control : output > 0.0f ? output : 203.0f;
}

void HdrPresent::make_screen(SDL_GLContext context) {
    d->screen = true;
    screenContext = context;
    screenWindow = d->window;
    if (!realBindFramebuffer) {
        realBindFramebuffer = __glewBindFramebuffer;
        __glewBindFramebuffer = bind_framebuffer;
    }
}

bool HdrPresent::on_canvas() {
    if (!screen_here()) return false;
    GLint bound = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &bound);
    return (GLuint)bound == screenCanvas;
}

void HdrPresent::release_gl() {
    if (!d->interop) return;
    d->release_targets();
    if (d->program) glDeleteProgram(d->program);
    if (d->vao) glDeleteVertexArrays(1, &d->vao);
    d->program = d->vao = 0;
    wglDXCloseDeviceNV(d->interop);
    d->interop = nullptr;
}

#else   // no HDR output here

struct HdrPresent::Impl {};
HdrPresent *HdrPresent::attach(SDL_Window *, SDL_DisplayID) { return nullptr; }
HdrPresent::~HdrPresent() {}
bool HdrPresent::begin() { return false; }
void HdrPresent::present() {}
void HdrPresent::release_gl() {}
void HdrPresent::make_screen(SDL_GLContext) {}
bool HdrPresent::failed() const { return true; }
float HdrPresent::reference_nits() { return 203.0f; }
bool HdrPresent::on_canvas() { return false; }

#endif
