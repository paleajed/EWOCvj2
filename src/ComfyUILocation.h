/**
 * ComfyUILocation.h
 *
 * Resolves WHERE the ComfyUI used by the optional AI modules lives.
 *
 * By default that is our own copy: <installDir>/ComfyUI (installDir = <per-user data>/EWOCvj2/ComfyUI, i.e.
 * %LOCALAPPDATA%/EWOCvj2/ComfyUI on Windows), with its python venv in <installDir>/ComfyUI/venv. Its models are
 * downloaded to the shared ComfyUI models folder (~/ComfyUI-Shared/models, see sharedModelsDir) so that ComfyUI Desktop
 * can use them too; only the SAM3 model stays in <root>/models. If the user already has a ComfyUI of their own
 * (a git clone at ~/ComfyUI, the Windows portable build, a comfy-cli install, ...) we can adopt it
 * instead: <installDir>/comfyui_location.txt then holds two lines (ComfyUI root, python executable)
 * and every path the installers and the program build goes through this header, so models and custom
 * nodes get checked for / installed inside the user's ComfyUI rather than a second copy.
 *
 * Our own workflows/, inputs/ and outputs/ folders stay directly under <installDir> either way.
 *
 * Header-only (inline) on purpose: shared by ComfyUIInstaller, SAMInstaller, VideoGenRoom, start.cpp.
 *
 * License: GPL3
 */

#ifndef COMFYUI_LOCATION_H
#define COMFYUI_LOCATION_H

#include <string>
#include <vector>
#include <map>
#include <mutex>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <utility>
#include <iterator>
#include <system_error>
#include <cstdlib>
#include <cstdio>
#include <cctype>

namespace ComfyUILocation {
namespace fs = std::filesystem;

// Port OUR ComfyUI server listens on. 8188 unless something else (e.g. a running ComfyUI Desktop) already
// holds it - then startComfyUIServer picks a free one. Every client (ComfyUIManager, SAM, ProjMap) reads it here.
inline int& serverPortRef() { static int p = 8188; return p; }
inline int serverPort() { return serverPortRef(); }
inline void setServerPort(int p) { serverPortRef() = p; }

namespace detail {
    namespace fs = std::filesystem;

    struct Resolved {
        std::string root;     // directory containing main.py
        std::string python;   // python executable that runs it
        std::string base;     // where models/ and custom_nodes/ live. Same as root for a plain ComfyUI;
                              // ComfyUI Desktop keeps them in a separate user "base path"
        std::string extraModelPaths;   // yaml for --extra-model-paths-config (ComfyUI Desktop 2), or empty
        bool external = false;
    };

    inline std::mutex& mutex() { static std::mutex m; return m; }
    inline std::map<std::string, Resolved>& cache() { static std::map<std::string, Resolved> c; return c; }
    // Set by findAndAdopt() when it refuses a ComfyUI that is too old / unusable; consumed (once) by the UI.
    inline std::string& rejection() { static std::string s; return s; }

    inline std::string norm(std::string p) {
        for (auto& c : p) if (c == '\\') c = '/';
        while (p.size() > 1 && p.back() == '/') p.pop_back();
        return p;
    }

    inline std::string locationFile(const std::string& installDir) {
        return norm(installDir) + "/comfyui_location.txt";
    }

    inline std::string homeDir() {
#ifdef _WIN32
        const char* h = std::getenv("USERPROFILE");
#else
        const char* h = std::getenv("HOME");
#endif
        return h ? norm(h) : std::string();
    }

    // Bounded search below `dir` for a python executable that lives in an environment-looking folder
    // (venv, .venv, env, python*, standalone*). Used for layouts we can't know in advance - ComfyUI
    // Desktop doesn't document where its python lives. Depth-limited so it stays cheap.
    inline std::string scanForPython(const std::string& dir, int depth) {
        std::error_code ec;
        if (depth < 0 || !fs::is_directory(dir, ec)) return "";
#ifdef _WIN32
        const char* names[] = { "python.exe" };
#else
        const char* names[] = { "python3", "python" };
#endif
        for (const char* n : names) {
            for (const char* sub : { "/Scripts/", "/bin/", "/" }) {
                std::string p = dir + sub + n;
                if (fs::is_regular_file(p, ec) && p.find("WindowsApps") == std::string::npos) {
                    // only inside something that is plausibly an environment, not e.g. a stray python.exe
                    std::string lower = dir;
                    for (auto& ch : lower) ch = (char)std::tolower((unsigned char)ch);
                    std::string leaf = lower.substr(lower.find_last_of('/') == std::string::npos ? 0 : lower.find_last_of('/') + 1);
                    if (leaf.find("venv") != std::string::npos || leaf.find("env") != std::string::npos ||
                        leaf.find("python") != std::string::npos || leaf.find("standalone") != std::string::npos ||
                        leaf.find("embed") != std::string::npos) {
                        return p;
                    }
                }
            }
        }
        if (depth == 0) return "";
        for (const auto& e : fs::directory_iterator(dir, ec)) {
            if (ec) break;
            if (!e.is_directory(ec)) continue;
            std::string name = e.path().filename().string();
            if (name == "models" || name == "custom_nodes" || name == "input" || name == "output" ||
                name == "temp" || name == "node_modules" || name == ".git") continue;
            std::string r = scanForPython(norm(e.path().string()), depth - 1);
            if (!r.empty()) return r;
        }
        return "";
    }

    // Tidies a python path (resolves ".." in the folders) WITHOUT resolving the final symlink: a venv's
    // bin/python3 is a symlink to the base interpreter, and following it would drop the venv (and its
    // site-packages, e.g. torch) - Python finds pyvenv.cfg from the path it was started with.
    inline std::string keepVenvPath(const std::string& p) {
        std::error_code ec;
        fs::path fp(p);
        fs::path dir = fs::weakly_canonical(fp.parent_path(), ec);
        return ec ? norm(p) : norm((dir / fp.filename()).string());
    }

    // Python of a candidate ComfyUI: its own venv, a sibling portable "python_embeded", a venv next to it
    // or in the user's base path (ComfyUI Desktop), else a bounded scan of those folders. Empty when none.
    inline std::string findPythonFor(const std::string& root, const std::string& base = "") {
        std::vector<std::string> c;
        std::vector<std::string> dirs = { root, root + "/..", base };
        for (const auto& d : dirs) {
            if (d.empty() || (d == base && base == root)) continue;
#ifdef _WIN32
            c.push_back(d + "/venv/Scripts/python.exe");
            c.push_back(d + "/.venv/Scripts/python.exe");
#else
            c.push_back(d + "/venv/bin/python3");
            c.push_back(d + "/.venv/bin/python3");
            c.push_back(d + "/venv/bin/python");
            c.push_back(d + "/.venv/bin/python");
#endif
        }
#ifdef _WIN32
        c.push_back(root + "/../python_embeded/python.exe");
#endif
        std::error_code ec;
        for (const auto& p : c) {
            if (fs::exists(p, ec)) return keepVenvPath(p);
        }
        for (const auto& d : { root, base, norm(fs::weakly_canonical(root + "/..", ec).string()) }) {
            if (d.empty()) continue;
            std::string p = scanForPython(d, 2);
            if (!p.empty()) return keepVenvPath(p);
        }
        return "";
    }

    // Value of a top-level string key in a small JSON file (just enough for ComfyUI Desktop's config.json)
    inline std::string jsonStringValue(const std::string& file, const std::string& key) {
        std::ifstream f(file);
        if (!f) return "";
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        size_t k = text.find("\"" + key + "\"");
        if (k == std::string::npos) return "";
        size_t colon = text.find(':', k);
        size_t q1 = (colon == std::string::npos) ? colon : text.find('"', colon);
        if (q1 == std::string::npos) return "";
        std::string out;
        for (size_t i = q1 + 1; i < text.size() && text[i] != '"'; i++) {
            if (text[i] == '\\' && i + 1 < text.size()) i++;   // \\ -> \ , \" -> "
            out += text[i];
        }
        return norm(out);
    }

    // Every value of a string key anywhere in a small JSON file (ComfyUI Desktop's installations.json)
    inline std::vector<std::string> jsonStringValues(const std::string& file, const std::string& key) {
        std::vector<std::string> out;
        std::ifstream f(file);
        if (!f) return out;
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        const std::string needle = "\"" + key + "\"";
        for (size_t k = text.find(needle); k != std::string::npos; k = text.find(needle, k + needle.size())) {
            size_t colon = text.find_first_not_of(" \t\r\n", k + needle.size());
            if (colon == std::string::npos || text[colon] != ':') continue;
            size_t q1 = text.find_first_not_of(" \t\r\n", colon + 1);
            if (q1 == std::string::npos || text[q1] != '"') continue;
            std::string v;
            for (size_t i = q1 + 1; i < text.size() && text[i] != '"'; i++) {
                if (text[i] == '\\' && i + 1 < text.size()) i++;
                v += text[i];
            }
            if (!v.empty()) out.push_back(norm(v));
        }
        return out;
    }

    // Folders where the current ComfyUI Desktop ("comfyui-desktop-2") keeps its settings.json
    // (config) and installations.json + instance-model-paths/ (data). Linux: XDG dirs, verified.
    // Windows / macOS: Electron's usual locations, unverified - only used when the files exist.
    inline std::vector<std::string> desktop2Dirs(bool data) {
        std::vector<std::string> out;
        const std::string app = "/comfyui-desktop-2";
        std::string h = homeDir();
#ifdef _WIN32
        for (const char* v : { "APPDATA", "LOCALAPPDATA" })
            if (const char* e = std::getenv(v)) out.push_back(norm(e) + app);
#elif defined(__APPLE__)
        if (!h.empty()) out.push_back(h + "/Library/Application Support" + app);
#else
        const char* xdg = std::getenv(data ? "XDG_DATA_HOME" : "XDG_CONFIG_HOME");
        if (xdg && *xdg) out.push_back(norm(xdg) + app);
        else if (!h.empty()) out.push_back(h + (data ? "/.local/share" : "/.config") + app);
#endif
        return out;
    }

    // ComfyUI Desktop 2 starts its ComfyUI with --extra-model-paths-config <this yaml>, which points
    // it at the shared models folder (default ~/ComfyUI-Shared/models) where Desktop downloads models.
    // An install <dir>/ComfyUI made by Desktop 2 has <dir>/.comfyui-desktop-2 holding its id, and the
    // yaml is <data>/instance-model-paths/<id>.yaml. Empty when root isn't a Desktop 2 install.
    inline std::string desktop2ModelPathsYaml(const std::string& root) {
        std::ifstream f(norm(root) + "/../.comfyui-desktop-2");
        std::string id;
        if (!f || !std::getline(f, id)) return "";
        while (!id.empty() && std::isspace((unsigned char)id.back())) id.pop_back();
        if (id.empty() || id.find_first_of("/\\") != std::string::npos) return "";
        std::error_code ec;
        for (const auto& d : desktop2Dirs(true)) {
            std::string y = d + "/instance-model-paths/" + id + ".yaml";
            if (fs::is_regular_file(y, ec)) return y;
        }
        return "";
    }

    // Looks like a real ComfyUI checkout (not just any folder called ComfyUI)
    inline bool looksLikeComfyUI(const std::string& root) {
        std::error_code ec;
        return fs::exists(root + "/main.py", ec) && fs::is_directory(root + "/comfy", ec);
    }

    inline Resolved load(const std::string& installDir) {
        Resolved r;
        r.root = norm(installDir) + "/ComfyUI";
#ifdef _WIN32
        r.python = r.root + "/venv/Scripts/python.exe";
#else
        r.python = r.root + "/venv/bin/python3";
#endif
        r.base = r.root;
        std::ifstream f(locationFile(installDir));
        std::string root, python, base, extra;
        if (f && std::getline(f, root) && std::getline(f, python)) {
            std::getline(f, base);   // optional 3rd line: models/custom_nodes base path (ComfyUI Desktop)
            std::getline(f, extra);  // optional 4th line: extra model paths yaml (ComfyUI Desktop 2)
            for (std::string* s : { &root, &python, &base, &extra })
                while (!s->empty() && ((*s).back() == '\r' || (*s).back() == '\n')) s->pop_back();
            std::error_code ec;
            // Only honour it while the external install is still there - otherwise fall back to ours
            if (!root.empty() && looksLikeComfyUI(root) && fs::exists(python, ec)) {
                r.root = norm(root);
                r.python = norm(python);
                r.base = (!base.empty() && fs::is_directory(base, ec)) ? norm(base) : r.root;
                if (!extra.empty() && fs::is_regular_file(extra, ec)) r.extraModelPaths = extra;
                r.external = true;
            }
        }
        return r;
    }

    inline Resolved get(const std::string& installDir) {
        std::lock_guard<std::mutex> lock(mutex());
        std::string key = norm(installDir);
        auto it = cache().find(key);
        if (it != cache().end()) return it->second;
        Resolved r = load(installDir);
        cache()[key] = r;
        return r;
    }

    inline void invalidate() {
        std::lock_guard<std::mutex> lock(mutex());
        cache().clear();
    }
} // namespace detail

// ---------------------------------------------------------------------------------------------
// Resolved paths (forward slashes, no trailing slash)
// ---------------------------------------------------------------------------------------------

// Directory containing main.py (ours: <installDir>/ComfyUI)
inline std::string root(const std::string& installDir) { return detail::get(installDir).root; }
inline std::string python(const std::string& installDir) { return detail::get(installDir).python; }
// Where models/ and custom_nodes/ live: root itself, except for ComfyUI Desktop (separate base path)
inline std::string baseDir(const std::string& installDir) { return detail::get(installDir).base; }
inline std::string customNodesDir(const std::string& installDir) { return baseDir(installDir) + "/custom_nodes"; }
inline bool isExternal(const std::string& installDir) { return detail::get(installDir).external; }

// The model folders ComfyUI itself defines (what a ComfyUI Desktop keeps in its shared models folder, and what the yaml of
// extraModelPathsConfig lists). A custom node's own folder ("LLM_checkpoints", "sam3", ...) is not one of them.
inline const std::vector<std::string>& standardModelTypes() {
    static const std::vector<std::string> t = { "checkpoints", "loras", "vae", "text_encoders", "clip", "diffusion_models",
        "unet", "clip_vision", "style_models", "embeddings", "diffusers", "vae_approx", "controlnet", "gligen",
        "upscale_models", "latent_upscale_models", "hypernetworks", "photomaker", "model_patches", "audio_encoders",
        "geometry_estimation" };
    return t;
}
inline bool isStandardModelType(std::string type) {
    for (auto& c : type) c = (char)std::tolower((unsigned char)c);
    const auto& t = standardModelTypes();
    return std::find(t.begin(), t.end(), type) != t.end();
}

// The shared models folder, ~/ComfyUI-Shared/models on every platform. It is where ComfyUI Desktop 2 keeps
// its models by default, so models we download there are also usable from a Desktop install made later
// (and the other way round). Empty when the home folder is unknown.
inline std::string sharedModelsDir() {
    std::string h = detail::homeDir();
    return h.empty() ? std::string() : h + "/ComfyUI-Shared/models";
}

// Creates the shared models folder (and ComfyUI-Shared above it) when it doesn't exist yet. Returns its path, empty when
// there is none or it can't be created.
inline std::string ensureSharedModelsDir() {
    std::string s = sharedModelsDir();
    if (s.empty()) return s;
    std::error_code ec;
    fs::create_directories(s, ec);
    return fs::is_directory(s, ec) ? s : std::string();
}

// The models/ folder inside the ComfyUI itself (<root>/models, or Desktop's base path). Only models a custom node
// insists on finding there (SAM3, which resolves "models/sam3/sam3.pt" against the ComfyUI root) belong here.
inline std::string privateModelsDir(const std::string& installDir) { return baseDir(installDir) + "/models"; }

// Where models are downloaded to and looked for first: the shared models folder for our own ComfyUI (the server is
// told about it through extraModelPathsConfig), the ComfyUI's own models/ for an adopted one.
inline std::string modelsDir(const std::string& installDir) {
    if (!isExternal(installDir)) {
        std::string s = sharedModelsDir();
        if (!s.empty()) return s;
    }
    return privateModelsDir(installDir);
}

// Where a model given relative to the models folder ("loras/x.safetensors") gets downloaded to: modelsDir() for the
// standard ComfyUI model folders, the ComfyUI's own models/ for anything else - a custom node's private folder such as
// LLM_checkpoints/ is read from <root>/models by the node itself, it is not part of the shared folder.
inline std::string modelFilePath(const std::string& installDir, const std::string& rel) {
    std::string type = rel.substr(0, rel.find('/'));
    return (isStandardModelType(type) ? modelsDir(installDir) : privateModelsDir(installDir)) + "/" + rel;
}

// Extra model folders of an adopted ComfyUI Desktop: it keeps models in a "shared" folder (default
// ~/ComfyUI-Shared/models, listed as "modelsDirs" in its settings.json) that ComfyUI reads through a
// generated extra_model_paths yaml, so a model there is not under modelsDir(). Empty for our own copy.
inline std::vector<std::string> extraModelsDirs(const std::string& installDir) {
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    if (!isExternal(installDir)) return out;
    std::error_code ec;
    std::string own = detail::norm(modelsDir(installDir));
    auto add = [&](const std::string& d) {
        std::string n = detail::norm(d);
        if (n.empty() || n == own || !fs::is_directory(n, ec)) return;
        if (std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
    };
    std::string h = detail::homeDir();
    std::vector<std::string> settings;
    if (!h.empty()) settings.push_back(h + "/Library/Application Support/Comfy Desktop/settings.json");   // macOS
    const char* ad = std::getenv("APPDATA");
    std::string appData = ad ? detail::norm(ad) : std::string();
    if (!appData.empty()) settings.push_back(appData + "/Comfy Desktop/settings.json");                    // Windows
    const char* xc = std::getenv("XDG_CONFIG_HOME");
    std::string cfgHome = xc ? detail::norm(xc) : std::string();
    if (!cfgHome.empty()) settings.push_back(cfgHome + "/Comfy Desktop/settings.json");
    else if (!h.empty()) settings.push_back(h + "/.config/Comfy Desktop/settings.json");                   // Linux
    for (const auto& d : detail::desktop2Dirs(false)) settings.push_back(d + "/settings.json");           // Desktop 2
    for (const auto& sf : settings) {
        std::ifstream f(sf);
        if (!f) continue;
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        size_t k = text.find("\"modelsDirs\"");
        size_t open = (k == std::string::npos) ? k : text.find('[', k);
        size_t close = (open == std::string::npos) ? open : text.find(']', open);
        if (close == std::string::npos) continue;
        for (size_t i = open + 1; i < close; i++) {
            if (text[i] != '"') continue;
            std::string v;
            for (i++; i < close && text[i] != '"'; i++) {
                if (text[i] == '\\' && i + 1 < close) i++;
                v += text[i];
            }
            add(v);
        }
    }
    if (!h.empty()) add(h + "/ComfyUI-Shared/models");   // Desktop's default
    return out;
}

// Path of a model (relative to the models folder, e.g. "loras/x.safetensors") if it exists in
// modelsDir() or, for an adopted Desktop, in one of its shared model folders. Else the modelsDir() path.
inline std::string findModelFile(const std::string& installDir, const std::string& rel) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::string p = modelsDir(installDir) + "/" + rel;
    if (fs::exists(p, ec)) return p;
    for (const auto& d : extraModelsDirs(installDir)) {
        std::string q = d + "/" + rel;
        if (fs::exists(q, ec)) return q;
    }
    // a model that still sits in the ComfyUI's own models/ (SAM3, or one not moved to the shared folder yet)
    std::string priv = privateModelsDir(installDir) + "/" + rel;
    if (fs::exists(priv, ec)) return priv;
    return p;
}

// ---------------------------------------------------------------------------------------------
// Our ComfyUI-SAM3 is a modified copy of the public node. In a user-owned ComfyUI that may already
// have the standard one, ours is installed next to it under another name so neither is replaced:
// folder ComfyUI-SAM3_enhanced, node classes <Name>_enhanced, routes /sam3_enhanced/...
// (ComfyUI keys nodes by class name and the two would otherwise overwrite each other).
// In our own ComfyUI nothing changes (suffix empty).
// ---------------------------------------------------------------------------------------------
inline std::string sam3Suffix(const std::string& installDir) { return isExternal(installDir) ? "_enhanced" : ""; }

inline bool isSam3ClassName(const std::string& n) {
    static const char* names[] = {"LoadSAM3Model", "SAM3Grounding", "SAM3Segmentation", "SAM3MultipromptSegmentation",
        "SAM3CreateBox", "SAM3CreatePoint", "SAM3CombineBoxes", "SAM3CombinePoints", "SAM3VideoSegmentation",
        "SAM3Propagate", "SAM3VideoOutput", "SAM3DirectSave", "SAM3PointCollector", "SAM3BBoxCollector",
        "SAM3MultiRegionCollector"};
    for (const char* s : names) if (n == s) return true;
    return false;
}

// class_type of one of our SAM3 nodes as the target ComfyUI knows it
inline std::string sam3Class(const std::string& installDir, const std::string& name) {
    return isSam3ClassName(name) ? name + sam3Suffix(installDir) : name;
}

namespace detail {
inline bool rewriteFile(const std::filesystem::path& p,
                        const std::vector<std::pair<std::string, std::string>>& repl, const std::string& append = "") {
    std::string text;
    { std::ifstream in(p, std::ios::binary); if (!in) return false; text.assign(std::istreambuf_iterator<char>(in), {}); }
    for (const auto& r : repl) {
        size_t pos = 0;
        while ((pos = text.find(r.first, pos)) != std::string::npos) { text.replace(pos, r.first.size(), r.second); pos += r.second.size(); }
    }
    text += append;
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << text;
    return (bool)out;
}
}

// Copies the bundled ComfyUI-SAM3 from srcSam3Dir into <customNodes>/ComfyUI-SAM3_enhanced and renames
// its node classes, display names, server routes and web extensions with the "_enhanced" suffix.
inline bool deploySam3Enhanced(const std::string& srcSam3Dir, const std::string& customNodes) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path dst = fs::path(customNodes) / "ComfyUI-SAM3_enhanced";
    fs::create_directories(dst, ec);
    fs::copy(srcSam3Dir, dst, fs::copy_options::overwrite_existing | fs::copy_options::recursive, ec);
    if (ec) return false;
    const std::string sfx = "_enhanced";

    // node classes + display names (all mappings are merged in nodes/__init__.py)
    detail::rewriteFile(dst / "nodes" / "__init__.py", {},
        "\n\n# --- EWOCvj2: side-by-side with the standard ComfyUI-SAM3 node ---\n"
        "NODE_CLASS_MAPPINGS = {k + '" + sfx + "': v for k, v in NODE_CLASS_MAPPINGS.items()}\n"
        "NODE_DISPLAY_NAME_MAPPINGS = {k + '" + sfx + "': str(v) + ' (EWOCvj2)' for k, v in NODE_DISPLAY_NAME_MAPPINGS.items()}\n");

    // server routes
    detail::rewriteFile(dst / "sam3_server.py", {{"/sam3/", "/sam3" + sfx + "/"}});

    // web extensions: route calls, extension names, node-class checks
    std::vector<std::pair<std::string, std::string>> js = {
        {"/sam3/", "/sam3" + sfx + "/"},
        {"\"Comfy.SAM3.", "\"Comfy.SAM3Enhanced."},
        {"\"comfyui.sam3.", "\"comfyui.sam3enhanced."}};
    static const char* classes[] = {"SAM3BBoxCollector", "SAM3MultiRegionCollector", "SAM3PointCollector",
        "SAM3VideoSegmentation", "SAM3Propagate", "SAM3VideoOutput", "SAM3Segmentation", "SAM3Grounding", "LoadSAM3Model",
        "SAM3MultipromptSegmentation", "SAM3CreateBox", "SAM3CreatePoint", "SAM3CombineBoxes", "SAM3CombinePoints",
        "SAM3DirectSave"};
    for (const char* c : classes) {
        js.push_back({"\"" + std::string(c) + "\"", "\"" + std::string(c) + sfx + "\""});
        js.push_back({"'" + std::string(c) + "'", "'" + std::string(c) + sfx + "'"});
    }
    if (fs::exists(dst / "web", ec))
        for (const auto& e : fs::directory_iterator(dst / "web", ec))
            if (e.path().extension() == ".js") detail::rewriteFile(e.path(), js);
    return true;
}

// Deploys our bundled custom nodes (every folder of bundledDir) into the ComfyUI installDir resolves to.
// Our own ComfyUI gets them as they are; a user-owned one gets ComfyUI-SAM3 as ComfyUI-SAM3_enhanced
// instead (never touching a SAM3 node the user already has).
inline bool deployBundledCustomNodes(const std::string& installDir, const std::string& bundledDir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(bundledDir, ec)) return false;
    std::string target = customNodesDir(installDir);
    fs::create_directories(target, ec);
    bool ok = true;
    for (const auto& e : fs::directory_iterator(bundledDir, ec)) {
        if (!e.is_directory()) continue;
        std::string name = e.path().filename().string();
        std::error_code cec;
        if (name == "ComfyUI-SAM3" && isExternal(installDir)) {
            ok = deploySam3Enhanced(e.path().string(), target) && ok;
        } else {
            fs::copy(e.path(), fs::path(target) / name,
                     fs::copy_options::overwrite_existing | fs::copy_options::recursive, cec);
            if (cec) ok = false;
        }
    }
    return ok;
}
// yaml to start main.py with (--extra-model-paths-config) so the models the user keeps outside the
// ComfyUI folder are seen - ComfyUI Desktop 2's shared models folder. Empty when there is none.
inline std::string extraModelPathsConfig(const std::string& installDir) {
    auto r = detail::get(installDir);
    if (r.external) return r.extraModelPaths;

    // Our own ComfyUI: point it at the shared models folder (see sharedModelsDir). is_default makes ComfyUI look
    // there first for every model type listed, which is where our installers download to.
    std::string shared = ensureSharedModelsDir();
    if (shared.empty()) return std::string();
    std::string yaml = "# Written by EWOCvj2 on every start: our ComfyUI shares its models with ComfyUI Desktop\n"
                       "ewocvj2_shared:\n"
                       "    base_path: \"" + shared + "/\"\n"
                       "    is_default: true\n";
    for (const auto& t : standardModelTypes()) yaml += "    " + t + ": " + t + "/\n";

    std::error_code ec;
    fs::create_directories(detail::norm(installDir), ec);
    std::string path = detail::norm(installDir) + "/extra_model_paths_shared.yaml";
    std::string existing;
    { std::ifstream in(path, std::ios::binary); if (in) existing.assign(std::istreambuf_iterator<char>(in), {}); }
    if (existing != yaml) {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << yaml;
        if (!out) return std::string();
    }
    return path;
}

// True when main.py has to be started with --base-directory <baseDir> to see those folders
inline bool needsBaseDirectoryArg(const std::string& installDir) {
    auto r = detail::get(installDir);
    return r.external && r.base != r.root;
}

// site-packages of the python environment ComfyUI runs in. Empty when it can't be found.
inline std::string sitePackages(const std::string& installDir) {
    namespace fs = std::filesystem;
    std::string py = python(installDir);
    std::error_code ec;
    fs::path envRoot = fs::path(py).parent_path();   // .../Scripts, .../bin, or the embedded python dir
    std::string leaf = envRoot.filename().string();
    if (leaf == "Scripts" || leaf == "bin") envRoot = envRoot.parent_path();
#ifdef _WIN32
    return detail::norm((envRoot / "Lib" / "site-packages").string());
#else
    fs::path libDir = envRoot / "lib";
    if (fs::exists(libDir, ec)) {
        for (const auto& entry : fs::directory_iterator(libDir, ec)) {
            if (entry.is_directory() && entry.path().filename().string().rfind("python", 0) == 0) {
                return detail::norm((entry.path() / "site-packages").string());
            }
        }
    }
    return "";
#endif
}

// ---------------------------------------------------------------------------------------------
// Version
// ---------------------------------------------------------------------------------------------

// ComfyUI version from <root>/comfyui_version.py ("0.33.1"); empty when it can't be read.
inline std::string versionOfRoot(const std::string& rootDir) {
    std::ifstream f(rootDir + "/comfyui_version.py");
    std::string line;
    while (std::getline(f, line)) {
        auto vpos = line.find("__version__");
        if (vpos == std::string::npos) continue;
        auto eqpos = line.find('=', vpos);
        if (eqpos == std::string::npos) continue;
        auto hashpos = line.find('#');
        if (hashpos != std::string::npos && hashpos < vpos) continue;
        auto q1 = line.find_first_of("'\"", eqpos);
        if (q1 == std::string::npos) continue;
        auto q2 = line.find(line[q1], q1 + 1);
        if (q2 == std::string::npos) continue;
        return line.substr(q1 + 1, q2 - q1 - 1);
    }
    return "";
}

// "X.Y.Z" -> X*1e6 + Y*1e3 + Z (missing / unparsable parts count as 0)
inline long semverComparable(const std::string& v) {
    int parts[3] = {0, 0, 0};
    int part = 0;
    size_t i = 0;
    while (i < v.size() && part < 3) {
        size_t j = i;
        while (j < v.size() && std::isdigit((unsigned char)v[j])) j++;
        if (j > i) parts[part] = std::atoi(v.substr(i, j - i).c_str());
        part++;
        i = (j < v.size()) ? j + 1 : j;
    }
    return (long)parts[0] * 1000000L + parts[1] * 1000L + parts[2];
}

// Oldest ComfyUI an adopted (user-owned) install may be. Our own copy is kept current by the
// installer (git pull), a user's is not - so this is checked before adopting one. Matches what the
// LTX-2.5 installers need (core support for the LTX-2.5 VAE, see LTX25_MIN_COMFYUI_VERSION).
inline const char* minVersion() { return "0.33.1"; }

// ---------------------------------------------------------------------------------------------
// Finding / adopting an existing ComfyUI
// ---------------------------------------------------------------------------------------------

// A place a ComfyUI may live: `root` has main.py; `base` is the separate folder holding its models/
// and custom_nodes/ when the app keeps them apart (ComfyUI Desktop), else empty.
struct Candidate {
    std::string root, base;
};

namespace detail {
    // every directory up to `depth` levels below `dir` that looks like a ComfyUI checkout, newest first
    inline void scanForRoots(const std::string& dir, int depth, const std::string& base, std::vector<Candidate>& out) {
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) return;
        if (looksLikeComfyUI(dir)) { out.push_back({norm(dir), base}); return; }
        if (depth <= 0) return;
        std::vector<std::pair<fs::file_time_type, std::string>> subs;
        for (const auto& e : fs::directory_iterator(dir, ec)) {
            if (ec) break;
            if (!e.is_directory(ec)) continue;
            subs.push_back({e.last_write_time(ec), norm(e.path().string())});
        }
        std::sort(subs.begin(), subs.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (const auto& s : subs) scanForRoots(s.second, depth - 1, base, out);
    }

    inline std::string envOr(const char* name) {
        const char* v = std::getenv(name);
        return v ? norm(v) : std::string();
    }
}

// Where to look, most specific first. EWOCVJ2_COMFYUI_DIR (the ComfyUI folder itself, or the folder
// holding it) wins; then ComfyUI Desktop (both the current app, whose several "builds" live under
// ComfyUI-Installs, and the older Electron one, whose base path is in its config.json); then the places
// a hand-made / portable / comfy-cli install usually is. Desktop's internal layout isn't documented, so
// its folders are scanned for anything that looks like a ComfyUI checkout rather than hard-coded.
inline std::vector<Candidate> candidates() {
    std::vector<Candidate> out;
    if (const char* env = std::getenv("EWOCVJ2_COMFYUI_DIR")) {
        std::string e = detail::norm(env);
        if (!e.empty()) { out.push_back({e, ""}); out.push_back({e + "/ComfyUI", ""}); }
    }
    std::string h = detail::homeDir();

    // --- ComfyUI Desktop ---------------------------------------------------------------------
    std::string localAppData = detail::envOr("LOCALAPPDATA");   // Windows
    std::string appData = detail::envOr("APPDATA");
    std::string legacyConfig;                                    // legacy Desktop: config.json {"basePath": ...}
    std::vector<std::string> legacyApps, buildFolders;
#ifdef _WIN32
    if (!appData.empty()) legacyConfig = appData + "/ComfyUI/config.json";
    if (!localAppData.empty()) {
        legacyApps.push_back(localAppData + "/Programs/ComfyUI");
        buildFolders.push_back(localAppData + "/Comfy-Desktop/ComfyUI-Installs");
    }
    buildFolders.push_back("C:/Comfy-Desktop/ComfyUI-Installs");
#elif defined(__APPLE__)
    // macOS: Desktop is /Applications/ComfyUI.app (ComfyUI checkout bundled in Contents/Resources, also
    // checked under ~/Applications), its userData in ~/Library/Application Support/ComfyUI, where
    // config.json holds "basePath" (default ~/Documents/ComfyUI: models/, custom_nodes/ and the .venv).
    std::string fallbackBase;
    if (!h.empty()) {
        const std::string appSupport = h + "/Library/Application Support";
        for (const char* n : { "ComfyUI", "comfyui", "ComfyUI-Desktop", "Comfy-Desktop" }) {
            std::string cfg = appSupport + "/" + n + "/config.json";
            std::error_code ec;
            if (fs::exists(cfg, ec)) { legacyConfig = cfg; break; }
        }
        if (legacyConfig.empty()) legacyConfig = appSupport + "/ComfyUI/config.json";
        buildFolders.push_back(appSupport + "/Comfy-Desktop/ComfyUI-Installs");
        buildFolders.push_back(appSupport + "/ComfyUI-Installs");
        buildFolders.push_back(h + "/ComfyUI-Installs");
        legacyApps.push_back(h + "/Applications/ComfyUI.app/Contents/Resources");
        fallbackBase = h + "/Documents/ComfyUI";   // Desktop's default base path
    }
    legacyApps.push_back("/Applications/ComfyUI.app/Contents/Resources");
#else
    // Linux: Desktop 2 installs are self-contained (<installPath>/ComfyUI with its .venv, custom_nodes
    // and models inside; shared models through its yaml) - no separate base path. Verified.
    if (!h.empty()) legacyConfig = h + "/.config/ComfyUI/config.json";
#endif
    // Desktop 2 knows where its installs are: installations.json (each "installPath" is a folder
    // holding ComfyUI/), most recently listed first; settings.json "installDir" is the parent of new
    // ones (user-changeable). The default ~/ComfyUI-Installs stays as fallback.
    {
        std::vector<std::string> known;
        for (const auto& d : detail::desktop2Dirs(true)) {
            auto paths = detail::jsonStringValues(d + "/installations.json", "installPath");
            known.insert(known.end(), paths.rbegin(), paths.rend());
        }
        for (const auto& d : detail::desktop2Dirs(false)) {
            std::string dir = detail::jsonStringValue(d + "/settings.json", "installDir");
            if (!dir.empty()) known.push_back(dir);
        }
        buildFolders.insert(buildFolders.begin(), known.begin(), known.end());
    }
#if !defined(_WIN32) && !defined(__APPLE__)
    if (!h.empty()) buildFolders.push_back(h + "/ComfyUI-Installs");
#endif
    std::string legacyBase = legacyConfig.empty() ? std::string() : detail::jsonStringValue(legacyConfig, "basePath");
#ifdef __APPLE__
    {   // no (readable) config: fall back to the default base path if it looks like a Desktop base
        std::error_code ec;
        if ((legacyBase.empty() || !fs::is_directory(legacyBase, ec)) && !fallbackBase.empty() &&
            (fs::is_directory(fallbackBase + "/.venv", ec) || fs::is_directory(fallbackBase + "/models", ec)))
            legacyBase = fallbackBase;
    }
#endif
    for (const auto& app : legacyApps) detail::scanForRoots(app, 3, legacyBase, out);
#ifndef __APPLE__
    for (const auto& bf : buildFolders) detail::scanForRoots(bf, 3, "", out);   // Windows / Linux builds keep their own base
#else
    for (const auto& bf : buildFolders) detail::scanForRoots(bf, 3, legacyBase, out);
#endif

    // --- everything else -----------------------------------------------------------------------
    std::vector<std::string> bases;
    if (!h.empty()) {
        bases = { h, h + "/comfy", h + "/Documents", h + "/Desktop", h + "/Downloads", h + "/source", h + "/Applications" };
    }
#ifdef _WIN32
    bases.push_back("C:");   // (no other drive letters: probing an empty removable drive can pop a system dialog)
#else
    bases.push_back("/opt");
#endif
    for (const auto& b : bases) {
        out.push_back({b + "/ComfyUI", ""});
        out.push_back({b + "/ComfyUI_windows_portable/ComfyUI", ""});   // Windows portable build
        out.push_back({b + "/ComfyUI_windows_portable_nvidia/ComfyUI", ""});
    }
    return out;
}

struct Found {
    std::string root, python, version, base;
    std::string extraModelPaths;   // ComfyUI Desktop 2's model paths yaml, or empty
    bool valid = false;       // a ComfyUI checkout WITH a usable python environment
    bool versionOk = false;
    std::string problem;      // when !valid: why (user-facing)
};

// Looks for a ComfyUI of the user's own (skipping `ownRoot`, our own copy). The first usable one
// wins; if only unusable ones exist, the first of those is returned so the reason can be reported.
inline Found findExisting(const std::string& ownRoot) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::string own = detail::norm(ownRoot);
    Found firstBad;
    bool haveBad = false;
    for (const auto& cand : candidates()) {
        std::string c = detail::norm(cand.root);
        if (c == own || !detail::looksLikeComfyUI(c)) continue;
        Found f;
        f.root = detail::norm(fs::weakly_canonical(c, ec).string());
        if (f.root == own) continue;
        f.base = (!cand.base.empty() && fs::is_directory(cand.base, ec)) ? cand.base : f.root;
        f.python = detail::findPythonFor(f.root, f.base);
        f.extraModelPaths = detail::desktop2ModelPathsYaml(f.root);
        f.version = versionOfRoot(f.root);
        if (f.python.empty()) {
            f.problem = "Found a ComfyUI at " + f.root +
                        " but no Python environment for it (looked for 'venv' / '.venv' in it, next to it "
                        "and in its base path " + f.base + ", for 'python_embeded' next to it, and below those).";
            if (!haveBad) { firstBad = f; haveBad = true; }
            continue;
        }
        f.valid = true;
        f.versionOk = !f.version.empty() && semverComparable(f.version) >= semverComparable(minVersion());
        if (f.versionOk) return f;
        if (!haveBad) { firstBad = f; haveBad = true; }   // usable but too old: report it unless a better one turns up
    }
    return haveBad ? firstBad : Found();
}

inline void adopt(const std::string& installDir, const Found& f) {
    std::error_code ec;
    std::filesystem::create_directories(installDir, ec);
    std::ofstream out(detail::locationFile(installDir), std::ios::trunc);
    out << f.root << "\n" << f.python << "\n" << (f.base == f.root ? std::string() : f.base) << "\n"
        << f.extraModelPaths << "\n";
    out.close();
    detail::invalidate();
}

// Forget an adopted install (back to our own copy under <installDir>/ComfyUI)
inline void forget(const std::string& installDir) {
    std::error_code ec;
    std::filesystem::remove(detail::locationFile(installDir), ec);
    detail::invalidate();
}

// Called before anything is installed. If we have no ComfyUI of our own and the user has one:
//   * usable and new enough  -> it is adopted (persisted) and true is returned: use it.
//   * unusable / too old     -> NOT adopted; the reason is stored for takeRejection() and false is
//                               returned: the caller must stop (no second copy is installed next to it).
//   * none found             -> true, nothing changes (our own copy gets installed as before).
// An install we already adopted, or have ourselves, is left alone (true).
inline bool adoptExistingIfAny(const std::string& installDir) {
    namespace fs = std::filesystem;
    if (isExternal(installDir)) return true;
    std::string own = root(installDir);
    std::error_code ec;
    if (fs::exists(own + "/main.py", ec)) return true;   // we have our own copy: it wins

    Found f = findExisting(own);
    if (f.root.empty()) return true;
    if (f.valid && f.versionOk) { adopt(installDir, f); return true; }

    // The info dialog shows ONE unwrapped line, so keep it short; the detail goes to the console.
    std::lock_guard<std::mutex> lock(detail::mutex());
    if (!f.valid) {
        printf("[ComfyUILocation] %s\n", f.problem.c_str());
        detail::rejection() = "Your ComfyUI has no Python environment EWOCvj2 can use.";
    } else {
        printf("[ComfyUILocation] ComfyUI at %s is version '%s', need %s or newer\n",
               f.root.c_str(), f.version.c_str(), minVersion());
        detail::rejection() = "Your ComfyUI is " +
            (f.version.empty() ? std::string("too old") : "v" + f.version) +
            ", v" + minVersion() + " or newer is needed. Please update it.";
    }
    return false;
}

// Passive variant for startup: adopt a usable, new-enough ComfyUI so models already in it are
// recognised, but never record a rejection (nothing was asked of the user yet).
inline void adoptExistingQuietly(const std::string& installDir) {
    namespace fs = std::filesystem;
    if (isExternal(installDir)) return;
    std::string own = root(installDir);
    std::error_code ec;
    if (fs::exists(own + "/main.py", ec)) return;
    Found f = findExisting(own);
    if (f.valid && f.versionOk) adopt(installDir, f);
}

// The user-facing reason adoptExistingIfAny() last refused an install; returned once, then cleared.
inline std::string takeRejection() {
    std::lock_guard<std::mutex> lock(detail::mutex());
    std::string s = detail::rejection();
    detail::rejection().clear();
    return s;
}

// Queue a one-line message for the info dialog (same channel as a refused ComfyUI)
inline void setRejection(const std::string& msg) {
    std::lock_guard<std::mutex> lock(detail::mutex());
    detail::rejection() = msg;
}

inline std::string peekRejection() {
    std::lock_guard<std::mutex> lock(detail::mutex());
    return detail::rejection();
}

} // namespace ComfyUILocation

#endif // COMFYUI_LOCATION_H
