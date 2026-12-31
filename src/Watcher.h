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
// What always lies on the Atlas, and the element of the Atlas itself.
struct Fixed { uintptr_t atlas = 0; std::vector<Rect> rects; };
class Watcher {
public:
    std::atomic<bool> record{false}, tiers{true}, level{true}, damage{true};
    std::atomic<unsigned> chosen{kBestTiers};       // which tiers get a tag
    static inline std::filesystem::path tables;     // for tests. Otherwise POEFixer's own folder
    static inline bool (*pointer)(HWND, POINT&) = [](HWND window, POINT& p) { return GetCursorPos(&p) && ScreenToClient(window, &p); };
    explicit Watcher(const PluginSDK::Context* ctx) : m_ctx(ctx) {}
    ~Watcher() { stop(); }
    void start(std::filesystem::path dir, std::string version) {
        if (m_thread.joinable()) return;
        m_tiers = Tiers(tables.empty() ? dir.parent_path().parent_path() / "Resources" / "mod_categories" : tables);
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
        m_found.clear(); m_window = {}; m_panel = {}; m_rows.clear(); m_panels.clear(); m_list = {};
    }
    bool running() const { return m_thread.joinable(); }
    std::vector<Found> found() const { std::lock_guard lock(m_mutex); return m_found; }
    // The Well of Souls window while it offers modifiers, id 0 otherwise.
    Found window() const { std::lock_guard lock(m_mutex); return m_window; }
    // The Runeshape Combinations panel while it is open, id 0 otherwise.
    Found panel() const { std::lock_guard lock(m_mutex); return m_panel; }
    std::vector<uintptr_t> rows() const { std::lock_guard lock(m_mutex); return m_rows; }     // of that panel
    // The other large panels of the game that are open.
    std::vector<Found> panels() const { std::lock_guard lock(m_mutex); return m_panels; }
    // The scrolling list of the open stash tab, owner 0 if there is none.
    Found list() const { std::lock_guard lock(m_mutex); return m_list; }
    Fixed fixed() const { std::lock_guard lock(m_mutex); return m_fixed; }
    void dumpIn(int ms) { m_dumpAt = GetTickCount64() + ms; }
    bool dumping() const { return record || m_dumpAt; }
    void setDrawings(const std::vector<Drawing>& d) { std::lock_guard lock(m_mutex); m_drawings = d; }
    int faults() const { return m_faults; }
    int written() const { return m_written; }
    int elements() const { return m_elements; }

private:
    const PluginSDK::Context* m_ctx;
    std::thread m_thread;
    mutable std::mutex m_mutex;         // never held during a host call
    std::condition_variable m_wake;
    bool m_stop = false;
    std::vector<Found> m_found, m_panels;
    Found m_window, m_panel, m_list;
    Fixed m_fixed;
    std::vector<uintptr_t> m_rows;
    std::vector<Drawing> m_drawings;
    std::atomic<int> m_faults{0}, m_written{0}, m_elements{0};
    std::atomic<uint64_t> m_dumpAt{0};
    std::filesystem::path m_dir;
    std::string m_version;
    // Watcher thread only.
    std::unordered_map<uintptr_t, std::string> m_names;
    std::vector<Node> m_nodes;                  // the interface tree, read a few times a second
    Links m_links;
    Tiers m_tiers;
    struct { uintptr_t id = 0, owner = 0, entity = 0; uint64_t at = 0; std::string path, itemClass; std::vector<TieredMod> mods; std::vector<Tag> tags; int level = 0; } m_item;   // the item of the last tooltip
    std::vector<Node> m_maps;                   // the maps on the Atlas
    std::vector<Rect> m_grids;                  // bags, stash and shops on screen
    uintptr_t m_accepted = 0;                   // the last tooltip that turned out to hold text
    uint64_t m_area = 0, m_gridAt = 0, m_nodesAt = 0, m_stillAt = 0, m_lastDump = 0, m_atlasAt = 0, m_mapsAt = 0, m_wellAt = 0, m_runesAt = 0;
    Found m_runes;                              // what was last published as the panel
    uintptr_t m_runesTitle = 0;                 // its title. The game keeps the panel when it is closed
    bool m_runesOpen = false;
    std::vector<Found> m_large;                 // what was last published as the large panels
    uint64_t m_largeAt = 0;
    std::vector<std::string> m_titles;
    bool m_told = false;                        // the host says which tooltip is up
    Found m_well;                               // what was last published as the window
    int m_offers = 0;                           // as the host answered
    bool m_gridOpen = false, m_atlasOpen = false, m_dumpedHere = false;
    POINT m_still{};
    static constexpr int kPerSession = 200, kKept = 60;

    void loop() {
        for (;;) {
            const bool ok = guarded(this);
            if (!ok) { ++m_faults; publish({}); setWell({}); setRunes({}); setLarge({}); setFixed({}); m_names.clear(); forget(); }
            std::unique_lock lock(m_mutex);
            if (m_wake.wait_for(lock, std::chrono::milliseconds(!ok ? 2000 : m_gridOpen || m_atlasOpen || m_told ? 25 : 90), [&] { return m_stop; })) return;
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
            !window || !pointer(window, p)) { publish({}); setWell({}); setRunes({}); setLarge({}); setFixed({}); forget(); m_gridOpen = m_atlasOpen = false; return; }
        const auto now = GetTickCount64();
        const auto area = static_cast<uint64_t>(g.GetAreaChangeCounter());
        if (area != m_area) { m_area = area; m_names.clear(); setWell({}); setRunes({}); setLarge({}); setFixed({}); m_runesTitle = 0; forget(); }
        if (now - m_gridAt > 300) {
            // Is a bag, stash or shop on screen? The answer to the scan is taken on the next round.
            m_gridAt = now; m_grids.clear();
            for (auto& i : m_ctx->Inventory.GetAll()) if (i.Grid.Valid && i.Grid.CellSize > 0)
                m_grids.push_back({i.Grid.GridScreenX, i.Grid.GridScreenY, i.Grid.CellSize * i.TotalBoxesX, i.Grid.CellSize * i.TotalBoxesY});
            m_gridOpen = !m_grids.empty();
            m_ctx->Inventory.Scan(-1);
        }
        const float px = static_cast<float>(p.x), py = static_cast<float>(p.y), w = static_cast<float>(screen.Width), h = static_cast<float>(screen.Height);
        if (now - m_atlasAt > 200) { m_atlasAt = now; m_atlasOpen = shown(m_ctx->Atlas.GetPanel()); if (!m_atlasOpen) { m_maps.clear(); setFixed({}); } }
        if (m_well.id && !shown(m_well.id)) setWell({});
        if (now - m_wellAt > (m_offers < 0 ? 1000u : 300u)) { m_wellAt = now; setWell(findWell(w, h)); }
        findRunes(now, w, h);
        findLarge(now, w, h);
        std::vector<Found> found;
        const auto tip = m_ctx->Ui.ReadGameTooltip();
        m_told = tip.Status >= 0;
        if (m_told) {
            // Where it is, the overlay asks in every frame. Here only the tags are made.
            const Rect r{tip.Rect.x, tip.Rect.y, tip.Rect.w, tip.Rect.h}, area{tip.ElementRect.x, tip.ElementRect.y, tip.ElementRect.w, tip.ElementRect.h};
            if (tip.Shown && tip.TooltipElement && tip.Rect.ok && tooltipSized(r, w, h))
                found = {{tip.TooltipElement, tip.Element, r, area, (tiers || level || damage) && tip.ItemEntity ? tags(tip.Element, tip.TooltipElement, r, tip.ItemEntity) : std::vector<Tag>(), true}};
        } else if (m_gridOpen) {
            // First only what lies at the pointer: a big list elsewhere, such as the passive tree, cannot crowd it out.
            found = follow(walk(24, 4000, &p), px, py, w, h);
            if (found.empty() && now - m_nodesAt > 200) { m_nodes = walk(24, 6000); m_nodesAt = GetTickCount64(); m_elements = static_cast<int>(m_nodes.size()); }
            if (found.empty()) found = follow(m_nodes, px, py, w, h);
        } else forget();
        // A map can lie behind an open bag. There only the bag's items count. A closed bag keeps its place, but its root is hidden.
        const bool overGrid = m_ctx->Ui.IsVisible(m_ctx->Ui.GetUiRoot()) && std::any_of(m_grids.begin(), m_grids.end(), [&](auto& r) { return r.contains(px, py); });
        if (m_atlasOpen && found.empty() && !overGrid) found = followMap(px, py, w, h);
        publish(found);

        if (std::abs(p.x - m_still.x) > 6 || std::abs(p.y - m_still.y) > 6) { m_still = p; m_stillAt = now; m_dumpedHere = false; }
        const uint64_t asked = m_dumpAt;
        const bool byButton = asked && now >= asked;
        const bool resting = record && !m_dumpedHere && now - m_stillAt >= 1100 && now - m_lastDump >= 1500 && m_written < kPerSession;
        if (!byButton && !resting) return;
        if (byButton) m_dumpAt = 0;
        m_dumpedHere = true; m_lastDump = now;
        dump(byButton ? "button" : "resting pointer", p, static_cast<float>(screen.Width), static_cast<float>(screen.Height), found);
    }
    void forget() { m_nodes.clear(); m_nodesAt = 0; m_accepted = 0; m_item = {}; }
    bool readMemory(uintptr_t a, void* b, size_t n) const { return m_ctx->Memory.Read(a, b, n); }
    // The tooltip of the element under the pointer. Where it is known, only that one place is read.
    std::vector<Found> follow(const std::vector<Node>& nodes, float px, float py, float w, float h) {
        const ReadMemory read = [this](uintptr_t a, void* b, size_t n) { return readMemory(a, b, n); };
        m_links.learn(nodes, read);
        const auto candidates = under(nodes, px, py, h);
        for (auto& n : candidates)
            if (auto f = check(n, m_links.at(n.id, m_links.tooltip, read), w, h); f.id) return {f};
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
    // The box of the map under the pointer on the Atlas. Unlike an item's tooltip it is part of the interface tree: there
    // is one for all maps, beside the element that holds the Atlas. It must name the map, or be centred on a nameless one.
    std::vector<Found> followMap(float px, float py, float w, float h) {
        auto& ui = m_ctx->Ui;
        // The game rebuilds the maps' elements all the time, and they move with the Atlas.
        if (const auto now = GetTickCount64(); now - m_mapsAt > 45) { readMaps(); m_mapsAt = now; }
        const auto maps = mapsAt(m_maps, px, py, h);
        if (maps.empty()) return {};
        std::vector<Node> boxes;
        auto inner = m_ctx->Atlas.GetPanel();
        for (int up = 0; up < 3; ++up) {
            const auto outer = ui.Read(inner).ParentAddress;
            if (!outer || outer == inner || outer == ui.GetGameUiRoot() || outer == ui.GetUiRoot()) break;
            for (auto& n : subtree({outer}, 1, 200))
                if (n.depth == 1 && n.id != inner && n.ok && n.rect.w <= w * .4f && tooltipSized(n.rect, w, h)) boxes.push_back(n);
            inner = outer;
        }
        for (auto& map : maps) {
            const auto name = m_ctx->Atlas.GetNodeName(map.id);
            for (auto& box : boxes) {
                if (!belongs(box.rect, map.rect, w, h, 200)) continue;
                const auto parts = subtree({box.id}, 4, 100);
                const bool centred = std::abs(box.rect.x + box.rect.w / 2 - map.rect.x - map.rect.w / 2) < 6 * h / 1440;
                if (std::any_of(parts.begin(), parts.end(), [&](auto& n) { const auto t = ui.GetText(n.id); return name.empty() ? centred && !t.empty() : mentions(t, name); }))
                    return {{box.id, map.id, box.rect, map.rect, {}}};
            }
        }
        return {};
    }
    void setRunes(const Found& f, std::vector<uintptr_t> rows = {}) { m_runes = f; std::lock_guard lock(m_mutex); m_panel = f; m_rows = std::move(rows); }
    bool runesTitle(const std::string& text) const {
        const auto from = text.find_first_not_of(' ');
        return from != std::string::npos && std::find(m_titles.begin(), m_titles.end(), text.substr(from, text.find_last_not_of(' ') - from + 1)) != m_titles.end();
    }
    // The Runeshape Combinations panel, by its title. Once seen, only the title is asked whether it is on screen.
    void findRunes(uint64_t now, float w, float h) {
        auto& ui = m_ctx->Ui;
        const bool known = m_runesTitle && runesTitle(ui.GetText(m_runesTitle)), open = known && shown(m_runesTitle);
        if (!open && m_runes.id) setRunes({});
        const bool opened = open && !m_runesOpen;
        m_runesOpen = open;
        if (!opened && now - m_runesAt < (open ? 300u : known ? 5000u : 1000u)) return;
        m_runesAt = now;
        if (m_titles.size() < 2) {
            m_titles = {"Runeshape Combinations"};
            if (auto t = m_ctx->Lang.GameString("AreaRewardRunicInscriptions"); !t.empty()) m_titles.push_back(t);
        }
        const auto nodes = walk(24, 6000);
        for (size_t i = 0; i < nodes.size(); ++i) {
            auto& r = nodes[i].rect;
            if (!nodes[i].ok || r.h > 200 * h / 1440 || r.w > w * .5f || !runesTitle(ui.GetText(nodes[i].id))) continue;
            if (auto f = panelAround(nodes, static_cast<int>(i), w, h); f.id) { m_runesTitle = f.owner; m_runesOpen = true; setRunes(f, rowsIn(nodes, f, h)); return; }
        }
        setRunes({});
    }
    void setLarge(const std::vector<Found>& f, const Found& list = {}) { m_large = f; std::lock_guard lock(m_mutex); m_panels = f; m_list = list; }
    void setFixed(Fixed f) { std::lock_guard lock(m_mutex); m_fixed = std::move(f); }
    void findLarge(uint64_t now, float w, float h) {
        if (std::any_of(m_large.begin(), m_large.end(), [&](auto& f) { return !shown(f.id); })) {
            auto left = m_large;
            std::erase_if(left, [&](auto& f) { return !shown(f.id); });
            setLarge(left, list());
        }
        if (now - m_largeAt < (m_atlasOpen ? 150u : 300u)) return;
        m_largeAt = now;
        const auto nodes = walk(24, 6000);
        const auto textOf = [&](size_t i) { return m_ctx->Ui.GetText(nodes[i].id); };
        auto panels = panelsIn(nodes, textOf, w, h);
        if (m_atlasOpen) for (auto& f : atlasWindowsIn(nodes, textOf, w, h)) panels.push_back(f);
        // Runeshape Combinations has its own rule, which knows how far that panel is drawn.
        if (m_runes.id) for (auto i = static_cast<int>(nodes.size()) - 1; i >= 0; --i) if (nodes[i].id == m_runes.id)
            for (int a = i; a >= 0; a = nodes[a].parent) std::erase_if(panels, [&](auto& f) { return f.id == nodes[a].id; });
        setLarge(panels, scrolledList(nodes, w, h));
        Fixed fixed;
        if (m_atlasOpen) fixed.rects = fixedOnAtlas(nodes, w, h, &fixed.atlas);
        setFixed(std::move(fixed));
    }
    void setWell(const Found& f) { m_well = f; std::lock_guard lock(m_mutex); m_window = f; }
    // The host says when modifiers are on offer, but not where. The window is the one that holds the item they are for.
    Found findWell(float w, float h) {
        const auto offers = m_ctx->Inventory.ReadUnveilOptions();
        m_offers = offers.Status;
        if (offers.Status == 0 || offers.Status == -2) return {};
        auto& ui = m_ctx->Ui;
        auto textsOf = [&](const std::vector<Node>& nodes) { std::vector<std::string> t; for (auto& n : nodes) t.push_back(ui.GetText(n.id)); return t; };
        const int needed = std::max(1, static_cast<int>(offers.Options.size()));
        const uintptr_t item = offers.Options.empty() ? 0 : offers.Options[0].ItemEntity;
        const auto nodes = walk(24, 6000);
        const auto texts = textsOf(nodes);
        if (item) for (size_t i = 0; i < nodes.size(); ++i) {
            uintptr_t entity = 0;
            if (!nodes[i].ok || nodes[i].rect.w > 300 * h / 1440 || nodes[i].rect.h > 500 * h / 1440) continue;
            if (!readMemory(nodes[i].id + Links::entity, &entity, sizeof(entity)) || entity != item) continue;
            if (auto f = windowAround(nodes, texts, static_cast<int>(i), needed, w, h); f.id) return f;
        }
        // Otherwise by its title, and only with its button: the area has the same name.
        for (size_t i = 0; i < nodes.size(); ++i) {
            if (!nodes[i].ok || !mentions(texts[i], "well of souls")) continue;
            const auto f = windowAround(nodes, texts, static_cast<int>(i), needed + 1, w, h);
            if (!f.id) continue;
            for (size_t b = 0; b < nodes.size(); ++b)
                if (mentions(texts[b], "confirm") && f.rect.contains(nodes[b].rect.x + nodes[b].rect.w / 2, nodes[b].rect.y + nodes[b].rect.h / 2)) return f;
        }
        return {};
    }
    Found check(const Node& owner, uintptr_t id, float w, float h) {
        Rect r;
        if (!id || !m_ctx->Ui.IsVisible(id) || !m_ctx->Ui.ComputeScreenRect(id, r.x, r.y, r.w, r.h) || !belongs(r, owner.rect, w, h)) return {};
        if (id != m_accepted) {
            const auto parts = subtree({id}, 8, 400);
            if (std::none_of(parts.begin(), parts.end(), [&](auto& n) { return !m_ctx->Ui.GetText(n.id).empty(); })) return {};
            m_accepted = id;
        }
        return {id, owner.id, r, owner.rect, tiers || level || damage ? tags(owner.id, id, r, itemOf(owner.id)) : std::vector<Tag>()};
    }
    // Texts and modifiers are read again a few times a second: the game fills a tooltip after it appears, and items change.
    uintptr_t itemOf(uintptr_t owner) const { uintptr_t e = 0; return readMemory(owner + Links::entity, &e, sizeof(e)) ? e : 0; }
    std::vector<Tag> tags(uintptr_t owner, uintptr_t id, const Rect& r, uintptr_t entity) {
        const auto now = GetTickCount64();
        if (m_item.id == id && m_item.owner == owner && now - m_item.at < 150) return m_item.tags;
        m_item = {};
        m_item.id = id; m_item.owner = owner; m_item.at = now;
        if (entity < 0x10000 || entity >= 0x7fffffff0000 || (entity & 7)) return {};
        auto& inventory = m_ctx->Inventory;
        m_item.path = inventory.ReadItemPath(entity);
        if (!m_item.path.starts_with("Metadata/Items/")) return {};
        m_item.entity = entity;
        m_item.itemClass = m_tiers.classOf(m_item.path);
        // A high tier on a waystone is a danger, not a find.
        if (m_item.itemClass == "Waystones") return {};
        const auto mods = inventory.ReadItemMods(entity);
        if (!mods.Valid) return {};
        const bool marks = tiers && !m_item.itemClass.empty() && mods.IsIdentified && (mods.Rarity == 1 || mods.Rarity == 2);
        m_item.level = mods.ItemLevel;
        if (marks) for (auto& m : mods.ExplicitMods) {
            TieredMod t;
            t.id = m.Id; t.hash = m.Hash32; t.value = m.Value0;
            m_tiers.look(m_item.itemClass, t);
            m_item.mods.push_back(std::move(t));
        }
        const unsigned wanted = chosen;
        if (!level && !damage && std::none_of(m_item.mods.begin(), m_item.mods.end(), [&](auto& m) { return m.marked(wanted); })) return {};
        std::vector<TextLine> lines;
        for (auto& n : subtree({id}, 8, 400)) {
            if (!n.ok) continue;
            const auto text = m_ctx->Ui.GetText(n.id);
            if (text.empty()) continue;
            const float count = static_cast<float>(std::count(text.begin(), text.end(), '\n') + 1);
            float row = 0;
            for (size_t from = 0; from <= text.size(); ++row) {
                const auto to = std::min(text.find('\n', from), text.size());
                lines.push_back({text.substr(from, to - from), n.rect.y - r.y + n.rect.h * row / count, n.rect.h / count, n.rect.x - r.x, n.rect.w});
                from = to + 1;
            }
        }
        // In reading order.
        std::stable_sort(lines.begin(), lines.end(), [](auto& a, auto& b) { return a.y < b.y; });
        m_item.tags = tagsFor(lines, m_item.mods, wanted);
        if (level) for (auto& t : levelTag(lines, m_item.level)) m_item.tags.push_back(t);
        if (damage) for (auto& t : damageTags(lines)) m_item.tags.push_back(t);
        return m_item.tags;
    }
    // The visible elements below the roots, the topmost parent included.
    std::vector<Node> walk(int maxDepth, size_t limit, const POINT* at = nullptr) {
        auto& ui = m_ctx->Ui;
        uintptr_t top = ui.GetGameUiRoot();
        for (int i = 0; top && i < 8; ++i) { const auto parent = ui.Read(top).ParentAddress; if (!parent || parent == top) break; top = parent; }
        return subtree({ui.GetUiRoot(), ui.GetGameUiRoot(), top}, maxDepth, limit, at);
    }
    // Breadth first. Hidden branches are left out, and with `at` also those that have a size and do not lie there.
    std::vector<Node> subtree(const std::vector<uintptr_t>& roots, int maxDepth, size_t limit, const POINT* at = nullptr) {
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
            if (Rect r; at && out[i].depth > 0 && ui.ComputeScreenRect(out[i].id, r.x, r.y, r.w, r.h) && r.w > 0 && r.h > 0 &&
                !r.contains(static_cast<float>(at->x), static_cast<float>(at->y))) continue;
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
    // Every element that `from` refers to.
    json links(const Links& known, uintptr_t from, int size) {
        auto& ui = m_ctx->Ui;
        const ReadMemory read = [this](uintptr_t a, void* b, size_t n) { return readMemory(a, b, n); };
        json out = json::array();
        for (int offset = 0; offset < size; offset += 8) {
            const auto id = known.at(from, offset, read);
            if (!id) continue;
            Rect r;
            const bool ok = ui.ComputeScreenRect(id, r.x, r.y, r.w, r.h);
            json texts = json::array();
            if (ui.IsVisible(id)) for (auto& part : subtree({id}, 6, 60)) if (auto t = ui.GetText(part.id); !t.empty() && texts.size() < 4) texts.push_back(t.substr(0, 60));
            out.push_back({{"offset", offset}, {"id", hex(id)}, {"visible", ui.IsVisible(id)}, {"rect", ok ? box(r) : json()}, {"texts", texts}});
        }
        return out;
    }
    // The maps under the pointer, and every element that they, the Atlas and the roots refer to.
    json atlasDump(float px, float py, float h) {
        auto& ui = m_ctx->Ui;
        readMaps();
        const auto panel = m_ctx->Atlas.GetPanel();
        json j{{"panel", hex(panel)}, {"maps_read", m_maps.size()}, {"maps", json::array()}, {"around", json::array()}};
        for (auto& map : mapsAt(m_maps, px, py, h)) {
            json parts = json::array();
            for (auto& n : subtree({map.id}, 4, 30)) parts.push_back({{"id", hex(n.id)}, {"depth", n.depth}, {"rect", box(n.rect)}, {"name", n.name}, {"links", links(m_links, n.id, Links::kSize)}});
            j["maps"].push_back({{"id", hex(map.id)}, {"name", m_ctx->Atlas.GetNodeName(map.id)}, {"rect", box(map.rect)}, {"parts", parts}});
        }
        for (auto id : {panel, ui.GetGameUiRoot(), ui.GetUiRoot()}) if (id) j["around"].push_back({{"id", hex(id)}, {"links", links(m_links, id, 0x1800)}});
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
        std::vector<Drawing> drawings;
        { std::lock_guard lock(m_mutex); drawings = m_drawings; }
        json j{{"plugin", "poe_tooltip"}, {"version", m_version}, {"reason", reason}, {"screen", {w, h}}, {"pointer", {p.x, p.y}},
               {"grid_open", m_gridOpen}, {"read_failures", m_faults.load()}, {"game_root", hex(ui.GetGameUiRoot())}, {"ui_root", hex(ui.GetUiRoot())}};
        j["found"] = json::array();
        for (auto& f : found) j["found"].push_back({{"id", hex(f.id)}, {"owner", hex(f.owner)}, {"rect", box(f.rect)}, {"area", box(f.area)}});
        j["offsets"] = {{"self", m_links.self}, {"tooltip", m_links.tooltip}};
        json item{{"entity", hex(m_item.entity)}, {"path", m_item.path}, {"class", m_item.itemClass}, {"level", m_item.level}, {"mods", json::array()}, {"tags", json::array()}};
        for (auto& m : m_item.mods) item["mods"].push_back({{"id", m.id}, {"hash", m.hash}, {"value", m.value}, {"tier", m.tier}, {"tiers", m.tiers}, {"lines", m.lines}});
        for (auto& t : m_item.tags) item["tags"].push_back({{"text", t.text}, {"x", t.x}, {"y", t.y}, {"h", t.h}});
        j["item"] = std::move(item);
        j["well"] = {{"offers", m_offers}, {"id", hex(m_well.id)}, {"rect", box(m_well.rect)}};
        j["runeshape"] = {{"id", hex(m_runes.id)}, {"title", hex(m_runesTitle)}, {"rect", box(m_runes.rect)}, {"rows", rows().size()}};
        j["panels"] = json::array();
        for (auto& f : m_large) j["panels"].push_back({{"id", hex(f.id)}, {"rect", box(f.rect)}});
        const auto scrolled = list();
        j["atlas_fixed"] = json::array();
        for (auto& r : fixed().rects) j["atlas_fixed"].push_back(box(r));
        j["stash_list"] = {{"id", hex(scrolled.id)}, {"owner", hex(scrolled.owner)}, {"rect", box(scrolled.rect)}, {"area", box(scrolled.area)}};
        const auto tip = ui.ReadGameTooltip();
        j["game_tooltip"] = {{"supported", tip.Supported}, {"status", tip.Status}, {"kind", static_cast<int>(tip.Kind)}, {"owner", hex(tip.Element)}, {"id", hex(tip.TooltipElement)}, {"entity", hex(tip.ItemEntity)},
            {"passive", tip.PassiveName}, {"has_rect", tip.Rect.ok}, {"rect", box({tip.Rect.x, tip.Rect.y, tip.Rect.w, tip.Rect.h})}, {"owner_rect", box({tip.ElementRect.x, tip.ElementRect.y, tip.ElementRect.w, tip.ElementRect.h})}};
        j["drawings"] = json::array();
        for (auto& d : drawings) j["drawings"].push_back({{"name", d.name}, {"viewport", d.viewport}, {"commands", d.commands}, {"vertices", d.vertices}, {"near_pointer", d.nearPointer}, {"tables", d.tables}});
        // What lies under the pointer, and what each of these elements refers to at the known place.
        const ReadMemory read = [this](uintptr_t a, void* b, size_t n) { return readMemory(a, b, n); };
        j["under"] = json::array();
        for (auto& n : under(nodes, static_cast<float>(p.x), static_cast<float>(p.y), h)) {
            const auto id = m_links.at(n.id, m_links.tooltip, read);
            json parts = json::array();
            if (id) for (auto& part : subtree({id}, 8, 40)) parts.push_back({{"depth", part.depth}, {"rect", box(part.rect)}, {"text", ui.GetText(part.id).substr(0, 60)}});
            j["under"].push_back({{"id", hex(n.id)}, {"rect", box(n.rect)}, {"name", n.name}, {"tooltip", hex(id)}, {"visible", id && ui.IsVisible(id)}, {"parts", parts}});
        }
        // Everything at the pointer, however large, with all that it refers to.
        m_links.learn(nodes, read);
        j["at_pointer"] = json::array();
        for (auto& n : walk(24, 4000, &p)) if (n.depth == 0 || n.rect.contains(static_cast<float>(p.x), static_cast<float>(p.y)))
            if (j["at_pointer"].size() < 80) j["at_pointer"].push_back({{"id", hex(n.id)}, {"depth", n.depth}, {"rect", box(n.rect)}, {"name", n.name}, {"links", links(m_links, n.id, n.depth ? Links::kSize : 0x1800)}});
        j["atlas_shown"] = m_atlasOpen;
        j["atlas_parents"] = json::array();
        for (auto id = m_ctx->Atlas.GetPanel(); id && j["atlas_parents"].size() < 12;) {
            j["atlas_parents"].push_back({{"id", hex(id)}, {"visible", ui.IsVisible(id)}});
            const auto parent = ui.Read(id).ParentAddress;
            id = parent == id ? 0 : parent;
        }
        if (m_ctx->Atlas.GetPanel()) j["atlas"] = atlasDump(static_cast<float>(p.x), static_cast<float>(p.y), h);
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
