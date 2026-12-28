// Reads the visible interface elements on a plugin-owned thread, and writes the dump files.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "plugin_sdk/PluginSDK.h"
#include "Links.h"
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
    static inline bool (*pointer)(HWND, POINT&) = [](HWND window, POINT& p) { return GetCursorPos(&p) && ScreenToClient(window, &p); };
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
    Links m_links;
    std::vector<Found> m_linked;
    Rect m_tile;                        // the hovered element that m_linked belongs to
    int m_tries = 0;
    uint64_t m_triedAt = 0;
    json m_lastSearch;
    static constexpr int kPerSession = 60, kKept = 60;

    void loop() {
        for (;;) {
            const bool ok = guarded(this);
            if (!ok) { ++m_faults; publish({}); m_names.clear(); m_finder.reset(); forget(); }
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
            !window || !pointer(window, p)) { publish({}); m_finder.reset(); forget(); m_gridOpen = false; return; }
        const auto now = GetTickCount64();
        const auto area = static_cast<uint64_t>(g.GetAreaChangeCounter());
        if (area != m_area) { m_area = area; m_names.clear(); m_finder.reset(); forget(); }
        if (now - m_gridAt > 300) {
            // Is a bag, stash or shop on screen? The answer to the scan is taken on the next round.
            m_gridAt = now; m_gridOpen = false;
            for (auto& i : m_ctx->Inventory.GetAll()) m_gridOpen |= i.Grid.Valid && i.Grid.CellSize > 0;
            m_ctx->Inventory.Scan(-1);
        }
        const auto nodes = walk(3, 1500);
        m_elements = static_cast<int>(nodes.size());
        auto found = m_finder.update(nodes, static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(screen.Width), static_cast<float>(screen.Height), now, guess && m_gridOpen);
        const float px = static_cast<float>(p.x), py = static_cast<float>(p.y), w = static_cast<float>(screen.Width), h = static_cast<float>(screen.Height);
        if (std::none_of(found.begin(), found.end(), [](auto& f) { return f.named; })) {
            const bool searching = guess && m_gridOpen;
            if (!searching || (m_tile.w > 0 && !m_tile.contains(px, py))) forget();
            const bool had = !m_linked.empty();
            std::erase_if(m_linked, [&](auto& f) { return !m_ctx->Ui.IsVisible(f.id); });
            if (had && m_linked.empty()) m_tries = 0;
            if (searching && m_linked.empty() && now - m_stillAt >= 60 && now - m_triedAt >= 120 && m_tries < 8) { m_triedAt = now; follow(px, py, w, h, ++m_tries == 4 || m_tries == 8); }
            if (!m_linked.empty()) found = m_linked;
        }
        publish(found);

        if (std::abs(p.x - m_still.x) > 6 || std::abs(p.y - m_still.y) > 6) { m_still = p; m_stillAt = now; m_dumpedHere = false; if (m_linked.empty()) m_tries = 0; }
        const uint64_t asked = m_dumpAt;
        const bool byButton = asked && now >= asked;
        const bool resting = record && (m_gridOpen || !found.empty()) && !m_dumpedHere && now - m_stillAt >= 1100 && now - m_lastDump >= 1500 && m_written < kPerSession;
        if (!byButton && !resting) return;
        if (byButton) m_dumpAt = 0;
        m_dumpedHere = true; m_lastDump = now;
        dump(byButton ? "button" : "resting pointer", p, static_cast<float>(screen.Width), static_cast<float>(screen.Height), found);
    }
    void forget() { m_linked.clear(); m_tile = {}; m_tries = 0; }
    // Searches the memory of the elements under the pointer for a tooltip that belongs to them.
    void follow(float px, float py, float w, float h, bool deep) {
        const ReadMemory read = [&](uintptr_t a, void* b, size_t n) { return m_ctx->Memory.Read(a, b, n); };
        const auto nodes = walk(24, 6000);
        m_links.learn(nodes, read);
        std::unordered_set<uintptr_t> known;
        std::vector<const Node*> under, others;
        const float k = h / 1440;
        for (auto& n : nodes) {
            known.insert(n.id);
            if (n.ok && n.rect.contains(px, py) && n.rect.w <= 300 * k && n.rect.h <= 500 * k) under.push_back(&n);
            if (n.depth == 0 || (!n.ok && std::hypot(n.rect.x - px, n.rect.y - py) < 4)) others.push_back(&n);   // the roots, and what follows the pointer
        }
        std::stable_sort(under.begin(), under.end(), [](auto* a, auto* b) { return a->rect.w * a->rect.h < b->rect.w * b->rect.h; });
        if (under.size() > 4) under.resize(4);
        m_tile = {px - 4, py - 4, 8, 8};
        for (auto* n : under) if (n->rect.w >= 45 * k && n->rect.h >= 45 * k) { m_tile = n->rect; break; }     // the item, not its stack size
        const auto own = under.size();
        under.insert(under.end(), others.begin(), others.begin() + std::min<size_t>(others.size(), 6));
        m_lastSearch = {{"self_offset", m_links.selfOffset}, {"deep", deep}, {"try", m_tries}, {"searched", json::array()}, {"links", json::array()}};
        std::vector<Found> best;
        for (size_t i = 0; i < under.size(); ++i) {
            const auto* from = under[i];
            const auto links = m_links.search(from->id, known, read, deep && i < own);
            m_lastSearch["searched"].push_back({{"id", hex(from->id)}, {"rect", box(from->rect)}, {"links", links.size()}});
            for (auto& l : links) {
                const auto part = subtree({l.id}, 8, 400);
                json parts = json::array();
                bool text = false;
                for (auto& n : part) {
                    const auto t = m_ctx->Ui.GetText(n.id);
                    text |= !t.empty();
                    if (parts.size() < 25) parts.push_back({{"depth", n.depth}, {"rect", box(n.rect)}, {"ok", n.ok}, {"name", n.name}, {"text", t.substr(0, 60)}});
                }
                const auto e = m_ctx->Ui.Read(l.id);
                if (m_lastSearch["links"].size() < 80)
                    m_lastSearch["links"].push_back({{"from", hex(l.from)}, {"offset", l.offset}, {"second", l.second}, {"id", hex(l.id)}, {"visible", m_ctx->Ui.IsVisible(l.id)},
                        {"parent", hex(e.ParentAddress)}, {"children", e.ChildCount}, {"flags", e.Flags}, {"parts", parts}});
                if (!text) continue;
                for (auto& n : part)
                    if (tooltipSized(n, w, h) && !n.rect.contains(px, py) && distance(n.rect, px, py) < 260 * k) { best.push_back({n.id, n.rect, false, true}); break; }
            }
            if (!best.empty()) break;       // the innermost element knows best
        }
        std::stable_sort(best.begin(), best.end(), [](auto& a, auto& b) { return a.rect.w * a.rect.h > b.rect.w * b.rect.h; });
        for (auto& f : best) if (std::none_of(m_linked.begin(), m_linked.end(), [&](auto& o) { return o.rect.covers(f.rect); })) m_linked.push_back(f);
        if (m_linked.size() > 4) m_linked.resize(4);
    }
    // The visible elements below the roots, the topmost parent included.
    std::vector<Node> walk(int maxDepth, size_t limit) {
        auto& ui = m_ctx->Ui;
        uintptr_t top = ui.GetGameUiRoot();
        for (int i = 0; top && i < 8; ++i) { const auto parent = ui.Read(top).ParentAddress; if (!parent || parent == top) break; top = parent; }
        return subtree({ui.GetUiRoot(), ui.GetGameUiRoot(), top}, maxDepth, limit);
    }
    // Breadth first. Hidden branches are left out.
    std::vector<Node> subtree(const std::vector<uintptr_t>& roots, int maxDepth, size_t limit) {
        auto& ui = m_ctx->Ui;
        std::vector<Node> out;
        std::unordered_set<uintptr_t> seen;
        auto add = [&](uintptr_t id, int parent, int index, int depth) {
            if (!id || out.size() >= limit || !seen.insert(id).second || !ui.IsVisible(id)) return;
            Node n; n.id = id; n.parent = parent; n.index = index; n.depth = depth;
            out.push_back(std::move(n));
        };
        for (size_t i = 0; i < roots.size(); ++i) add(roots[i], -1, static_cast<int>(i), 0);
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
        for (auto& f : found) j["found"].push_back({{"id", hex(f.id)}, {"named", f.named}, {"linked", f.linked}, {"rect", box(f.rect)}});
        j["search"] = m_lastSearch;
        // Hidden elements near the top, in case the tooltip is wrongly taken for a hidden one.
        auto& hidden = j["hidden"] = json::array();
        for (auto& n : nodes) if (n.depth <= 1) {
            const auto children = ui.GetChildren(n.id);
            for (size_t c = 0; c < children.size() && hidden.size() < 600; ++c) {
                if (ui.IsVisible(children[c])) continue;
                Rect r;
                if (!ui.ComputeScreenRect(children[c], r.x, r.y, r.w, r.h)) continue;
                hidden.push_back({{"parent", hex(n.id)}, {"index", c}, {"id", hex(children[c])}, {"rect", box(r)}, {"name", ui.GetControlName(children[c])}, {"flags", ui.Read(children[c]).Flags}});
            }
        }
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
