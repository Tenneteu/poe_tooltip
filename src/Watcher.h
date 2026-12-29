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
    std::atomic<bool> record{false};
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
    std::unordered_map<uintptr_t, std::string> m_names;
    std::vector<Node> m_nodes;                  // the interface tree, read a few times a second
    Links m_links, m_mapLinks;                  // for items, and for maps on the Atlas
    std::vector<Node> m_maps;                   // the maps on the Atlas
    std::vector<Rect> m_grids;                  // bags, stash and shops on screen
    uintptr_t m_accepted = 0;                   // the last tooltip that turned out to hold text
    bool m_worked = false, m_mapWorked = false; // the known place gave a tooltip in this session
    uint64_t m_area = 0, m_gridAt = 0, m_nodesAt = 0, m_stillAt = 0, m_lastDump = 0, m_atlasAt = 0, m_mapsAt = 0, m_mapSearchAt = 0;
    bool m_gridOpen = false, m_atlasOpen = false, m_dumpedHere = false;
    POINT m_still{};
    static constexpr int kPerSession = 60, kKept = 60;

    void loop() {
        for (;;) {
            const bool ok = guarded(this);
            if (!ok) { ++m_faults; publish({}); m_names.clear(); forget(); }
            std::unique_lock lock(m_mutex);
            if (m_wake.wait_for(lock, std::chrono::milliseconds(!ok ? 2000 : m_gridOpen || m_atlasOpen ? 25 : 90), [&] { return m_stop; })) return;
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
            !window || !pointer(window, p)) { publish({}); forget(); m_gridOpen = m_atlasOpen = false; return; }
        const auto now = GetTickCount64();
        const auto area = static_cast<uint64_t>(g.GetAreaChangeCounter());
        if (area != m_area) { m_area = area; m_names.clear(); forget(); }
        if (now - m_gridAt > 300) {
            // Is a bag, stash or shop on screen? The answer to the scan is taken on the next round.
            m_gridAt = now; m_grids.clear();
            for (auto& i : m_ctx->Inventory.GetAll()) if (i.Grid.Valid && i.Grid.CellSize > 0)
                m_grids.push_back({i.Grid.GridScreenX, i.Grid.GridScreenY, i.Grid.CellSize * i.TotalBoxesX, i.Grid.CellSize * i.TotalBoxesY});
            m_gridOpen = !m_grids.empty();
            m_ctx->Inventory.Scan(-1);
        }
        const float px = static_cast<float>(p.x), py = static_cast<float>(p.y), w = static_cast<float>(screen.Width), h = static_cast<float>(screen.Height);
        if (now - m_atlasAt > 200) { m_atlasAt = now; m_atlasOpen = shown(m_ctx->Atlas.GetPanel()); if (!m_atlasOpen) m_maps.clear(); }
        std::vector<Found> found;
        if (m_gridOpen) {
            if (now - m_nodesAt > 200) { m_nodes = walk(24, 6000); m_nodesAt = GetTickCount64(); m_elements = static_cast<int>(m_nodes.size()); }
            found = follow(px, py, w, h, now);
        } else forget();
        // A map can lie behind an open bag. There only the bag's items count.
        const bool overGrid = std::any_of(m_grids.begin(), m_grids.end(), [&](auto& r) { return r.contains(px, py); });
        if (m_atlasOpen && found.empty() && !overGrid) found = followMap(px, py, w, h, now);
        publish(found);

        if (std::abs(p.x - m_still.x) > 6 || std::abs(p.y - m_still.y) > 6) { m_still = p; m_stillAt = now; m_dumpedHere = false; }
        const uint64_t asked = m_dumpAt;
        const bool byButton = asked && now >= asked;
        const bool resting = record && (m_gridOpen || m_atlasOpen) && !m_dumpedHere && now - m_stillAt >= 1100 && now - m_lastDump >= 1500 && m_written < kPerSession;
        if (!byButton && !resting) return;
        if (byButton) m_dumpAt = 0;
        m_dumpedHere = true; m_lastDump = now;
        dump(byButton ? "button" : "resting pointer", p, static_cast<float>(screen.Width), static_cast<float>(screen.Height), found);
    }
    void forget() { m_nodes.clear(); m_nodesAt = 0; m_accepted = 0; }
    bool readMemory(uintptr_t a, void* b, size_t n) const { return m_ctx->Memory.Read(a, b, n); }
    // The tooltip of the element under the pointer. Where it is known, only that one place is read.
    std::vector<Found> follow(float px, float py, float w, float h, uint64_t now) {
        const ReadMemory read = [this](uintptr_t a, void* b, size_t n) { return readMemory(a, b, n); };
        m_links.learn(m_nodes, read);
        const auto candidates = under(m_nodes, px, py, h);
        for (auto& n : candidates)
            if (auto f = check(n, m_links.at(n.id, m_links.tooltip, read), w, h); f.id) { m_worked = true; return {f}; }
        // After a game patch the place can differ. Then it is searched once, inside the hovered item only.
        if (m_worked || now - m_stillAt < 300) return {};
        for (auto& n : candidates) if (n.rect.w >= 45 * h / 1440 && n.rect.h >= 45 * h / 1440)
            for (int offset = 0; offset < Links::kSize; offset += 8)
                if (auto f = check(n, m_links.at(n.id, offset, read), w, h); f.id && framed(f.id)) { m_links.tooltip = offset; return {f}; }
        return {};
    }
    // Whether an element and everything around it is visible.
    bool shown(uintptr_t id) const {
        auto& ui = m_ctx->Ui;
        for (int i = 0; id && i < 12; ++i) {
            if (!ui.IsVisible(id)) return false;
            if (id == ui.GetGameUiRoot() || id == ui.GetUiRoot()) return true;
            const auto parent = ui.Read(id).ParentAddress;
            if (!parent || parent == id) return true;
            id = parent;
        }
        return id != 0;
    }
    void readMaps() {
        std::vector<uintptr_t> ids;
        for (auto& n : m_ctx->Atlas.Nodes(PSDK_ATLAS_NODE_BASIC)) if (n.uiAddress) ids.push_back(n.uiAddress);
        const auto rects = m_ctx->Ui.ComputeScreenRects(ids);
        m_maps.clear();
        for (size_t i = 0; i < ids.size() && i < rects.size(); ++i) {
            if (!rects[i].ok) continue;
            Node n; n.id = ids[i]; n.ok = true; n.rect = {rects[i].x, rects[i].y, rects[i].w, rects[i].h};
            m_maps.push_back(std::move(n));
        }
    }
    // A map and its parts: any of them may be the element that holds the tooltip.
    std::vector<Node> partsOf(const Node& map) {
        auto parts = subtree({map.id}, 4, 30);
        for (auto& p : parts) p.rect = map.rect;
        return parts;
    }
    // The tooltip of the map under the pointer on the Atlas.
    std::vector<Found> followMap(float px, float py, float w, float h, uint64_t now) {
        const ReadMemory read = [this](uintptr_t a, void* b, size_t n) { return readMemory(a, b, n); };
        // The game rebuilds these elements all the time, and they move with the Atlas.
        if (now - m_mapsAt > 45) { readMaps(); m_mapsAt = GetTickCount64(); }
        const auto maps = mapsAt(m_maps, px, py, h);
        if (maps.empty()) return {};
        m_mapLinks.learn(m_maps, read);
        std::vector<std::vector<Node>> parts;
        for (auto& map : maps) {
            parts.push_back(partsOf(map));
            for (auto& n : parts.back())
                if (auto f = check(n, m_mapLinks.at(n.id, m_mapLinks.tooltip, read), w, h, kMapReach); f.id) { m_mapWorked = true; return {f}; }
        }
        // Searched while the place is not known. The tooltip must name the map.
        if (m_mapWorked || now - m_stillAt < 300 || now - m_mapSearchAt < 1000) return {};
        m_mapSearchAt = now;
        for (size_t i = 0; i < maps.size(); ++i) {
            const auto name = m_ctx->Atlas.GetNodeName(maps[i].id);
            for (auto& n : parts[i]) for (int offset = 0; offset < Links::kSize; offset += 8) {
                const auto f = check(n, m_mapLinks.at(n.id, offset, read), w, h, kMapReach);
                if (!f.id || f.rect.w < 200 * h / 1440 || f.rect.h < 60 * h / 1440) continue;
                const auto texts = subtree({f.id}, 8, 400);
                if (std::none_of(texts.begin(), texts.end(), [&](auto& t) { return mentions(m_ctx->Ui.GetText(t.id), name); })) continue;
                m_mapLinks.tooltip = offset;
                return {f};
            }
        }
        return {};
    }
    static constexpr float kMapReach = 200;
    Found check(const Node& owner, uintptr_t id, float w, float h, float reach = 80) {
        Rect r;
        if (!id || !m_ctx->Ui.IsVisible(id) || !m_ctx->Ui.ComputeScreenRect(id, r.x, r.y, r.w, r.h) || !belongs(r, owner.rect, w, h, reach)) return {};
        if (id != m_accepted) {
            const auto parts = subtree({id}, 8, 400);
            if (std::none_of(parts.begin(), parts.end(), [&](auto& n) { return !m_ctx->Ui.GetText(n.id).empty(); })) return {};
            m_accepted = id;
        }
        return {id, owner.id, r, owner.rect};
    }
    // Item tooltips hold one box of their own size. Only asked while searching for the place.
    bool framed(uintptr_t id) {
        const auto parts = subtree({id}, 1, 10);
        return parts.size() >= 2 && parts[0].rect.covers(parts[1].rect) && parts[1].rect.covers(parts[0].rect);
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
    // The maps under the pointer, and every element that they, the Atlas and the roots refer to.
    json atlasDump(float px, float py, float h) {
        auto& ui = m_ctx->Ui;
        const ReadMemory read = [this](uintptr_t a, void* b, size_t n) { return readMemory(a, b, n); };
        auto links = [&](uintptr_t from, int size) {
            json out = json::array();
            for (int offset = 0; offset < size; offset += 8) {
                const auto id = m_mapLinks.at(from, offset, read);
                if (!id) continue;
                Rect r;
                const bool ok = ui.ComputeScreenRect(id, r.x, r.y, r.w, r.h);
                json texts = json::array();
                if (ui.IsVisible(id)) for (auto& part : subtree({id}, 6, 60)) if (auto t = ui.GetText(part.id); !t.empty() && texts.size() < 4) texts.push_back(t.substr(0, 60));
                out.push_back({{"offset", offset}, {"id", hex(id)}, {"visible", ui.IsVisible(id)}, {"rect", ok ? box(r) : json()}, {"texts", texts}});
            }
            return out;
        };
        readMaps();
        const auto panel = m_ctx->Atlas.GetPanel();
        json j{{"panel", hex(panel)}, {"maps_read", m_maps.size()}, {"self", m_mapLinks.self}, {"tooltip", m_mapLinks.tooltip}, {"worked", m_mapWorked}, {"maps", json::array()}, {"around", json::array()}};
        for (auto& map : mapsAt(m_maps, px, py, h)) {
            json parts = json::array();
            for (auto& n : subtree({map.id}, 4, 30)) parts.push_back({{"id", hex(n.id)}, {"depth", n.depth}, {"rect", box(n.rect)}, {"name", n.name}, {"links", links(n.id, Links::kSize)}});
            j["maps"].push_back({{"id", hex(map.id)}, {"name", m_ctx->Atlas.GetNodeName(map.id)}, {"rect", box(map.rect)}, {"parts", parts}});
        }
        for (auto id : {panel, ui.GetGameUiRoot(), ui.GetUiRoot()}) if (id) j["around"].push_back({{"id", hex(id)}, {"links", links(id, 0x1800)}});
        // Without a map under the pointer: where the nearest ones are.
        std::vector<Node> closest = m_maps;
        auto away = [&](const Node& n) { return std::hypot(n.rect.x + n.rect.w / 2 - px, n.rect.y + n.rect.h / 2 - py); };
        std::sort(closest.begin(), closest.end(), [&](auto& a, auto& b) { return away(a) < away(b); });
        for (size_t i = 0; i < closest.size() && i < 5; ++i) j["nearest"].push_back({{"id", hex(closest[i].id)}, {"name", m_ctx->Atlas.GetNodeName(closest[i].id)}, {"rect", box(closest[i].rect)}});
        return j;
    }
    void dump(const char* reason, POINT p, float w, float h, const std::vector<Found>& found) {
        auto& ui = m_ctx->Ui;
        const auto nodes = walk(24, 6000);
        json j{{"plugin", "poe_tooltip"}, {"version", m_version}, {"reason", reason}, {"screen", {w, h}}, {"pointer", {p.x, p.y}},
               {"grid_open", m_gridOpen}, {"read_failures", m_faults.load()}, {"game_root", hex(ui.GetGameUiRoot())}, {"ui_root", hex(ui.GetUiRoot())}};
        j["found"] = json::array();
        for (auto& f : found) j["found"].push_back({{"id", hex(f.id)}, {"owner", hex(f.owner)}, {"rect", box(f.rect)}, {"area", box(f.area)}});
        j["offsets"] = {{"self", m_links.self}, {"tooltip", m_links.tooltip}, {"worked", m_worked}};
        // What lies under the pointer, and what each of these elements refers to at the known place.
        const ReadMemory read = [this](uintptr_t a, void* b, size_t n) { return readMemory(a, b, n); };
        j["under"] = json::array();
        for (auto& n : under(nodes, static_cast<float>(p.x), static_cast<float>(p.y), h)) {
            const auto id = m_links.at(n.id, m_links.tooltip, read);
            json parts = json::array();
            if (id) for (auto& part : subtree({id}, 8, 40)) parts.push_back({{"depth", part.depth}, {"rect", box(part.rect)}, {"text", ui.GetText(part.id).substr(0, 60)}});
            j["under"].push_back({{"id", hex(n.id)}, {"rect", box(n.rect)}, {"name", n.name}, {"tooltip", hex(id)}, {"visible", id && ui.IsVisible(id)}, {"parts", parts}});
        }
        if (m_atlasOpen) j["atlas"] = atlasDump(static_cast<float>(p.x), static_cast<float>(p.y), h);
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
