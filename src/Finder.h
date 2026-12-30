// The rules for finding the tooltip of the element under the pointer.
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
// Whether a tooltip's text is the name of what a row offers: the row reads "Skill Level 20: Name" or "1x Name (Level 19)".
inline bool named(const std::string& row, const std::string& text) { return text.size() >= 4 && mentions(row, text); }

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
