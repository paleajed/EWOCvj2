// HDR versions of bundled ISF shaders, made when they are loaded with HDR output on.
//
// The files stay as they are (they are standard ISF, usable in other programs and in 8 bit mode).  With HDR output the
// pictures can hold values above 1.0, which several shaders clip, invert into negative values or quantize wrongly.
// Each patch is one replacement in the fragment source of one shader, found by name (the file name without .fs).
//
// "hdrM" in the patches is the brightest channel of the input pixel (at least 1): a shader that only knows 0..1 is run on
// the pixel divided by it and the result is multiplied again, so that highlights keep their colour and brightness.
//
// In patterns a space matches any amount of spaces and tabs (also none).  A pattern that is not found is reported.
#ifndef ISFHDRPATCHES_H
#define ISFHDRPATCHES_H

#include <string>
#include <iostream>

struct IsfHdrPatch {
    const char *shader;
    const char *from;
    const char *to;
};

#define HDRM(var) "float hdrM = max(1.0, max(" var ".r, max(" var ".g, " var ".b))); " var ".rgb /= hdrM; "

static const IsfHdrPatch isf_hdr_patches[] = {
    // ---- normalized: the shader works on 0..1, the highlight is put back afterwards
    {"Color Controls", "vec4 tmpColorA = IMG_THIS_PIXEL(inputImage);",
                       "vec4 tmpColorA = IMG_THIS_PIXEL(inputImage); " HDRM("tmpColorA")},
    {"Color Controls", "gl_FragColor = clamp(tmpColorA, 0.0, 1.0);",
                       "gl_FragColor = clamp(tmpColorA, 0.0, 1.0); gl_FragColor.rgb *= hdrM;"},
    {"Color Levels",   "vec4 tmpColor = IMG_THIS_PIXEL(inputImage);",
                       "vec4 tmpColor = IMG_THIS_PIXEL(inputImage); " HDRM("tmpColor")},
    {"Color Levels",   "gl_FragColor = clamp(tmpColor, 0.0, 1.0);",
                       "gl_FragColor = clamp(tmpColor, 0.0, 1.0); if (!levelsMode) gl_FragColor.rgb *= hdrM;"},
    {"LGG",            "vec4 color = IMG_THIS_PIXEL(inputImage);",
                       "vec4 color = IMG_THIS_PIXEL(inputImage); " HDRM("color")},
    {"LGG",            "gl_FragColor = color;", "gl_FragColor = color; gl_FragColor.rgb *= hdrM;"},
    {"Sepia Tone",     "vec4 rawColor = IMG_THIS_PIXEL(inputImage);",
                       "vec4 rawColor = IMG_THIS_PIXEL(inputImage); " HDRM("rawColor")},
    {"Sepia Tone",     "gl_FragColor = sepia;", "gl_FragColor = sepia; gl_FragColor.rgb *= hdrM;"},
    {"Posterize",      "vec4 c = IMG_THIS_PIXEL(inputImage);",
                       "vec4 c = IMG_THIS_PIXEL(inputImage); " HDRM("c")},
    {"Posterize",      "c.rgb = pow(c.rgb, vec3(1.0/gamma));", "c.rgb = pow(c.rgb, vec3(1.0/gamma)) * hdrM;"},
    {"Toon",           "color = floor((qLevel * color)) / qLevel;",
                       HDRM("color") "color = floor((qLevel * color)) / qLevel; color.rgb *= hdrM;"},
    {"Luminance Posterize", "tmpColor.xyz = rgb2hsv(srcPixel.rgb);",
                       "tmpColor.xyz = rgb2hsv(srcPixel.rgb); float hdrV = max(1.0, tmpColor.z); tmpColor.z /= hdrV;"},
    {"Luminance Posterize", "tmpColor.z = numOfLevels*(1.0/(levels-1.0));",
                       "tmpColor.z = numOfLevels*(1.0/(levels-1.0)) * hdrV;"},

    // ---- invert: above white there is nothing left to invert, black instead of negative values (which feedback keeps)
    {"Color Invert",   "gl_FragColor = vec4(1.0-srcPixel.r, 1.0-srcPixel.g, 1.0-srcPixel.b, srcPixel.a);",
                       "gl_FragColor = vec4(max(vec3(1.0)-srcPixel.rgb, 0.0), srcPixel.a);"},
    {"RGB Invert",     "srcPixel.r = 1.0-srcPixel.r;", "srcPixel.r = max(1.0-srcPixel.r, 0.0);"},
    {"RGB Invert",     "srcPixel.g = 1.0-srcPixel.g;", "srcPixel.g = max(1.0-srcPixel.g, 0.0);"},
    {"RGB Invert",     "srcPixel.b = 1.0-srcPixel.b;", "srcPixel.b = max(1.0-srcPixel.b, 0.0);"},
    {"Strobe",         "vec4(1.0-srcPixel.r, 1.0-srcPixel.g, 1.0-srcPixel.b, srcPixel.a)",
                       "vec4(max(vec3(1.0)-srcPixel.rgb, 0.0), srcPixel.a)"},
    {"Stylize Glitch", "returnMe.rgb = 1.0 - returnMe.rgb;", "returnMe.rgb = max(1.0 - returnMe.rgb, 0.0);"},
    {"Zooming Feedback", "feedbackPixelColor.rgb = 1.0 - feedbackPixelColor.rgb;",
                       "feedbackPixelColor.rgb = max(1.0 - feedbackPixelColor.rgb, 0.0);"},

    // ---- ceilings at 1.0 become ceilings at 8.0 (the program itself caps at 6)
    {"Glow",           "min((final * original), 1.0)", "min((final * original), 8.0)"},
    {"Glow",           "min((tmpColorA + tmpColorA * original), 1.0)", "min((tmpColorA + tmpColorA * original), 8.0)"},
    {"Glow-Fast",      "min((final*original),1.0)", "min((final*original),8.0)"},
    {"Glow-Fast",      "min((tmpColorA + tmpColorA * original), 1.0)", "min((tmpColorA + tmpColorA * original), 8.0)"},
    {"Long Exposure",  "resultPixel = clamp(resultPixel,0.0,1.0);", "resultPixel = clamp(resultPixel,0.0,8.0);"},

    // ---- square root of a negative number
    {"Stereo Viewer",  "return 1.0 - sqrt(1.0 - c);", "return 1.0 - sqrt(max(1.0 - c, 0.0));"},
};

// pattern at src[pos]?  returns the length matched in src, or -1
static inline long isf_patch_match(const std::string &src, size_t pos, const char *pat) {
    size_t i = pos;
    for (const char *p = pat; *p; p++) {
        if (*p == ' ') {
            while (i < src.size() && (src[i] == ' ' || src[i] == '\t')) i++;
        }
        else {
            if (i >= src.size() || src[i] != *p) return -1;
            i++;
        }
    }
    return (long)(i - pos);
}

// the patches of one shader applied to its fragment source; every pattern is replaced where it first occurs
static inline std::string isf_hdr_patch(const std::string &name, const std::string &source, int *applied = nullptr) {
    std::string src = source;
    int count = 0;
    for (const IsfHdrPatch &patch : isf_hdr_patches) {
        if (name != patch.shader) continue;
        bool found = false;
        for (size_t pos = src.find(patch.from[0]); pos != std::string::npos; pos = src.find(patch.from[0], pos + 1)) {
            const long len = isf_patch_match(src, pos, patch.from);
            if (len < 0) continue;
            src.replace(pos, (size_t)len, patch.to);
            found = true;
            count++;
            break;
        }
        if (!found) std::cerr << "ISF HDR patch not applied to " << name << ": " << patch.from << std::endl;
    }
    if (applied) *applied = count;
    return src;
}

#endif
