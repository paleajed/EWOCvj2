// 3D LUT support for the LUT effect (LUTEffect in effect.h).
//
// A LUT is loaded from a .cube file (Adobe/Resolve, LUT_3D_SIZE) or from a Hald CLUT image (png, jpg, ...) into a
// GL_TEXTURE_3D (RGB16F, hardware trilinear filtering).  The effect pass is a small program of its own (not shader.fs):
// it reads the layer texture, applies up to two LUTs and crossfades between them, and writes the result into the
// effect's temp FBO, from where the normal effect composite (dry/wet, mask, shift) takes over, like for ISF/FFGL effects.
#ifndef LUT_H
#define LUT_H

#include <string>
#include <vector>
// only the GL types are needed here.  Do not include program.h: it has no include guard, so a second include (mixer.cpp and
// start.cpp have it before this header) declares everything twice.
#ifdef USE_GLES
#include <GLES3/gl3.h>
#else
#include <GL/glew.h>
#endif

namespace lut {

struct Lut {
    GLuint tex = 0;                  // GL_TEXTURE_3D, 0 when the file could not be loaded
    int size = 0;                    // N of the N x N x N cube
    float dmin[3] = {0.f, 0.f, 0.f}; // input domain (.cube DOMAIN_MIN / DOMAIN_MAX)
    float dmax[3] = {1.f, 1.f, 1.f};
};

// The LUT folders: dir() holds the bundled LUTs (<systemData>/LUT on Windows, usr/share/LUT in the AppImage,
// Contents/Resources/LUT in the macOS bundle), user_dir() the user's own ones (macOS ~/Library/Graphics/LUT, Linux
// ~/.ewocvj2/LUT, empty on Windows: there the bundled folder %ProgramData%/LUT is also where users drop their own LUTs,
// like for ISF and FFGL).  Both are created when missing.
std::string dir();
std::string user_dir();

// Scans both folders (subfolders too) for .cube files and Hald CLUT images (png/jpg/tif with "hald" in the name).  Done at
// startup, and by names() when that has not happened yet.
void scan();

// The LUT names for the option params of the LUT effect: "(none)" (the identity LUT) first, then every LUT found by scan()
// sorted by name (the file path relative to its folder, without extension).
const std::vector<std::string> &names();

// the LUT with this name, loaded on first use; nullptr for "(none)" and for names that are not (or no longer) there
const Lut *load_named(const std::string &name);

// returns the LUT in the file, loading it the first time (the result, also a failed load, is cached by path).
// nullptr for an empty path or a file that could not be loaded.  Needs the GL context of the render thread.
const Lut *load(const std::string &path);

// Draws intex through the LUTs into the framebuffer that is bound (w x h).  A null LUT stands for the identity LUT, so
// with lut1 null and lut2 set, crossfade fades from the original picture into lut2.
//   result = mix(mix(c, lut1(c), intensity1), mix(c, lut2(c), intensity2), crossfade)
// Input above 1.0 (HDR) is divided by its brightest channel before the lookup and multiplied back afterwards.
// Leaves the program, vertex array and texture units 8/9 changed: the caller restores the program it uses.
void render(GLuint intex, int w, int h, const Lut *lut1, const Lut *lut2, float intensity1, float intensity2,
            float crossfade);

}

#endif // LUT_H
