// Reads the visible interface elements on a plugin-owned thread, and writes the dump files.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "plugin_sdk/PluginSDK.h"
#include "Finder.h"
#include "third_party/nlohmann/json.hpp"
#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <unordered_set>

namespace tip {
using nlohmann::json;
inline bool writeFile(const std::filesystem::path& file, const std::string& text) {
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.flush();
    return out.good();
}
class Watcher {
public:
    std::atomic<bool> guess{true}, record{true};
    explicit Watcher(const PluginSDK::Context* ctx) : m_ctx(ctx) {}
    ~Watcher() { stop(); }
    void start(std::filesystem::path dir, std::string version) {
        if (m_thread.joinable()) return;
        m_dir = std::move(dir) / "dumps"; m_version = std::move(version);
        m_stop = false; m_faults = 0;
        m_thread = std::thread([this] { loop(); });
    }
    // After this returns the thread makes no host call.
    void stop() {
        { std::lock_guard lock(m_mutex); m_stop = true; }
        m_wake.notify_all();
        if (m_thread.joinable()) m_thread.join();
        std::lock_guard lock(m_mutex);
        m_found.clear();
    }
    bool running() const { return m_thread.joinable(); }
    std::vector<Found> found() const { std::lock_guard lock(m_mutex); return m_found; }
    void dumpIn(int ms) { m_dumpAt = GetTickCount64() + ms; }
    int faults() const { return m_faults; }
    int written() const { return m_written; }
    int elements() const { return m_elements; }

private:
    const PluginSDK::Context* m_ctx;
    std::thread m_thread;
    mutable std::mutex m_mutex;         // never held during a host call
    std::condition_variable m_wake;
    bool m_stop = false;
    std::vector<Found> m_found;
    std::atomic<int> m_faults{0}, m_written{0}, m_elements{0};
    std::atomic<uint64_t> m_dumpAt{0};
    std::filesystem::path m_dir;
    std::string m_version;
    // Watcher thread only.
    Finder m_finder;
    std::unordered_map<uintptr_t, std::string> m_names;
    uint64_t m_area = 0, m_gridAt = 0, m_stillAt = 0, m_lastDump = 0;
    bool m_gridOpen = false, m_dumpedHere = false;
    POINT m_still{};
    static constexpr int kPerSession = 60, kKept = 60;

    void loop() {
        for (;;) {
            const bool ok = guarded(this);
            if (!ok) { ++m_faults; publish({}); m_names.clear(); m_finder.reset(); }
            std::unique_lock lock(m_mutex);
            if (m_wake.wait_for(lock, std::chrono::milliseconds(!ok ? 2000 : m_gridOpen ? 40 : 90), [&] { return m_stop; })) return;
        }
    }
    // The host guards only its own calls into the plugin, not this thread.
    static bool guarded(Watcher* self) {
        __try { return self->caught(); }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
    bool caught() { try { step(); return true; } catch (...) { return false; } }
    void publish(std::vector<Found> f) { std::lock_guard lock(m_mutex); m_found = std::move(f); }

    void step() {
        auto& g = m_ctx->Game;
        const HWND window = g.GetGameWindow();
        const auto screen = g.GetScreenSize();
        POINT p{};
        if (!g.IsInGame() || !g.IsForeground() || g.IsMenuVisible() || screen.Height <= 0 || screen.Width <= 0 ||
            !window || !GetCursorPos(&p) || !ScreenToClient(window, &p)) { publish({}); m_finder.reset(); m_gridOpen = false; return; }
        const auto now = GetTickCount64();
        const auto area = static_cast<uint64_t>(g.GetAreaChangeCounter());
        if (area != m_area) { m_area = area; m_names.clear(); m_finder.reset(); }
        if (now - m_gridAt > 300) {
            // Is a bag, stash or shop on screen? The answer to the scan is taken on the next round.
            m_gridAt = now; m_gridOpen = false;
            for (auto& i : m_ctx->Inventory.GetAll()) m_gridOpen |= i.Grid.Valid && i.Grid.CellSize > 0;
            m_ctx->Inventory.Scan(-1);
        }
        const auto nodes = walk(3, 1500);
        m_elements = static_cast<int>(nodes.size());
        const auto found = m_finder.update(nodes, static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(screen.Width), static_cast<float>(screen.Height), now, guess && m_gridOpen);
        publish(found);

        if (std::abs(p.x - m_still.x) > 6 || std::abs(p.y - m_still.y) > 6) { m_still = p; m_stillAt = now; m_dumpedHere = false; }
        const uint64_t asked = m_dumpAt;
        const bool byButton = asked && now >= asked;
        const bool resting = record && (m_gridOpen || !found.empty()) && !m_dumpedHere && now - m_stillAt >= 500 && now - m_lastDump >= 1500 && m_written < kPerSession;
        if (!byButton && !resting) return;
        if (byButton) m_dumpAt = 0;
        m_dumpedHere = true; m_lastDump = now;
        dump(byButton ? "button" : "resting pointer", p, static_cast<float>(screen.Width), static_cast<float>(screen.Height), found);
    }
    // The visible elements, breadth first below both roots. Hidden branches are left out.
    std::vector<Node> walk(int maxDepth, size_t limit) {
        auto& ui = m_ctx->Ui;
        std::vector<Node> out;
        std::unordered_set<uintptr_t> seen;
        auto add = [&](uintptr_t id, int parent, int index, int depth) {
            if (!id || out.size() >= limit || !seen.insert(id).second || !ui.IsVisible(id)) return;
            Node n; n.id = id; n.parent = parent; n.index = index; n.depth = depth;
            out.push_back(std::move(n));
        };
        add(ui.GetUiRoot(), -1, 0, 0);
        add(ui.GetGameUiRoot(), -1, 1, 0);
        for (size_t i = 0; i < out.size() && out.size() < limit; ++i) {
            if (out[i].depth >= maxDepth) continue;
            const auto children = ui.GetChildren(out[i].id);
            for (size_t c = 0; c < children.size(); ++c) add(children[c], static_cast<int>(i), static_cast<int>(c), out[i].depth + 1);
        }
        std::vector<uintptr_t> ids;
        for (auto& n : out) ids.push_back(n.id);
        const auto rects = ui.ComputeScreenRects(ids);
        if (m_names.size() > 20000) m_names.clear();
        for (size_t i = 0; i < out.size(); ++i) {
            auto& r = rects[i];
            out[i].ok = r.ok && std::isfinite(r.x + r.y + r.w + r.h) && r.w > 0 && r.h > 0;
            out[i].rect = {r.x, r.y, r.w, r.h};
            auto [it, fresh] = m_names.try_emplace(out[i].id);
            if (fresh) it->second = ui.GetControlName(out[i].id);
            out[i].name = it->second;
        }
        return out;
    }
    void dump(const char* reason, POINT p, float w, float h, const std::vector<Found>& found) {
        auto& ui = m_ctx->Ui;
        const auto nodes = walk(24, 6000);
        json j{{"plugin", "poe_tooltip"}, {"version", m_version}, {"reason", reason}, {"screen", {w, h}}, {"pointer", {p.x, p.y}},
               {"grid_open", m_gridOpen}, {"read_failures", m_faults.load()}, {"game_root", hex(ui.GetGameUiRoot())}, {"ui_root", hex(ui.GetUiRoot())}};
        j["found"] = json::array();
        for (auto& f : found) j["found"].push_back({{"id", hex(f.id)}, {"named", f.named}, {"rect", box(f.rect)}});
        auto& list = j["elements"] = json::array();
        for (auto& n : nodes) {
            json e{{"id", hex(n.id)}, {"parent", n.parent}, {"index", n.index}, {"depth", n.depth}, {"rect", box(n.rect)}};
            if (!n.ok) e["no_rect"] = true;
            if (!n.name.empty()) e["name"] = n.name;
            if (auto t = ui.GetText(n.id); !t.empty()) e["text"] = t.substr(0, 80);
            if (auto t = ui.GetStringId(n.id); !t.empty()) e["string_id"] = t.substr(0, 80);
            list.push_back(std::move(e));
        }
        SYSTEMTIME t;
        GetLocalTime(&t);
        char name[64];
        snprintf(name, sizeof(name), "dump-%04d%02d%02d-%02d%02d%02d-%03d.json", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
        if (!writeFile(m_dir / name, j.dump(-1, ' ', false, json::error_handler_t::replace))) return;
        ++m_written;
        std::error_code ec;
        std::vector<std::filesystem::path> old;
        for (std::filesystem::directory_iterator it(m_dir, ec), end; !ec && it != end; it.increment(ec)) {
            const auto n = it->path().filename().wstring();
            if (n.starts_with(L"dump-") && n.ends_with(L".json")) old.push_back(it->path());
        }
        std::sort(old.begin(), old.end());
        for (size_t i = 0; i + kKept < old.size(); ++i) std::filesystem::remove(old[i], ec);
    }
    static std::string hex(uintptr_t v) { char b[24]; snprintf(b, sizeof(b), "%llx", static_cast<unsigned long long>(v)); return b; }
    static json box(const Rect& r) { auto f = [](float v) { return std::isfinite(v) ? std::round(v * 10) / 10 : 0.f; }; return {f(r.x), f(r.y), f(r.w), f(r.h)}; }
};
}
