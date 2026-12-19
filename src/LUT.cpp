// same windows.h set-up as ISFLoader.cpp / effect.h, and glew.h before program.h's gl.h
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "LUT.h"
#include "program.h"
#include "ImageLoader.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <locale>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace lut {

namespace {

const GLint LUT_UNIT1 = 8;   // texture units of the two 3D textures (the picture is on unit 0)
const GLint LUT_UNIT2 = 9;

// ---- loading --------------------------------------------------------------------------------------------------------

// Adobe/Resolve .cube: red index runs fastest, then green, then blue, which is the order of a GL 3D texture upload.
bool parse_cube(const std::string &path, std::vector<float> &data, Lut &out) {
    std::ifstream file{std::filesystem::path(path)};
    if (!file) return false;
    int n = 0;
    std::string line;
    while (std::getline(file, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ' || line.back() == '\t'))
            line.pop_back();
        size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos || line[first] == '#') continue;
        line = line.substr(first);

        std::istringstream ss(line);
        ss.imbue(std::locale::classic());
        if (std::isalpha((unsigned char)line[0])) {
            std::string key;
            ss >> key;
            if (key == "LUT_3D_SIZE") {
                ss >> n;
                if (n < 2 || n > 129) return false;
                data.reserve((size_t)n * n * n * 3);
            } else if (key == "LUT_1D_SIZE") {
                std::cerr << "LUT: 1D LUTs are not supported: " << path << std::endl;
                return false;
            } else if (key == "DOMAIN_MIN") {
                ss >> out.dmin[0] >> out.dmin[1] >> out.dmin[2];
            } else if (key == "DOMAIN_MAX") {
                ss >> out.dmax[0] >> out.dmax[1] >> out.dmax[2];
            }
            continue;   // TITLE and unknown keywords
        }
        float r, g, b;
        if (ss >> r >> g >> b) {
            data.push_back(r);
            data.push_back(g);
            data.push_back(b);
        }
    }
    if (n < 2 || data.size() != (size_t)n * n * n * 3) {
        std::cerr << "LUT: " << path << " does not hold a complete LUT_3D_SIZE " << n << " table" << std::endl;
        return false;
    }
    out.size = n;
    return true;
}

// Hald CLUT image: a square picture of side level^3 that holds a cube of size level^2, in the same index order.
bool parse_hald(const std::string &path, std::vector<float> &data, Lut &out) {
    int w = 0, h = 0;
    std::vector<uint8_t> px = ImageLoader::loadImageRGBA(path, &w, &h);
    if (px.empty() || w != h || w < 8) return false;
    int level = (int)std::lround(std::cbrt((double)w));
    if (level * level * level != w) {
        std::cerr << "LUT: " << path << " is not a Hald CLUT (side must be level^3)" << std::endl;
        return false;
    }
    const int n = level * level;
    const size_t count = (size_t)n * n * n;
    data.resize(count * 3);
    for (size_t i = 0; i < count; i++) {
        data[i * 3 + 0] = px[i * 4 + 0] / 255.0f;
        data[i * 3 + 1] = px[i * 4 + 1] / 255.0f;
        data[i * 3 + 2] = px[i * 4 + 2] / 255.0f;
    }
    out.size = n;
    return true;
}

GLuint make_texture(int n, const std::vector<float> &data) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glActiveTexture(GL_TEXTURE0 + LUT_UNIT1);
    glBindTexture(GL_TEXTURE_3D, tex);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);   // the data comes from memory, not from a PBO left bound by a texture upload
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGB16F, n, n, n, 0, GL_RGB, GL_FLOAT, data.data());
    glBindTexture(GL_TEXTURE_3D, 0);
    glActiveTexture(GL_TEXTURE0);
    return tex;
}

std::string lowercase_extension(const std::string &path) {
    std::string ext = std::filesystem::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return ext;
}

// ---- the effect pass -------------------------------------------------------------------------------------------------

#ifdef USE_GLES
const char *SHADER_HEADER = "#version 300 es\nprecision highp float;\nprecision highp sampler2D;\nprecision highp sampler3D;\n";
#else
const char *SHADER_HEADER = "#version 330 core\n";
#endif

// one triangle over the whole target; texture coordinate = (position + 1) / 2, so the picture is not flipped
const char *VS = R"(
out vec2 uv;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

const char *FS = R"(
in vec2 uv;
out vec4 FragColor;
uniform sampler2D src;
uniform sampler3D lut1;
uniform sampler3D lut2;
uniform int has1;
uniform int has2;
uniform vec3 min1;
uniform vec3 scale1;
uniform vec3 min2;
uniform vec3 scale2;
uniform float size1;
uniform float size2;
uniform float intensity1;
uniform float intensity2;
uniform float crossfade;

vec3 lookup(sampler3D t, vec3 c, vec3 mn, vec3 sc, float n) {
    vec3 q = clamp((c - mn) * sc, 0.0, 1.0);
    // the table values sit in the middle of the texels
    return texture(t, q * ((n - 1.0) / n) + 0.5 / n).rgb;
}

void main() {
    vec4 s = texture(src, uv);
    // HDR: a LUT only knows 0..1, so look up the colour divided by its brightest channel and multiply it back
    float m = max(1.0, max(s.r, max(s.g, s.b)));
    vec3 c = max(s.rgb, vec3(0.0)) / m;
    vec3 a = c;
    vec3 b = c;
    if (has1 != 0) a = lookup(lut1, c, min1, scale1, size1);
    if (has2 != 0) b = lookup(lut2, c, min2, scale2, size2);
    a = mix(c, a, intensity1);
    b = mix(c, b, intensity2);
    FragColor = vec4(mix(a, b, crossfade) * m, s.a);
}
)";

GLuint program = 0;
// VAOs are not shared between GL contexts (the output windows draw on their own): one per thread, made on first use
thread_local GLuint vao = 0;
bool program_failed = false;
struct Locations {
    GLint src, lut1, lut2, has1, has2, min1, scale1, min2, scale2, size1, size2, intensity1, intensity2, crossfade;
} loc;

GLuint compile(GLenum type, const char *body) {
    const char *sources[2] = {SHADER_HEADER, body};
    GLuint s = glCreateShader(type);
    glShaderSource(s, 2, sources, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::cerr << "LUT shader compile error: " << log << std::endl;
        glDeleteShader(s);
        return 0;
    }
    return s;
}

bool ensure_program() {
    if (program) return true;
    if (program_failed) return false;
    GLuint vs = compile(GL_VERTEX_SHADER, VS);
    GLuint fs = compile(GL_FRAGMENT_SHADER, FS);
    if (!vs || !fs) {
        program_failed = true;
        return false;
    }
    program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        std::cerr << "LUT shader link error: " << log << std::endl;
        glDeleteProgram(program);
        program = 0;
        program_failed = true;
        return false;
    }
    loc.src = glGetUniformLocation(program, "src");
    loc.lut1 = glGetUniformLocation(program, "lut1");
    loc.lut2 = glGetUniformLocation(program, "lut2");
    loc.has1 = glGetUniformLocation(program, "has1");
    loc.has2 = glGetUniformLocation(program, "has2");
    loc.min1 = glGetUniformLocation(program, "min1");
    loc.scale1 = glGetUniformLocation(program, "scale1");
    loc.min2 = glGetUniformLocation(program, "min2");
    loc.scale2 = glGetUniformLocation(program, "scale2");
    loc.size1 = glGetUniformLocation(program, "size1");
    loc.size2 = glGetUniformLocation(program, "size2");
    loc.intensity1 = glGetUniformLocation(program, "intensity1");
    loc.intensity2 = glGetUniformLocation(program, "intensity2");
    loc.crossfade = glGetUniformLocation(program, "crossfade");
    return true;
}

void set_lut_uniforms(const Lut *l, GLint unit, GLint samplerLoc, GLint hasLoc, GLint minLoc, GLint scaleLoc,
                      GLint sizeLoc) {
    glUniform1i(samplerLoc, unit);
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_3D, l ? l->tex : 0);
    glUniform1i(hasLoc, l ? 1 : 0);
    if (l) {
        float scale[3];
        for (int i = 0; i < 3; i++) scale[i] = 1.0f / std::max(l->dmax[i] - l->dmin[i], 1e-6f);
        glUniform3f(minLoc, l->dmin[0], l->dmin[1], l->dmin[2]);
        glUniform3f(scaleLoc, scale[0], scale[1], scale[2]);
        glUniform1f(sizeLoc, (float)l->size);
    }
}

}

std::string dir() {
#ifdef LINUX
    // the AppImage's own, read-only folder (build-appimage.sh puts the LUTs there)
    std::string d = mainprogram->appimagedir + "/usr/share/LUT";
#elif defined(MACOS)
    // Contents/Resources/LUT in the app bundle (copied there by CMakeLists.txt)
    std::string d = mainprogram->resourcedir + "/LUT";
#else
    std::string d = mainprogram->systemData + "/LUT";
#endif
    std::error_code ec;
    if (!std::filesystem::exists(d, ec)) std::filesystem::create_directories(d, ec);
    return d;
}

std::string user_dir() {
    std::string d;
#if defined(LINUX) || defined(MACOS)
    // the bundled folder is read-only (AppImage mount, signed app bundle): users put their own LUTs here, like for ISF/FFGL
    if (const char *home = std::getenv("HOME")) {
#ifdef MACOS
        d = std::string(home) + "/Library/Graphics/LUT";
#else
        d = std::string(home) + "/.ewocvj2/LUT";
#endif
        std::error_code ec;
        std::filesystem::create_directories(d, ec);
    }
#endif
    return d;
}

namespace {

const char *NONE_NAME = "(none)";
bool scanned = false;
std::vector<std::string> option_names;              // "(none)" + the LUT names
std::unordered_map<std::string, std::string> paths; // LUT name -> file

bool is_lut_file(const std::filesystem::path &p) {
    std::string ext = lowercase_extension(p.string());
    if (ext == ".cube") return true;
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".tif" || ext == ".tiff") {
        std::string stem = p.stem().string();
        std::transform(stem.begin(), stem.end(), stem.begin(), [](unsigned char ch) { return (char)std::tolower(ch); });
        return stem.find("hald") != std::string::npos;
    }
    return false;
}

void scan_folder(const std::string &folder, const std::string &suffix) {
    std::error_code ec;
    if (folder.empty() || !std::filesystem::is_directory(folder, ec)) return;
    std::filesystem::recursive_directory_iterator it(folder, std::filesystem::directory_options::skip_permission_denied, ec);
    for (; !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec) || !is_lut_file(it->path())) continue;
        std::string name = std::filesystem::relative(it->path(), folder, ec).replace_extension("").generic_string();
        if (name.empty()) continue;
        if (paths.count(name)) name += suffix;      // the same name in the bundled and in the user folder
        while (paths.count(name)) name += "_";
        paths[name] = it->path().string();
    }
}

}

void scan() {
    scanned = true;
    ensure_program();   // compiled here, on the main context: the output windows (shared contexts) use it as well
    paths.clear();
    option_names.clear();
    scan_folder(dir(), "");
    scan_folder(user_dir(), " (user)");
    std::vector<std::string> sorted;
    for (auto &entry : paths) sorted.push_back(entry.first);
    std::sort(sorted.begin(), sorted.end(), [](const std::string &a, const std::string &b) {
        std::string la = a, lb = b;
        std::transform(la.begin(), la.end(), la.begin(), [](unsigned char ch) { return (char)std::tolower(ch); });
        std::transform(lb.begin(), lb.end(), lb.begin(), [](unsigned char ch) { return (char)std::tolower(ch); });
        return la < lb;
    });
    option_names.push_back(NONE_NAME);
    option_names.insert(option_names.end(), sorted.begin(), sorted.end());
    std::cout << "LUT: " << sorted.size() << " LUTs found" << std::endl;
}

const std::vector<std::string> &names() {
    if (!scanned) scan();
    return option_names;
}

const Lut *load_named(const std::string &name) {
    if (!scanned) scan();
    auto it = paths.find(name);
    return it == paths.end() ? nullptr : load(it->second);
}

const Lut *load(const std::string &path) {
    if (path.empty()) return nullptr;
    static std::unordered_map<std::string, Lut> cache;   // node based: the pointers stay valid
    auto it = cache.find(path);
    if (it == cache.end()) {
        Lut l;
        std::vector<float> data;
        bool ok = lowercase_extension(path) == ".cube" ? parse_cube(path, data, l) : parse_hald(path, data, l);
        if (ok) {
            l.tex = make_texture(l.size, data);
            glFlush();   // the output windows (other, shared contexts) use it as well
        } else {
            std::cerr << "LUT: could not load " << path << std::endl;
            l = Lut();
        }
        it = cache.emplace(path, l).first;
    }
    return it->second.tex ? &it->second : nullptr;
}

void render(GLuint intex, int w, int h, const Lut *lut1, const Lut *lut2, float intensity1, float intensity2,
            float crossfade) {
    if (!ensure_program()) return;
    GLint oldvao = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldvao);

    glViewport(0, 0, w, h);
    glUseProgram(program);
    glUniform1i(loc.src, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, intex);
    set_lut_uniforms(lut1, LUT_UNIT1, loc.lut1, loc.has1, loc.min1, loc.scale1, loc.size1);
    set_lut_uniforms(lut2, LUT_UNIT2, loc.lut2, loc.has2, loc.min2, loc.scale2, loc.size2);
    glUniform1f(loc.intensity1, intensity1);
    glUniform1f(loc.intensity2, intensity2);
    glUniform1f(loc.crossfade, crossfade);

    if (!vao) glGenVertexArrays(1, &vao);   // no attributes, but a core profile needs one bound to draw
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray((GLuint)oldvao);
    glActiveTexture(GL_TEXTURE0);
}

}
