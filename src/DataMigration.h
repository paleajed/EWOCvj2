/**
 * DataMigration.h
 *
 * One-time move of the data EWOCvj2 used to keep in %ProgramData%/EWOCvj2 (Windows) to the per-user folder
 * %LOCALAPPDATA%/EWOCvj2 - ComfyUI, its Python environments, scripts, models, datasets, preferences, ...
 * Only the ISF / FFGL / Compute Shaders effect folders stay in %ProgramData%.
 *
 * ComfyUI model files (<ComfyUI>/models/<type>/...) do not go to the new EWOCvj2 folder but to the shared
 * ComfyUI models folder (~/ComfyUI-Shared/models, see ComfyUILocation::sharedModelsDir), so ComfyUI Desktop can use
 * them too. The SAM3 model and other non-standard model folders stay inside the moved ComfyUI.
 *
 * Runs at program start, before anything touches the new folder. A machine without the old folder does nothing.
 * While it runs a small native window shows what is happening with a progress bar (plain Win32, so it needs
 * neither OpenGL nor the program's fonts, which do not exist yet at that point).
 *
 * Moves are done by renaming (instant on the same drive) and fall back to copy + delete (other drive, with
 * byte-accurate progress). Nothing is deleted until it has been copied. Files that cannot be moved (in use) are
 * left behind, the old folder is then kept and the move is tried again at the next start (three tries at most).
 *
 * macOS and Linux never used a machine-wide folder, so there only the ComfyUI models move to the shared models folder
 * (migrateModelsToShared; its progress window is a small SDL window instead of the Win32 one).
 *
 * Header-only (inline): used by start.cpp only.
 *
 * License: GPL3
 */

#ifndef DATA_MIGRATION_H
#define DATA_MIGRATION_H

#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#else
#include <SDL3/SDL.h>
#endif

#include <atomic>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <set>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "ComfyUILocation.h"

namespace DataMigration {
namespace fs = std::filesystem;

namespace detail {

struct State {
    std::atomic<uint64_t> total{0};
    std::atomic<uint64_t> done{0};
    std::atomic<bool> counting{true};    // still measuring what has to be moved
    std::atomic<bool> finished{false};
    std::atomic<int> leftovers{0};       // files that could not be moved
    std::mutex m;
    std::string status;
    void setStatus(const std::string& s) { std::lock_guard<std::mutex> l(m); status = s; }
    std::string getStatus() { std::lock_guard<std::mutex> l(m); return status; }
};
inline State& state() { static State s; return s; }

inline std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// ComfyUI model folders whose content moves to the shared models folder (the ones ComfyUI itself defines and ComfyUI
// Desktop reads from the shared folder; our yaml in ComfyUILocation::extraModelPathsConfig lists the same ones)
inline bool isSharedType(const std::string& type) {
    return ComfyUILocation::isStandardModelType(type);
}

// Loose files in a model folder that are model weights (anything else - put_*_here placeholders, ... - belongs to the
// ComfyUI checkout and stays with it)
inline bool isModelFile(const fs::path& p) {
    static const std::set<std::string> exts = { ".safetensors", ".ckpt", ".pt", ".pth", ".bin", ".gguf", ".onnx", ".sft",
        ".pkl", ".msgpack" };
    return exts.count(lower(p.extension().string())) > 0;
}

inline void clearReadOnly(const fs::path& p) {
    std::error_code ec;
    fs::permissions(p, fs::perms::owner_write, fs::perm_options::add, ec);
}

// remove that also deals with the read-only files git leaves in .git/objects
inline bool removeFile(const fs::path& p) {
    std::error_code ec;
    if (fs::remove(p, ec) || !ec) return true;
    clearReadOnly(p);
    ec.clear();
    fs::remove(p, ec);
    return !ec;
}

inline bool removeTree(const fs::path& dir) {
    std::error_code ec;
    if (!fs::exists(dir, ec)) return true;
    fs::remove_all(dir, ec);
    if (!ec) return true;
    // some file was read-only: clear it everywhere and retry
    for (auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        clearReadOnly(it->path());
    }
    ec.clear();
    fs::remove_all(dir, ec);
    return !ec;
}

inline uint64_t sizeOfTree(const fs::path& p) {
    std::error_code ec;
    if (fs::is_symlink(p, ec)) return 0;
    if (fs::is_regular_file(p, ec)) { auto s = fs::file_size(p, ec); return ec ? 0 : (uint64_t)s; }
    uint64_t sum = 0;
    for (auto it = fs::recursive_directory_iterator(p, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code e2;
        if (it->is_regular_file(e2) && !it->is_symlink(e2)) {
            auto s = it->file_size(e2);
            if (!e2) sum += (uint64_t)s;
        }
    }
    return sum;
}

// Copies src to dst in chunks so the progress bar keeps moving through multi-GB models. Writes to a temporary
// name first: a copy that was interrupted never looks like a finished file.
inline bool copyFileChunked(const fs::path& src, const fs::path& dst) {
    fs::path part = dst;
    part += ".ewocpart";
    {
        std::ifstream in(src, std::ios::binary);
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        if (!in || !out) return false;
        std::vector<char> buf(4 * 1024 * 1024);
        while (in) {
            in.read(buf.data(), (std::streamsize)buf.size());
            std::streamsize n = in.gcount();
            if (n <= 0) break;
            out.write(buf.data(), n);
            if (!out) { out.close(); std::error_code ec; fs::remove(part, ec); return false; }
            state().done += (uint64_t)n;
        }
        out.flush();
        if (!out) { out.close(); std::error_code ec; fs::remove(part, ec); return false; }
    }
    std::error_code ec;
    fs::rename(part, dst, ec);
    if (ec) { fs::remove(part, ec); return false; }
    return true;
}

// Moves one file. keepExisting: a different file already at dst is kept (model files other software may have put
// into the shared folder); otherwise it is replaced.
inline void moveFile(const fs::path& src, const fs::path& dst, bool keepExisting) {
    State& st = state();
    std::error_code ec;
    uint64_t size = (uint64_t)fs::file_size(src, ec);
    if (ec) size = 0;
    st.setStatus(src.filename().string());

    if (fs::exists(dst, ec)) {
        uint64_t dsize = (uint64_t)fs::file_size(dst, ec);
        if (!ec && dsize == size) {                 // already there (an earlier try, or the same model twice)
            if (!removeFile(src)) st.leftovers++;
            st.done += size;
            return;
        }
        if (keepExisting) {
            std::cerr << "[DataMigration] keeping existing " << dst.string() << " (differs from " << src.string() << ")" << std::endl;
            st.leftovers++;
            st.done += size;
            return;
        }
        removeFile(dst);
    }
    fs::create_directories(dst.parent_path(), ec);

    ec.clear();
    fs::rename(src, dst, ec);
    if (!ec) { st.done += size; return; }

    // other drive, or the file is locked: copy it, then delete the original
    uint64_t before = st.done.load();
    if (!copyFileChunked(src, dst)) {
        std::cerr << "[DataMigration] could not copy " << src.string() << " -> " << dst.string() << std::endl;
        st.done = before + size;
        st.leftovers++;
        return;
    }
    if (!removeFile(src)) {
        std::cerr << "[DataMigration] copied but could not remove " << src.string() << " (in use?)" << std::endl;
        st.leftovers++;
    }
}

// Moves a file or a whole folder. A folder whose target does not exist yet is renamed in one go.
inline void moveEntry(const fs::path& src, const fs::path& dst, bool keepExisting) {
    State& st = state();
    std::error_code ec;
    if (fs::is_symlink(src, ec)) {                  // none expected; never follow them
        std::cerr << "[DataMigration] skipping symbolic link " << src.string() << std::endl;
        st.leftovers++;
        return;
    }
    if (fs::is_directory(src, ec)) {
        if (!fs::exists(dst, ec)) {
            uint64_t size = sizeOfTree(src);
            fs::create_directories(dst.parent_path(), ec);
            ec.clear();
            fs::rename(src, dst, ec);
            if (!ec) { st.done += size; st.setStatus(src.filename().string()); return; }
        }
        fs::create_directories(dst, ec);
        std::vector<fs::path> children;
        for (const auto& e : fs::directory_iterator(src, ec)) children.push_back(e.path());
        for (const auto& c : children) moveEntry(c, dst / c.filename(), keepExisting);
        std::error_code rec;
        fs::remove(src, rec);                       // only succeeds when empty
        return;
    }
    moveFile(src, dst, keepExisting);
}

// <oldRoot>/ComfyUI/ComfyUI/models: standard model folders to the shared models folder, the rest stays
inline void moveComfyModels(const fs::path& modelsSrc, const fs::path& modelsDst, const fs::path& shared) {
    std::error_code ec;
    std::vector<fs::path> types;
    for (const auto& e : fs::directory_iterator(modelsSrc, ec)) types.push_back(e.path());
    for (const auto& typePath : types) {
        std::string type = typePath.filename().string();
        if (!fs::is_directory(typePath, ec) || !isSharedType(type)) {
            moveEntry(typePath, modelsDst / type, false);
            continue;
        }
        std::vector<fs::path> children;
        for (const auto& e : fs::directory_iterator(typePath, ec)) children.push_back(e.path());
        for (const auto& c : children) {
            bool toShared = fs::is_directory(c, ec) || isModelFile(c);
            if (toShared) moveEntry(c, shared / type / c.filename(), true);
            else moveEntry(c, modelsDst / type / c.filename(), false);
        }
        std::error_code rec;
        fs::remove(typePath, rec);
    }
}

inline std::string attemptsFile(const fs::path& newRoot) { return (newRoot / "migration_attempts.txt").string(); }

inline int readAttempts(const fs::path& newRoot) {
    std::ifstream f(attemptsFile(newRoot));
    int n = 0;
    if (f) f >> n;
    return n;
}

inline void writeAttempts(const fs::path& newRoot, int n) {
    std::error_code ec;
    fs::create_directories(newRoot, ec);
    std::ofstream f(attemptsFile(newRoot), std::ios::trunc);
    if (f) f << n << "\n";
}

// The worker: measures, then moves everything
inline void migrate(const fs::path& oldRoot, const fs::path& newRoot, const fs::path& shared) {
    State& st = state();
    std::error_code ec;
    st.setStatus("Preparing...");
    st.total = sizeOfTree(oldRoot);
    st.counting = false;
    fs::create_directories(newRoot, ec);

    std::vector<fs::path> top;
    for (const auto& e : fs::directory_iterator(oldRoot, ec)) top.push_back(e.path());
    for (const auto& t : top) {
        std::string name = t.filename().string();
        if (name == "ComfyUI" && fs::is_directory(t, ec)) {
            // <old>/ComfyUI holds our checkout in ComfyUI/ComfyUI (models inside) next to workflows, inputs, ...
            std::vector<fs::path> inside;
            for (const auto& e : fs::directory_iterator(t, ec)) inside.push_back(e.path());
            for (const auto& i : inside) {
                if (i.filename() == "ComfyUI" && fs::is_directory(i, ec)) {
                    std::vector<fs::path> comfy;
                    for (const auto& e : fs::directory_iterator(i, ec)) comfy.push_back(e.path());
                    for (const auto& c : comfy) {
                        if (c.filename() == "models" && fs::is_directory(c, ec))
                            moveComfyModels(c, newRoot / "ComfyUI" / "ComfyUI" / "models", shared);
                        else
                            moveEntry(c, newRoot / "ComfyUI" / "ComfyUI" / c.filename(), false);
                    }
                    std::error_code rec;
                    fs::remove(i, rec);
                } else {
                    moveEntry(i, newRoot / "ComfyUI" / i.filename(), false);
                }
            }
            std::error_code rec;
            fs::remove(t, rec);
        } else {
            moveEntry(t, newRoot / t.filename(), false);
        }
    }
    st.done = st.total.load();
}

// ---- progress window ------------------------------------------------------------------------------------------
#ifdef _WIN32

inline std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

inline std::wstring sizeText(uint64_t bytes) {
    wchar_t buf[64];
    if (bytes >= (1ull << 30)) swprintf(buf, 64, L"%.1f GB", bytes / double(1ull << 30));
    else swprintf(buf, 64, L"%.0f MB", bytes / double(1ull << 20));
    return buf;
}

inline void paintWindow(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC wdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    HDC dc = CreateCompatibleDC(wdc);
    HBITMAP bmp = CreateCompatibleBitmap(wdc, rc.right, rc.bottom);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);

    FillRect(dc, &rc, GetSysColorBrush(COLOR_WINDOW));
    HFONT font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HFONT bold = CreateFontW(-18, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, bold);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));

    RECT r = { 20, 16, rc.right - 20, 44 };
    DrawTextW(dc, L"Migrating the AI modules", -1, &r, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(dc, font);
    r = { 20, 50, rc.right - 20, 112 };
    DrawTextW(dc, L"The AI modules (ComfyUI, models and Python environments) are being moved to their new location. "
                  L"This can take a few minutes. Please be patient and do not close the program.",
              -1, &r, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);

    State& st = state();
    uint64_t total = st.total.load(), done = st.done.load();
    double frac = (st.counting || total == 0) ? 0.0 : (std::min)(1.0, (double)done / (double)total);

    RECT bar = { 20, 120, rc.right - 20, 144 };
    HBRUSH border = CreateSolidBrush(RGB(150, 150, 150));
    FrameRect(dc, &bar, border);
    DeleteObject(border);
    RECT fill = { bar.left + 2, bar.top + 2, bar.left + 2 + (LONG)((bar.right - bar.left - 4) * frac), bar.bottom - 2 };
    HBRUSH fillBrush = CreateSolidBrush(RGB(48, 128, 224));
    FillRect(dc, &fill, fillBrush);
    DeleteObject(fillBrush);

    std::wstring line;
    if (st.counting || total == 0) line = L"Preparing...";
    else {
        wchar_t pct[16];
        swprintf(pct, 16, L"%d%%", (int)(frac * 100.0));
        line = std::wstring(pct) + L"   (" + sizeText(done) + L" of " + sizeText(total) + L")";
    }
    r = { 20, 150, rc.right - 20, 172 };
    DrawTextW(dc, line.c_str(), -1, &r, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(dc, RGB(110, 110, 110));
    std::wstring cur = widen(st.getStatus());
    r = { 20, 174, rc.right - 20, 196 };
    DrawTextW(dc, cur.c_str(), -1, &r, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    SelectObject(dc, oldFont);
    DeleteObject(font);
    DeleteObject(bold);
    BitBlt(wdc, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(hwnd, &ps);
}

inline LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE:
            SetTimer(hwnd, 1, 100, nullptr);
            return 0;
        case WM_TIMER:
            if (state().finished) { KillTimer(hwnd, 1); DestroyWindow(hwnd); }
            else InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            paintWindow(hwnd);
            return 0;
        case WM_CLOSE:
            return 0;                               // not while files are being moved
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// Shows the window and runs its message loop on this thread until the worker is finished
inline void runWindow() {
    HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = windowProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));   // IDC_ARROW (the macro is the ANSI string type in a non-UNICODE build)
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"EWOCvj2MigrationWindow";
    RegisterClassExW(&wc);

    const int w = 560, h = 240;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    HWND hwnd = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_TOPMOST, wc.lpszClassName, L"EWOCvj2",
                                WS_POPUP | WS_CAPTION, x, y, w, h, nullptr, nullptr, inst, nullptr);
    if (!hwnd) {                                    // no window: the worker simply runs without a display
        while (!state().finished) Sleep(100);
        return;
    }
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    UpdateWindow(hwnd);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

#else   // macOS / Linux: a small SDL window (software renderer, SDL's built-in debug font) with the same information

inline void runWindow() {
    SDL_Window* win = SDL_CreateWindow("EWOCvj2", 640, 220, 0);
    SDL_Renderer* ren = win ? SDL_CreateRenderer(win, SDL_SOFTWARE_RENDERER) : nullptr;   // software: never touches our GL context
    if (!ren) {                                     // no window: the worker simply runs without a display
        if (win) SDL_DestroyWindow(win);
        while (!state().finished) SDL_Delay(100);
        return;
    }
    State& st = state();
    while (!st.finished) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {}               // quit/close requests are ignored while files are being moved

        uint64_t total = st.total.load(), done = st.done.load();
        double frac = (st.counting || total == 0) ? 0.0 : (std::min)(1.0, (double)done / (double)total);

        SDL_SetRenderDrawColor(ren, 32, 32, 36, 255);
        SDL_RenderClear(ren);
        SDL_SetRenderScale(ren, 1.5f, 1.5f);        // logical size 426 x 146
        SDL_SetRenderDrawColor(ren, 235, 235, 235, 255);
        SDL_RenderDebugText(ren, 12, 10, "Migrating the AI modules");
        SDL_SetRenderDrawColor(ren, 190, 190, 190, 255);
        SDL_RenderDebugText(ren, 12, 28, "The downloaded ComfyUI models are being moved to");
        SDL_RenderDebugText(ren, 12, 38, "the shared ComfyUI models folder (ComfyUI-Shared).");
        SDL_RenderDebugText(ren, 12, 54, "This can take a few minutes. Please be patient");
        SDL_RenderDebugText(ren, 12, 64, "and do not close the program.");

        SDL_FRect bar = { 12.0f, 84.0f, 402.0f, 16.0f };
        SDL_SetRenderDrawColor(ren, 150, 150, 150, 255);
        SDL_RenderRect(ren, &bar);
        SDL_FRect fill = { bar.x + 2.0f, bar.y + 2.0f, (bar.w - 4.0f) * (float)frac, bar.h - 4.0f };
        SDL_SetRenderDrawColor(ren, 48, 128, 224, 255);
        SDL_RenderFillRect(ren, &fill);

        char line[96];
        if (st.counting || total == 0) snprintf(line, sizeof(line), "Preparing...");
        else snprintf(line, sizeof(line), "%d%%   (%.1f of %.1f GB)", (int)(frac * 100.0),
                      done / double(1ull << 30), total / double(1ull << 30));
        SDL_SetRenderDrawColor(ren, 235, 235, 235, 255);
        SDL_RenderDebugText(ren, 12, 108, line);
        std::string cur = st.getStatus();
        if (cur.size() > 50) cur = cur.substr(0, 47) + "...";
        SDL_SetRenderDrawColor(ren, 140, 140, 140, 255);
        SDL_RenderDebugText(ren, 12, 122, cur.c_str());
        SDL_RenderPresent(ren);
        SDL_Delay(50);
    }
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
}

#endif

} // namespace detail

#ifdef _WIN32

// True when oldRoot (%ProgramData%/EWOCvj2) still holds something that has to be moved
inline bool needed(const std::string& oldRoot, const std::string& newRoot) {
    std::error_code ec;
    if (!fs::is_directory(oldRoot, ec)) return false;
    if (fs::equivalent(oldRoot, newRoot, ec)) return false;
    if (fs::directory_iterator(oldRoot, ec) == fs::directory_iterator()) {
        fs::remove(oldRoot, ec);                    // empty leftover
        return false;
    }
    return detail::readAttempts(newRoot) < 3;
}

// Call at program start (Windows) once the three folders are known.
//   oldRoot  = %ProgramData%/EWOCvj2        newRoot = %LOCALAPPDATA%/EWOCvj2
//   shared   = ~/ComfyUI-Shared/models
inline void runIfNeeded(const std::string& oldRoot, const std::string& newRoot, const std::string& shared) {
    if (!needed(oldRoot, newRoot)) return;
    std::cerr << "[DataMigration] moving " << oldRoot << " -> " << newRoot << " (models -> " << shared << ")" << std::endl;
    ComfyUILocation::ensureSharedModelsDir();

    detail::State& st = detail::state();
    detail::writeAttempts(newRoot, detail::readAttempts(newRoot) + 1);

    std::thread worker([&]() {
        try {
            detail::migrate(oldRoot, newRoot, shared.empty() ? fs::path(newRoot) / "ComfyUI" / "ComfyUI" / "models" : fs::path(shared));
        } catch (const std::exception& e) {
            std::cerr << "[DataMigration] failed: " << e.what() << std::endl;
            st.leftovers++;
        }
        st.finished = true;
    });
    detail::runWindow();
    worker.join();

    if (st.leftovers == 0 && detail::removeTree(oldRoot)) {
        std::cerr << "[DataMigration] done, " << oldRoot << " removed" << std::endl;
        std::error_code ec;
        fs::remove(detail::attemptsFile(newRoot), ec);
    } else {
        std::cerr << "[DataMigration] finished with " << st.leftovers.load() << " file(s) left in " << oldRoot << std::endl;
        std::wstring msg = L"Some files of the AI modules could not be moved (probably in use by another program):\n\n" +
                           detail::widen(oldRoot) +
                           L"\n\nThey are left where they were. EWOCvj2 will try again the next time it starts.";
        MessageBoxW(nullptr, msg.c_str(), L"EWOCvj2", MB_OK | MB_ICONINFORMATION | MB_TOPMOST);
    }
}

// The installer cannot put the bundled data (style models, scripts, ComfyUI workflows, custom nodes) into the
// per-user folder itself - it runs elevated, possibly as another account, so its "local app data" is not the user's.
// It installs them next to the exe, in <exe folder>/data, and this copies what is new into the user's EWOCvj2 folder
// (like start.cpp does on macOS from the app bundle). Files already there are only replaced by newer ones, so models
// the user trained and workflows/scripts the user edited later stay as they are.
inline void deployBundledData(const std::string& dataRoot) {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    if (n == 0) return;
    fs::path src = fs::path(std::wstring(buf, n)).parent_path() / "data";
    std::error_code ec;
    if (!fs::is_directory(src, ec)) return;           // a development build: the CMake post-build step deploys instead

    fs::path root = fs::path(dataRoot);
    auto copyDir = [&](const fs::path& from, const fs::path& to) {
        std::error_code e;
        if (!fs::is_directory(from, e)) return;
        fs::create_directories(to, e);
        e.clear();
        fs::copy(from, to, fs::copy_options::update_existing | fs::copy_options::recursive, e);
        if (e) std::cerr << "[DataMigration] could not deploy " << from.string() << " -> " << to.string() << ": " << e.message() << std::endl;
    };
    copyDir(src / "scripts", root / "scripts");
    copyDir(src / "models", root / "models");
    copyDir(src / "ComfyUI" / "workflows", root / "ComfyUI" / "workflows");
    // custom nodes: staged (copied into a user-owned ComfyUI when the server starts, see videogenroom.cpp) and put
    // into our own ComfyUI
    copyDir(src / "custom_nodes", root / "ComfyUI" / "bundled_custom_nodes");
    copyDir(src / "custom_nodes", root / "ComfyUI" / "ComfyUI" / "custom_nodes");
}

#else

// macOS / Linux: the data folder was always per-user, so only the ComfyUI models that earlier versions downloaded into
// <dataRoot>/ComfyUI/ComfyUI/models/<type>/ move, to the shared models folder (~/ComfyUI-Shared/models). Does nothing
// when there are none. The progress window only appears when the move takes longer than a second (a rename within
// one drive is instant). Call from the main thread, with SDL initialised.
//   dataRoot = mainprogram->programData + "/EWOCvj2"      shared = ComfyUILocation::sharedModelsDir()
inline void migrateModelsToShared(const std::string& dataRoot, const std::string& shared) {
    std::error_code ec;
    fs::path models = fs::path(dataRoot) / "ComfyUI" / "ComfyUI" / "models";
    if (shared.empty() || !fs::is_directory(models, ec)) return;

    struct Item { fs::path src, dst; };
    std::vector<Item> items;
    for (const auto& typeEntry : fs::directory_iterator(models, ec)) {
        std::string type = typeEntry.path().filename().string();
        if (!typeEntry.is_directory(ec) || !detail::isSharedType(type)) continue;
        std::error_code cec;
        for (const auto& child : fs::directory_iterator(typeEntry.path(), cec)) {
            if (child.is_directory(cec) || detail::isModelFile(child.path()))
                items.push_back({ child.path(), fs::path(shared) / type / child.path().filename() });
        }
    }
    if (items.empty()) return;
    if (detail::readAttempts(dataRoot) >= 3) return;
    detail::writeAttempts(dataRoot, detail::readAttempts(dataRoot) + 1);
    ComfyUILocation::ensureSharedModelsDir();
    std::cerr << "[DataMigration] moving " << items.size() << " model file(s)/folder(s) of " << models.string()
              << " to " << shared << std::endl;

    detail::State& st = detail::state();
    std::thread worker([&]() {
        try {
            st.setStatus("Preparing...");
            uint64_t total = 0;
            for (const auto& it : items) total += detail::sizeOfTree(it.src);
            st.total = total;
            st.counting = false;
            for (const auto& it : items) detail::moveEntry(it.src, it.dst, true);
            st.done = st.total.load();
        } catch (const std::exception& e) {
            std::cerr << "[DataMigration] failed: " << e.what() << std::endl;
            st.leftovers++;
        }
        st.finished = true;
    });
    for (int i = 0; i < 20 && !st.finished; i++) SDL_Delay(50);   // quick moves need no window
    if (!st.finished) detail::runWindow();
    worker.join();

    if (st.leftovers == 0) {
        std::cerr << "[DataMigration] done" << std::endl;
        fs::remove(detail::attemptsFile(dataRoot), ec);
    } else {
        std::cerr << "[DataMigration] finished with " << st.leftovers.load()
                  << " model(s) left in " << models.string() << " (tried again at next start)" << std::endl;
    }
}

#endif // _WIN32

} // namespace DataMigration

#endif // DATA_MIGRATION_H
