// The rules for finding the tooltip of the element under the pointer.
//
// The game keeps tooltips outside the visible interface tree. The hovered element holds the address of its own tooltip
// at a fixed place. Elements that are not hovered keep their last tooltip, still marked as visible, so only the
// hovered one may be asked, and only within its own memory: the next item can follow directly behind it.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "Mask.h"
#include <algorithm>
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
};
// k: 1 at a screen height of 1440.
inline bool tooltipSized(const Rect& r, float screenW, float screenH) {
    const float k = screenH / 1440;
    return std::isfinite(r.x + r.y + r.w + r.h) && r.w >= 110 * k && r.h >= 34 * k && r.w <= screenW * .6f && r.h <= screenH &&
           r.x < screenW && r.y < screenH && r.right() > 0 && r.bottom() > 0;
}
inline float distance(const Rect& r, float x, float y) {
    return std::hypot(std::max({r.x - x, 0.f, x - r.right()}), std::max({r.y - y, 0.f, y - r.bottom()}));
}
// Beside its element, never far away and never under the pointer.
inline bool belongs(const Rect& tooltip, const Rect& area, float px, float py, float screenW, float screenH) {
    if (!tooltipSized(tooltip, screenW, screenH) || tooltip.contains(px, py)) return false;
    const float dx = std::max({tooltip.x - area.right(), 0.f, area.x - tooltip.right()}), dy = std::max({tooltip.y - area.bottom(), 0.f, area.y - tooltip.bottom()});
    return std::hypot(dx, dy) < 80 * screenH / 1440;
}
// What an item or a button can be, smallest first. Panels and the whole screen are left out: they hold unrelated hints.
inline std::vector<Node> under(const std::vector<Node>& nodes, float px, float py, float screenH) {
    const float k = screenH / 1440;
    std::vector<Node> out;
    for (auto& n : nodes) if (n.ok && n.depth > 0 && n.rect.contains(px, py) && n.rect.w <= 300 * k && n.rect.h <= 500 * k) out.push_back(n);
    std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.rect.w * a.rect.h < b.rect.w * b.rect.h; });
    if (out.size() > 5) out.resize(5);
    return out;
}

using ReadMemory = std::function<bool(uintptr_t, void*, size_t)>;
class Links {
public:
    int self = -1;          // where an element holds its own address, learned from known elements
    int tooltip = 1432;     // where it holds the address of its tooltip, as of PoE2 1.0.1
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
