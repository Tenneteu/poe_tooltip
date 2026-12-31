// The rules for finding the tooltip of the element under the pointer.
//
// POEFixer 438 and later say which tooltip is up. What follows about items is for older ones.
//
// The game keeps tooltips outside the visible interface tree. The hovered element holds the address of its own tooltip
// at a fixed place. Elements that are not hovered keep their last tooltip, still marked as visible, so only the
// hovered one may be asked, and only within its own memory: the next item can follow directly behind it.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "Mask.h"
#include "Tiers.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>

namespace tip {
struct Node {
    uintptr_t id = 0;
    int parent = -1, index = 0, depth = 0;      // parent: position in the list, index: position among its siblings
    bool ok = false;                            // the rectangle is usable
    Rect rect;
    std::string name;
};
struct Found {
    uintptr_t id = 0, owner = 0;    // the tooltip, and the element it belongs to
    Rect rect, area;                // where they are
    std::vector<Tag> tags;          // relative to the tooltip
    bool told = false;              // by the host, which is asked again in every frame
};
// k: 1 at a screen height of 1440.
inline bool tooltipSized(const Rect& r, float screenW, float screenH) {
    const float k = screenH / 1440;
    return std::isfinite(r.x + r.y + r.w + r.h) && r.w >= 110 * k && r.h >= 34 * k && r.w <= screenW * .6f && r.h <= screenH &&
           r.x < screenW && r.y < screenH && r.right() > 0 && r.bottom() > 0;
}
// At its element. A tall one can cover the pointer when there is no room beside the item.
inline bool belongs(const Rect& tooltip, const Rect& area, float screenW, float screenH, float reach = 80) {
    if (!tooltipSized(tooltip, screenW, screenH)) return false;
    const float dx = std::max({tooltip.x - area.right(), 0.f, area.x - tooltip.right()}), dy = std::max({tooltip.y - area.bottom(), 0.f, area.y - tooltip.bottom()});
    return std::hypot(dx, dy) < reach * screenH / 1440;
}
// What an item or a button can be, smallest first. Panels and the whole screen are left out: they hold unrelated hints.
inline std::vector<Node> under(const std::vector<Node>& nodes, float px, float py, float screenH) {
    const float k = screenH / 1440;
    std::vector<Node> out;
    for (auto& n : nodes) if (n.ok && n.depth > 0 && n.rect.contains(px, py) && n.rect.w <= 300 * k && n.rect.h <= 500 * k) out.push_back(n);
    std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.rect.w * a.rect.h < b.rect.w * b.rect.h; });
    if (out.size() > 16) out.resize(16);     // a stash slot is several elements of the same size, and only one is the item
    return out;
}

// The maps under the pointer on the Atlas, nearest first. A map without a usable size counts as a small square.
inline std::vector<Node> mapsAt(const std::vector<Node>& maps, float px, float py, float screenH) {
    const float k = screenH / 1440;
    std::vector<Node> out;
    for (auto n : maps) {
        if (!std::isfinite(n.rect.x + n.rect.y + n.rect.w + n.rect.h) || n.rect.w > 500 * k || n.rect.h > 500 * k) continue;
        if (n.rect.w < 20 * k || n.rect.h < 20 * k) n.rect = {n.rect.x + n.rect.w / 2 - 30 * k, n.rect.y + n.rect.h / 2 - 30 * k, 60 * k, 60 * k};
        if (n.rect.contains(px, py)) out.push_back(n);
    }
    auto away = [&](const Node& n) { return std::hypot(n.rect.x + n.rect.w / 2 - px, n.rect.y + n.rect.h / 2 - py); };
    std::stable_sort(out.begin(), out.end(), [&](auto& a, auto& b) { return away(a) < away(b); });
    if (out.size() > 4) out.resize(4);
    return out;
}
// The game may write a name in other capitals than its tooltip.
inline bool mentions(std::string text, std::string name) {
    for (auto* s : {&text, &name}) for (char& c : *s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return !name.empty() && text.find(name) != std::string::npos;
}

// The area of the game window that holds nodes[inner]: the outermost element around it whose contents are still the size
// of a window. Its own rectangle counts, and every text in it: a header or a button can reach out of it.
// nodes: parents before their children. needed: how many texts the window has at least.
inline Found windowAround(const std::vector<Node>& nodes, const std::vector<std::string>& texts, int inner, int needed, float screenW, float screenH) {
    const float k = screenH / 1440;
    auto sized = [&](const Rect& r) { return tooltipSized(r, screenW, screenH) && r.w <= screenW * .5f; };
    Found best;
    std::vector<char> in(nodes.size());
    for (int a = inner; a >= 0 && nodes[a].depth > 0; a = nodes[a].parent) {
        std::fill(in.begin(), in.end(), char(0));
        float l = FLT_MAX, t = FLT_MAX, r = -FLT_MAX, b = -FLT_MAX;
        auto add = [&](const Rect& x, float pad) { l = std::min(l, x.x - pad); t = std::min(t, x.y - pad); r = std::max(r, x.right() + pad); b = std::max(b, x.bottom() + pad); };
        if (nodes[a].ok && sized(nodes[a].rect)) add(nodes[a].rect, 0);
        if (nodes[inner].ok) add(nodes[inner].rect, 0);
        int count = 0;
        for (int i = a; i < static_cast<int>(nodes.size()); ++i) {
            auto& n = nodes[i];
            in[i] = i == a || (n.parent >= 0 && in[n.parent]);
            if (!in[i] || !n.ok || texts[i].empty()) continue;
            if (n.rect.right() <= 0 || n.rect.bottom() <= 0 || n.rect.x >= screenW || n.rect.y >= screenH) continue;
            ++count; add(n.rect, 16 * k);
        }
        const Rect area{l, t, r - l, b - t};
        if (count >= needed && sized(area)) { best.id = nodes[a].id; best.rect = area; }
    }
    return best;
}

// The side panel with the title nodes[title]: the largest element around it that is a panel. One as high as the screen
// counts only if there is no other, because it reaches further than the panel that is drawn.
inline Found panelAround(const std::vector<Node>& nodes, int title, float screenW, float screenH) {
    const float k = screenH / 1440;
    Found best, high;
    for (int a = nodes[title].parent; a >= 0 && nodes[a].depth > 0; a = nodes[a].parent) {
        auto& r = nodes[a].rect;
        const float x = nodes[title].rect.x + nodes[title].rect.w / 2, y = nodes[title].rect.y + nodes[title].rect.h / 2;
        if (!nodes[a].ok || !tooltipSized(r, screenW, screenH) || r.w < 300 * k || r.h < 300 * k || r.w > screenW * .5f || !r.contains(x, y)) continue;
        auto& f = r.h > screenH * .85f ? high : best;
        f.id = nodes[a].id; f.owner = nodes[title].id; f.rect = r;
    }
    return best.id ? best : high;
}

// Tooltips have a rule of their own, and on items other plugins put marks.
inline bool notAPanel(const std::string& name) {
    static const char* const names[] = {"stash_control", "container_layout", "TabContainer", "NPCBuyWindow", "GenericItemContainer", "chat_box", "PopupManager", "HUD", "notification_display"};
    return std::any_of(std::begin(names), std::end(names), [&](auto* s) { return name == s; });
}
// The large panels of the game that are open, by their shape: at the left or right edge and about as high as the screen,
// or in the middle of the space that such panels leave free. Only the outermost element of each, and only with a text in
// it, because the game keeps an empty one on screen all the time. Bags, stashes and shops are left out: other plugins
// mark the items there. nodes: parents before their children. textOf: the text of nodes[i].
inline std::vector<Found> panelsIn(const std::vector<Node>& nodes, const std::function<std::string(size_t)>& textOf, float screenW, float screenH) {
    const float k = screenH / 1440, side = 887.4f * k;
    auto shaped = [&](const Rect& r) {
        const float tall = r.h / screenH, middle = r.x + r.w / 2;
        if (std::abs(r.w - side) < side * .05f && tall > .7f && tall < 1.02f && std::abs(r.y) < screenH * .05f)
            return std::abs(r.x) < screenW * .01f || std::abs(r.right() - screenW) < screenW * .01f;
        if (r.w < 600 * k || r.h < 640 * k || r.w > screenW * .85f || tall > .95f || std::abs(r.y + r.h / 2 - screenH / 2) > screenH * .03f) return false;
        for (float free : {screenW, screenW - side, screenW + side}) if (std::abs(middle - free / 2) < screenW * .01f) return true;
        return false;
    };
    std::vector<Found> out;
    std::vector<int> in(nodes.size(), -1);          // which panel an element belongs to
    std::vector<char> text, other;
    for (size_t i = 0; i < nodes.size(); ++i) {
        auto& n = nodes[i];
        if (n.parent >= 0) in[i] = in[n.parent];
        const bool named = notAPanel(n.name);
        if (in[i] == -1 && (named || (n.depth == 0 && n.ok && shaped(n.rect)))) in[i] = -2;     // nothing in it counts. The bag is a root of its own
        if (in[i] == -1 && n.depth > 0 && n.ok && shaped(n.rect)) {
            in[i] = static_cast<int>(out.size());
            Found f; f.id = n.id; f.rect = n.rect;
            out.push_back(f); text.push_back(0); other.push_back(0);
        }
        if (in[i] < 0) continue;
        if (named) other[in[i]] = 1;
        auto& t = text[in[i]];
        auto& area = out[in[i]].rect;
        if (!t && n.ok && area.contains(n.rect.x + n.rect.w / 2, n.rect.y + n.rect.h / 2)) t = !textOf(i).empty();
    }
    std::vector<Found> panels;
    for (size_t i = 0; i < out.size(); ++i) if (text[i] && !other[i]) panels.push_back(out[i]);
    return panels;
}
// Every window that is open on the Atlas, whatever its size and place. The Atlas itself is known, and what always lies on
// it is small or as large as the screen, so an element of a window's size with a text in it is a window. Some windows
// hang on an element without a size, then their contents tell. Same arguments as above.
inline std::vector<Found> atlasWindowsIn(const std::vector<Node>& nodes, const std::function<std::string(size_t)>& textOf, float screenW, float screenH) {
    const float k = screenH / 1440;
    auto onScreen = [&](const Rect& r) {
        const float l = std::max(r.x, 0.f), t = std::max(r.y, 0.f);
        return Rect{l, t, std::max(0.f, std::min(r.right(), screenW) - l), std::max(0.f, std::min(r.bottom(), screenH) - t)};
    };
    auto shaped = [&](const Rect& r) {
        const auto s = onScreen(r);
        return s.w >= 300 * k && s.h >= 200 * k && s.w * s.h > r.w * r.h * .6f && r.w < screenW * .85f && (r.h < screenH * .95f || r.w < 1000 * k);
    };
    auto join = [](const Rect& a, const Rect& b) {
        if (a.w <= 0) return b;
        const float x = std::min(a.x, b.x), y = std::min(a.y, b.y);
        return Rect{x, y, std::max(a.right(), b.right()) - x, std::max(a.bottom(), b.bottom()) - y};
    };
    std::vector<Found> out;
    std::vector<char> done(nodes.size()), in(nodes.size());
    for (size_t i = 0; i < nodes.size(); ++i) {
        auto& n = nodes[i];
        if (n.parent >= 0 && done[n.parent]) { done[i] = 1; continue; }
        // The bag is a root of its own.
        if (notAPanel(n.name) || n.name == "map_control" || (n.depth == 0 && n.ok && n.rect.w < screenW * .9f)) { done[i] = 1; continue; }
        const bool sized = n.ok && n.rect.w > 4 && n.rect.h > 4;
        if (n.depth == 0 || (sized && !shaped(n.rect))) continue;
        std::fill(in.begin(), in.end(), char(0));
        in[i] = 1;
        Rect area = sized ? n.rect : Rect{};
        bool box = false, item = false, text = false;
        for (size_t c = i + 1; c < nodes.size(); ++c) {
            auto& child = nodes[c];
            if (child.parent < 0 || !in[child.parent]) continue;
            in[c] = 1;
            item |= notAPanel(child.name);
            box |= child.name == "conquerors_faction";
            if (!sized && child.ok && child.rect.w > 4 && child.rect.h > 4) if (const auto s = onScreen(child.rect); s.w > 0 && s.h > 0) area = join(area, s);
        }
        // The details of a map are shown twice: in a box while the pointer is on the map, which is found by that map, and in
        // the window that a click opens. Only the window has a button to close it, in the corner at the top right.
        if (box) for (size_t c = i + 1; c < nodes.size() && box; ++c) {
            auto& r = nodes[c].rect;
            const float x = r.x + r.w / 2, y = r.y + r.h / 2;
            if (in[c] && nodes[c].ok && r.w >= 12 * k && r.w <= 45 * k && std::abs(r.w - r.h) < 3 * k && x > area.right() - 60 * k && x < area.right() && y > area.y && y < area.y + 120 * k) { box = false; text = true; }
        }
        if (item || box) { done[i] = n.depth > 1 || item; continue; }
        if (!shaped(area)) continue;
        Rect all = area;
        for (size_t c = i; c < nodes.size(); ++c) {
            auto& r = nodes[c].rect;
            if (!in[c] || !nodes[c].ok) continue;
            if (!text && area.contains(r.x + r.w / 2, r.y + r.h / 2)) text = !textOf(c).empty();
            // A header and tabs reach out of the window. What reaches further is a list that is cut off, or something else.
            const float reach = 130 * k;
            if (r.w > 4 && r.h > 4 && r.x > area.x - reach && r.y > area.y - reach && r.right() < area.right() + reach && r.bottom() < area.bottom() + reach) all = join(all, r);
        }
        if (!text) continue;
        done[i] = 1;
        Found f; f.id = n.id; f.rect = onScreen(all);
        out.push_back(f);
    }
    return out;
}
// The parts of the interface that always lie on the Atlas: the title with its buttons, the columns at the sides, the globes
// with flasks and skills, and the army. Empty while the Atlas is closed. The elements tell where they are, but not how
// far the art around them reaches: that is measured on screenshots at a height of 1440, and grows with the screen.
inline std::vector<Rect> fixedOnAtlas(const std::vector<Node>& nodes, float screenW, float screenH, uintptr_t* atlas = nullptr) {
    const float k = screenH / 1440;
    std::vector<Rect> out;
    int world = -1;
    for (size_t i = 0; i < nodes.size() && world < 0; ++i) if (nodes[i].name == "WorldScreen") world = static_cast<int>(i);
    if (world < 0) return out;
    if (atlas) *atlas = nodes[world].id;
    auto add = [&](float x0, float y0, float x1, float y1) {
        x0 = std::max(x0, 0.f); y0 = std::max(y0, 0.f); x1 = std::min(x1, screenW); y1 = std::min(y1, screenH);
        if (x1 > x0 && y1 > y0) out.push_back({x0, y0, x1 - x0, y1 - y0});
    };
    auto pad = [&](const Rect& r, float by) { add(r.x - by * k, r.y - by * k, r.right() + by * k, r.bottom() + by * k); };
    auto circle = [&](float x, float y, float radius, float from, float to) {
        const float step = std::max(8 * k, radius / 9);
        for (float t = from; t < to; t += step) {
            const float b = std::min(t + step, to), d = t <= y && b >= y ? 0 : std::min(std::abs(t - y), std::abs(b - y)), half = std::sqrt(std::max(0.f, radius * radius - d * d));
            add(x - half, t, x + half, b);
        }
    };
    auto parent = [&](size_t i, int up = 1) { int p = static_cast<int>(i); while (up-- && p >= 0) p = nodes[p].parent; return p; };
    auto named = [&](int i, const char* name) { return i >= 0 && nodes[i].name == name; };
    std::vector<char> column(nodes.size()), orb(nodes.size());      // in one of the columns at the left, in a globe
    for (size_t i = 0; i < nodes.size(); ++i) {
        auto& n = nodes[i];
        auto& r = n.rect;
        const int p = parent(i);
        if (p < 0) continue;
        orb[i] = orb[p] || n.name == "left_orb_anchor" || n.name == "right_orb_anchor" || n.name == "mana_orb";
        column[i] = column[p];
        if (!n.ok || r.w < 5 || r.h < 5) continue;
        const float cx = r.x + r.w / 2, cy = r.y + r.h / 2;
        const bool within = cx > 0 && cy > 0 && cx < screenW && cy < screenH;
        if (n.name == "header" && p == world) add(r.x + 121 * k, r.y, r.right() - 121 * k, r.y + 72 * k);
        else if (n.name == "act_buttons_layout") add(r.x + 3 * k, r.y + 6 * k, r.right() - 3 * k, r.bottom() - 11 * k);
        else if (named(p, "search_bar_frame")) pad(r, 6);
        else if (n.name == "quest_selector") add(r.x + 48 * k, r.y, r.x + 252 * k, r.y + 90 * k);
        else if (named(p, "quest_selector") && r.w < 60 * k && r.h < 60 * k) circle(cx, cy, 27 * k, cy - 27 * k, cy + 27 * k);
        else if (n.name == "endgame_quick_travel_buttons_container") add(r.right() - 36 * k, r.y - 94 * k, r.right(), r.bottom());
        else if (n.name == "show_popups_button" || named(parent(i, 2), "endgame_quick_travel_buttons_container")) {
            const float radius = r.w / 2 + (n.name == "show_popups_button" ? 0 : 6 * k);
            circle(cx, cy, radius, cy - radius, cy + radius);
        }
        else if (named(p, "conquerors_unit_comp_w_manage_button")) pad(r, 3);
        else if (n.name == "chatButton" || named(p, "clock")) pad(r, 2);
        else if (n.name == "experience_bar") add(r.x, r.y + 2 * k, r.right(), screenH);
        else if (orb[i] && r.w > 150 * k && r.w < 260 * k && r.h > 20 * k && r.h < 40 * k) pad(r, 0);          // life, ward, mana and so on in numbers
        else if (n.name == "HUDLeft" || n.name == "HUDRight") {
            // Both sides mirror each other. x counts from the edge of the screen, y from the top of the frame.
            const bool left = n.name == "HUDLeft";
            auto part = [&](float x0, float y0, float x1, float y1) {
                const float edge = left ? r.x + 68 * k : r.right() - 68 * k;
                left ? add(edge + x0 * k, r.y + y0 * k, edge + x1 * k, r.y + y1 * k) : add(edge - x1 * k, r.y + y0 * k, edge - x0 * k, r.y + y1 * k);
            };
            circle(left ? r.x + 236 * k : r.right() - 235 * k, r.y + 161 * k, 145 * k, r.y + 16 * k, r.y + 102 * k);
            left ? part(25, 12, 168, 29) : part(32, 0, 72, 47);     // the heads of the statues
            part(0, left ? 29.f : 47.f, 168, 102);
            part(0, 102, 640, 126);
            part(0, 126, 706, 259);
            part(0, 259, 735, 304);
        }
        // The columns at the left are frames of their own at the edge, some of them in one as large as the screen.
        const bool top = p == world || (parent(i, 2) == world && nodes[p].ok && nodes[p].rect.w > screenW * .9f && nodes[p].name != "map_control");
        if (top && std::abs(r.x) < 5 && r.w <= 160 * k && r.h <= 700 * k) {
            column[i] = 1;
            if (r.h <= 100 * k) add(0, r.y, r.right(), r.bottom());
        } else if (column[i] && within && r.w >= 30 * k && r.h >= 30 * k && r.w <= 140 * k && r.h <= 140 * k) {
            // A big button is drawn smaller than its element.
            if (r.w > 100 * k) add(0, r.y + 8 * k, r.right() - 14 * k, r.bottom() - 8 * k);
            else add(r.x < 40 * k ? 0 : r.x - 3 * k, r.y - 5 * k, r.right() + 5 * k, r.bottom() + 5 * k);
        }
    }
    return out;
}
// The list of a stash tab that scrolls. rect: the part that is shown, area: how far its items reach, id: the element that
// moves with them, 0 if only the items themselves tell. Nothing if all of them are in view.
// The game clips what it draws, but the items keep their places, so prices are drawn for those out of view as well.
inline Found scrolledList(const std::vector<Node>& nodes, float screenW, float screenH) {
    const float k = screenH / 1440;
    std::vector<char> in(nodes.size());
    int page = -1;
    for (int i = 0; i < static_cast<int>(nodes.size()); ++i) {
        auto& n = nodes[i];
        const bool below = n.parent >= 0 && in[n.parent];
        in[i] = below || n.name == "stash_control";
        // Tabs can be in a folder: the innermost page counts.
        if (in[i] && n.ok && (page < 0 || (below && nodes[n.parent].name == "pages_container" && n.depth > nodes[page].depth))) page = i;
    }
    if (page < 0) return {};
    const Rect whole = nodes[page].rect;
    if (whole.w < 300 * k || whole.h < 200 * k || whole.x < -5 || whole.right() > screenW + 5) return {};
    std::fill(in.begin(), in.end(), char(0));
    in[page] = 1;
    for (size_t i = page + 1; i < nodes.size(); ++i) {
        auto& n = nodes[i];
        if (n.parent < 0 || !in[n.parent]) continue;
        in[i] = 1;
        auto& around = nodes[n.parent];
        if (!n.ok || !around.ok || n.rect.h < around.rect.h * 1.05f || n.rect.w < 300 * k || around.rect.h < 200 * k || !whole.covers({around.rect.x + 8, around.rect.y + 8, around.rect.w - 16, around.rect.h - 16})) continue;
        if (n.rect.w > around.rect.w * 1.05f || std::abs(n.rect.x - around.rect.x) > 60 * k) continue;
        Found f; f.id = n.id; f.owner = around.id; f.rect = around.rect; f.area = n.rect;
        return f;
    }
    // No such element: the items tell, by lying outside of an element that they belong to.
    auto item = [&](size_t i) {
        auto& r = nodes[i].rect;
        return in[i] && nodes[i].ok && r.w >= 30 * k && r.h >= 30 * k && r.w <= 160 * k && r.h <= 320 * k && r.x >= nodes[page].rect.x - 5 && r.right() <= nodes[page].rect.right() + 5;
    };
    auto outside = [](const Rect& r, const Rect& of) { const float y = r.y + r.h / 2; return y < of.y || y >= of.bottom(); };
    int frame = page;
    for (size_t i = page + 1; i < nodes.size(); ++i) if (item(i)) for (int a = nodes[i].parent; a > page; a = nodes[a].parent) {
        auto& r = nodes[a].rect;
        if (nodes[a].ok && r.w >= 300 * k && r.h >= 200 * k && r.h < nodes[frame].rect.h && nodes[page].rect.covers(r) && outside(nodes[i].rect, r)) frame = a;
    }
    const Rect shown = nodes[frame].rect;
    float top = FLT_MAX, bottom = -FLT_MAX;
    for (size_t i = page + 1; i < nodes.size(); ++i) {
        auto& r = nodes[i].rect;
        if (!item(i) || !outside(r, shown)) continue;
        top = std::min(top, r.y); bottom = std::max(bottom, r.bottom());
    }
    if (bottom < top) return {};
    top = std::min(top, shown.y); bottom = std::max(bottom, shown.bottom());
    Found f; f.owner = nodes[frame].id; f.rect = shown; f.area = {shown.x, top, shown.w, bottom - top};
    return f;
}
// What to cut above and below the part that is shown. A price reaches a little out of its item.
inline std::vector<Rect> outOfView(const Rect& shown, const Rect& all, float screenH) {
    const float pad = 12 * screenH / 1440, x = shown.x - pad, w = shown.w + 2 * pad;
    std::vector<Rect> out;
    if (all.y < shown.y) out.push_back({x, all.y - pad, w, shown.y - all.y + pad});
    if (all.bottom() > shown.bottom()) out.push_back({x, shown.bottom(), w, all.bottom() - shown.bottom() + pad});
    return out;
}
// The rows of the panel nodes[i].id == panel: as wide as a list in it, and as high as a line with icons.
inline std::vector<uintptr_t> rowsIn(const std::vector<Node>& nodes, const Found& panel, float screenH) {
    const float k = screenH / 1440;
    std::vector<uintptr_t> out;
    std::vector<char> in(nodes.size());
    for (size_t i = 0; i < nodes.size() && out.size() < 200; ++i) {
        auto& n = nodes[i];
        in[i] = n.id == panel.id || (n.parent >= 0 && in[n.parent]);
        if (in[i] && n.ok && n.rect.w >= panel.rect.w * .5f && n.rect.w <= panel.rect.w && n.rect.h >= 25 * k && n.rect.h <= 120 * k) out.push_back(n.id);
    }
    return out;
}
using ReadMemory = std::function<bool(uintptr_t, void*, size_t)>;
class Links {
public:
    int self = -1;          // where an element holds its own address, learned from known elements
    static constexpr int tooltip = 1432;    // where it holds the address of its tooltip, as of PoE2 1.0.1
    static constexpr int entity = 0x4E0;    // and of its item, likewise
    static constexpr int kSize = 0x800;     // items lie this far apart in memory

    void learn(const std::vector<Node>& nodes, const ReadMemory& read) {
        if (self >= 0) return;
        std::unordered_map<int, int> votes;
        int asked = 0;
        for (auto& n : nodes) {
            uintptr_t words[32]{};
            if (asked >= 8) break;
            if (!read(n.id, words, sizeof(words))) continue;
            ++asked;
            for (int i = 0; i < 32; ++i) if (words[i] == n.id) ++votes[i * 8];
        }
        for (auto& [offset, count] : votes) if (asked >= 2 && count == asked && (self < 0 || offset < self)) self = offset;
    }
    // The element that `from` points to at `offset`, 0 if there is none.
    uintptr_t at(uintptr_t from, int offset, const ReadMemory& read) const {
        uintptr_t v = 0, own = 0;
        if (self < 0 || !read(from + offset, &v, sizeof(v)) || v < 0x10000 || v >= 0x7fffffff0000 || (v & 7) || v == from) return 0;
        return read(v + self, &own, sizeof(own)) && own == v ? v : 0;
    }
};
}
