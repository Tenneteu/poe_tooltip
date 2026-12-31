// Cuts rectangles out of everything drawn on the overlay in a frame, no matter which plugin drew it.
//
// All plugins draw into one shared Dear ImGui context. A hook at the end of ImGui::Render, before the frame is sent
// to the graphics card, splits each draw command that touches a hole into the up to four parts around it.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace tip {
struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool contains(float px, float py) const { return px >= x && py >= y && px < right() && py < bottom(); }
    bool covers(const Rect& o) const { return o.x >= x - 1 && o.y >= y - 1 && o.right() <= right() + 1 && o.bottom() <= bottom() + 1; }
};

// Commands with this mark are not cut. Renderers look at the data only together with a callback.
inline char keptMark;
inline bool isKept(const ImDrawCmd& cmd) { return !cmd.UserCallback && cmd.UserCallbackData == &keptMark; }

inline void cutCommands(ImDrawList* list, const Rect& hole) {
    ImVector<ImDrawCmd> out;
    bool changed = false;
    for (auto& cmd : list->CmdBuffer) {
        const ImVec4 c = cmd.ClipRect;
        if (cmd.UserCallback || isKept(cmd) || c.x >= hole.right() || c.z <= hole.x || c.y >= hole.bottom() || c.w <= hole.y) { out.push_back(cmd); continue; }
        changed = true;
        auto part = [&](float x0, float y0, float x1, float y1) {
            if (x1 <= x0 || y1 <= y0) return;
            auto p = cmd;
            p.ClipRect = {x0, y0, x1, y1};
            out.push_back(p);
        };
        const float top = std::max(c.y, hole.y), bottom = std::min(c.w, hole.bottom());
        part(c.x, c.y, c.z, top);
        part(c.x, bottom, c.z, c.w);
        part(c.x, top, std::min(c.z, hole.x), bottom);
        part(std::max(c.x, hole.right()), top, c.z, bottom);
    }
    if (changed) list->CmdBuffer.swap(out);
}

// The next shape of a draw command from index i on, which moves behind it. Shapes follow each other, and each has
// vertices of its own.
inline Rect nextShape(const ImDrawList* list, const ImDrawCmd& cmd, unsigned& i, unsigned end) {
    const unsigned from = i;
    unsigned last = 0;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (; i + 2 < end; i += 3) {
        unsigned lowest = ~0u, highest = 0;
        for (unsigned k = 0; k < 3; ++k) { const unsigned v = list->IdxBuffer[i + k]; lowest = std::min(lowest, v); highest = std::max(highest, v); }
        if (i != from && lowest > last) break;
        last = std::max(last, highest);
        for (unsigned k = 0; k < 3; ++k) {
            const auto& v = list->VtxBuffer[cmd.VtxOffset + list->IdxBuffer[i + k]];
            x0 = std::min(x0, v.pos.x); y0 = std::min(y0, v.pos.y); x1 = std::max(x1, v.pos.x); y1 = std::max(y1, v.pos.y);
        }
    }
    return {x0, y0, x1 - x0, y1 - y0};
}
inline bool overlap(const Rect& a, const Rect& b) { return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom(); }
// Whether a triangle reaches into a rectangle: unless a line along one of its sides or the rectangle's keeps them apart.
inline bool reaches(const ImVec2 (&t)[3], const Rect& r) {
    if (std::max({t[0].x, t[1].x, t[2].x}) <= r.x || std::min({t[0].x, t[1].x, t[2].x}) >= r.right() ||
        std::max({t[0].y, t[1].y, t[2].y}) <= r.y || std::min({t[0].y, t[1].y, t[2].y}) >= r.bottom()) return false;
    const ImVec2 corners[4]{{r.x, r.y}, {r.right(), r.y}, {r.x, r.bottom()}, {r.right(), r.bottom()}};
    for (int i = 0; i < 3; ++i) {
        const auto &a = t[i], &b = t[(i + 1) % 3], &c = t[(i + 2) % 3];
        auto side = [&](const ImVec2& p) { return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x); };
        const float own = side(c);
        if (own != 0 && std::all_of(std::begin(corners), std::end(corners), [&](auto& p) { return side(p) * own <= 0; })) return false;
    }
    return true;
}
// Like cutCommands for many small holes. That would draw everything again for each part around them, so here only the
// shapes that reach into a hole are split, and only into the parts that they reach.
inline void cutShapes(ImDrawList* list, const std::vector<Rect>& holes) {
    if (holes.empty()) return;
    ImVector<ImDrawCmd> out;
    std::vector<Rect> parts, next;
    // Most shapes are nowhere near a hole. A coarse grid tells that quickly.
    constexpr int kCells = 128;
    constexpr float kCell = 64;
    static thread_local bool nearHole[kCells][kCells];
    memset(nearHole, 0, sizeof(nearHole));
    auto cell = [](float v) { return static_cast<int>(std::clamp(v / kCell, 0.f, kCells - 1.f)); };
    for (auto& h : holes) for (int y = cell(h.y); y <= cell(h.bottom()); ++y) for (int x = cell(h.x); x <= cell(h.right()); ++x) nearHole[y][x] = true;
    auto close = [&](const Rect& r) {
        for (int y = cell(r.y), y1 = cell(r.bottom()), x1 = cell(r.right()); y <= y1; ++y) for (int x = cell(r.x); x <= x1; ++x) if (nearHole[y][x]) return true;
        return false;
    };
    for (auto& cmd : list->CmdBuffer) {
        const Rect clip{cmd.ClipRect.x, cmd.ClipRect.y, cmd.ClipRect.z - cmd.ClipRect.x, cmd.ClipRect.w - cmd.ClipRect.y};
        if (cmd.UserCallback || isKept(cmd) || std::none_of(holes.begin(), holes.end(), [&](auto& h) { return overlap(h, clip); })) { out.push_back(cmd); continue; }
        const unsigned end = cmd.IdxOffset + cmd.ElemCount;
        bool open = false;                              // the last command holds the whole shapes just before
        for (unsigned i = cmd.IdxOffset; i + 2 < end;) {
            const unsigned from = i;
            const Rect shape = nextShape(list, cmd, i, end);
            auto reached = [&](const Rect& r) {
                for (unsigned t = from; t < i; t += 3) {
                    ImVec2 p[3];
                    for (unsigned k = 0; k < 3; ++k) p[k] = list->VtxBuffer[cmd.VtxOffset + list->IdxBuffer[t + k]].pos;
                    if (reaches(p, r)) return true;
                }
                return false;
            };
            bool whole = true;
            if (close(shape)) for (auto& h : holes) {
                if (!overlap(h, shape) || !overlap(h, clip) || !reached(h)) continue;
                if (whole) { parts.assign(1, clip); whole = false; }
                next.clear();
                for (auto& p : parts) {
                    if (!overlap(p, h)) { next.push_back(p); continue; }
                    const float top = std::max(p.y, h.y), bottom = std::min(p.bottom(), h.bottom());
                    if (top > p.y) next.push_back({p.x, p.y, p.w, top - p.y});
                    if (bottom < p.bottom()) next.push_back({p.x, bottom, p.w, p.bottom() - bottom});
                    if (h.x > p.x) next.push_back({p.x, top, h.x - p.x, bottom - top});
                    if (h.right() < p.right()) next.push_back({h.right(), top, p.right() - h.right(), bottom - top});
                }
                parts.swap(next);
            }
            if (whole && open) { out.back().ElemCount += i - from; continue; }
            auto kept = cmd;
            kept.IdxOffset = from; kept.ElemCount = i - from;
            open = whole;
            if (whole) { out.push_back(kept); continue; }
            for (auto& p : parts) if (overlap(p, shape) && reached(p)) { kept.ClipRect = {p.x, p.y, p.right(), p.bottom()}; out.push_back(kept); }
        }
    }
    list->CmdBuffer.swap(out);
}

// The tables that the Atlas overlay shows for the place under the pointer, such as Rumours: puts them into commands of
// their own and marks these. A table is a large dark box, and what follows it and lies inside (its frame, lines and
// text). The names of maps are far smaller. k: 1 at a screen height of 1440. Returns how many there are.
inline int keepTables(ImDrawList* list, float k) {
    ImVector<ImDrawCmd> out;
    Rect box;
    int count = 0;
    for (auto& cmd : list->CmdBuffer) {
        if (cmd.UserCallback) { out.push_back(cmd); box = {}; continue; }
        const unsigned end = cmd.IdxOffset + cmd.ElemCount;
        int open = -1;                                  // what the last command holds: 1 a table, 0 anything else
        for (unsigned i = cmd.IdxOffset; i + 2 < end;) {
            const unsigned from = i;
            const Rect shape = nextShape(list, cmd, i, end);
            // One dark color all over. A line across the same space is not.
            auto filled = [&](float px, float py) {
                const ImVec2 p(shape.x + shape.w * px + .7f, shape.y + shape.h * py + .3f);
                for (unsigned t = from; t < i; t += 3) {
                    const ImDrawVert* v[3];
                    for (unsigned n = 0; n < 3; ++n) v[n] = &list->VtxBuffer[cmd.VtxOffset + list->IdxBuffer[t + n]];
                    if (!ImTriangleContainsPoint(v[0]->pos, v[1]->pos, v[2]->pos, p)) continue;
                    const ImVec4 c = ImGui::ColorConvertU32ToFloat4(v[0]->col);
                    return v[0]->uv.x == v[1]->uv.x && v[0]->uv.y == v[1]->uv.y && v[0]->uv.x == v[2]->uv.x && v[0]->uv.y == v[2]->uv.y && c.w > .4f && std::max({c.x, c.y, c.z}) < .3f;
                }
                return false;
            };
            const bool table = shape.w >= 180 * k && shape.h >= 45 * k && shape.w >= shape.h * 1.2f && shape.w <= 1000 * k && shape.h <= 700 * k &&
                               filled(.5f, .5f) && filled(.2f, .25f) && filled(.8f, .25f) && filled(.2f, .75f) && filled(.8f, .75f);
            const bool inside = box.w > 0 && shape.x >= box.x - 4 && shape.y >= box.y - 4 && shape.right() <= box.right() + 4 && shape.bottom() <= box.bottom() + 4;
            if (!inside) { box = table ? shape : Rect{}; count += table; }
            const int now = inside || table;
            if (now == open) { out.back().ElemCount += i - from; continue; }
            auto part = cmd;
            part.IdxOffset = from; part.ElemCount = i - from;
            if (now) part.UserCallbackData = &keptMark;
            out.push_back(part);
            open = now;
        }
    }
    if (count) list->CmdBuffer.swap(out);
    return count;
}

// A panel of the game. What belongs to the world behind it is cut there, what plugins add to its rows stays.
struct Behind { Rect rect; std::vector<Rect> rows; };

// Whether a filled box is a mark on a row: it lies on the row, or stands beside it at the same height, as a price does.
inline bool marksRow(const Rect& box, const std::vector<Rect>& rows) {
    return box.w >= 14 && box.h >= 14 && std::any_of(rows.begin(), rows.end(), [&](const Rect& r) {
        if (std::abs(box.y + box.h / 2 - r.y - r.h / 2) > 1.5f) return false;
        if (std::abs(box.x - r.x) < 5 && std::abs(box.right() - r.right()) < 5 && std::abs(box.h - r.h) < 10) return true;
        return box.h < r.h * 3 && box.w < r.w / 2 && box.x >= r.right() - 2 && box.x < r.right() + r.w * .4f;
    });
}

// Like cutCommands, but keeps the marks on rows. All plugins share the list, and only the shapes tell what is a mark: a
// filled box at a row, and what follows it and lies inside (its frame, text and icons).
inline void cutAround(ImDrawList* list, const Behind& hole) {
    ImVector<ImDrawCmd> out;
    Rect box;                                           // the last mark, without a size if something else followed it
    for (auto& cmd : list->CmdBuffer) {
        const ImVec4 c = cmd.ClipRect;
        const Rect& h = hole.rect;
        if (cmd.UserCallback || isKept(cmd) || c.x >= h.right() || c.z <= h.x || c.y >= h.bottom() || c.w <= h.y) { out.push_back(cmd); box = {}; continue; }
        ImDrawCmd whole = cmd;
        auto part = [&](float x0, float y0, float x1, float y1) {
            if (x1 <= x0 || y1 <= y0) return;
            whole.ClipRect = {x0, y0, x1, y1};
            out.push_back(whole);
        };
        const float top = std::max(c.y, h.y), bottom = std::min(c.w, h.bottom()), left = std::max(c.x, h.x), right = std::min(c.z, h.right());
        part(c.x, c.y, c.z, top);
        part(c.x, bottom, c.z, c.w);
        part(c.x, top, left, bottom);
        part(right, top, c.z, bottom);
        const unsigned end = cmd.IdxOffset + cmd.ElemCount;
        bool open = false;                              // the last command holds the shapes kept just before
        for (unsigned i = cmd.IdxOffset; i + 2 < end;) {
            const unsigned from = i;
            const Rect shape = nextShape(list, cmd, i, end);
            // A filled box has one color in its middle. A frame has nothing there, an icon or a letter a part of its picture.
            auto filled = [&] {
                const ImVec2 middle(shape.x + shape.w / 2 + .7f, shape.y + shape.h / 2 + .3f);
                for (unsigned t = from; t < i; t += 3) {
                    const ImDrawVert* v[3];
                    for (unsigned k = 0; k < 3; ++k) v[k] = &list->VtxBuffer[cmd.VtxOffset + list->IdxBuffer[t + k]];
                    if (ImTriangleContainsPoint(v[0]->pos, v[1]->pos, v[2]->pos, middle))
                        return v[0]->uv.x == v[1]->uv.x && v[0]->uv.y == v[1]->uv.y && v[0]->uv.x == v[2]->uv.x && v[0]->uv.y == v[2]->uv.y;
                }
                return false;
            };
            if (marksRow(shape, hole.rows) && filled()) box = shape;
            else if (box.w <= 0 || shape.x < box.x - 4 || shape.y < box.y - 4 || shape.right() > box.right() + 4 || shape.bottom() > box.bottom() + 4) { box = {}; open = false; continue; }
            if (right <= left || bottom <= top) continue;
            if (open) { out.back().ElemCount += i - from; continue; }
            auto kept = cmd;
            kept.ClipRect = {left, top, right, bottom};
            kept.IdxOffset = from; kept.ElemCount = i - from;
            out.push_back(kept);
            open = true;
        }
    }
    list->CmdBuffer.swap(out);
}

// What a list of drawings holds, for the dump files: tells whether someone draws into this context at all.
struct Drawing { std::string name; int viewport = 0, commands = 0, vertices = 0, nearPointer = 0, tables = 0; };

class Mask {
public:
    bool describe = false;
    const ImDrawList* keep = nullptr;   // this plugin's own drawing is not cut
    float px = 0, py = 0;               // the pointer
    std::vector<Rect> outside;          // cut from the two layers that all plugins share, but from no window
    std::vector<Rect> fixed;            // cut like `behind`: the parts of the game's interface that always lie on the Atlas
    float tables = 0;                   // keep the tables of the Atlas overlay, at this scale. 0: do not
    std::vector<Drawing> drawings;      // of the last frame, while `describe` is on
    ~Mask() { detach(); }
    // From DrawUI, with the overlay's context current. The holes count for this frame only.
    // `behind`: cut only from the background layer and from windows as large as the screen, where the radar and the other
    // overlays of the game world are drawn. Prices are in the foreground, and a plugin's own window is there to be read.
    void set(ImGuiContext* c, std::vector<Rect> holes, std::vector<Behind> behind = {}) {
        if (c != m_context) { detach(); attach(c); }
        m_holes = std::move(holes); m_behind = std::move(behind);
        m_frame = c->FrameCount;
    }
    void detach() {
        if (!m_context) return;
        ImGui::RemoveContextHook(m_context, m_render);      // not called any more from here on
        ImGui::RemoveContextHook(m_context, m_shutdown);
        m_context = nullptr;
        m_holes.clear(); m_behind.clear();
    }
    bool attached() const { return m_context != nullptr; }

private:
    ImGuiContext* m_context = nullptr;
    ImGuiID m_render = 0, m_shutdown = 0;
    std::vector<Rect> m_holes;
    std::vector<Behind> m_behind;
    int m_frame = -1;

    void attach(ImGuiContext* c) {
        ImGuiContextHook h;
        h.UserData = this;
        h.Type = ImGuiContextHookType_RenderPost;
        h.Callback = [](ImGuiContext* c, ImGuiContextHook* h) { static_cast<Mask*>(h->UserData)->cut(c); };
        m_render = ImGui::AddContextHook(c, &h);
        // The program may destroy its context before it disables the plugin.
        h.Type = ImGuiContextHookType_Shutdown;
        h.Callback = [](ImGuiContext*, ImGuiContextHook* h) { static_cast<Mask*>(h->UserData)->m_context = nullptr; };
        m_shutdown = ImGui::AddContextHook(c, &h);
        m_context = c;
    }
    static bool ofTheWorld(ImGuiContext* c, const ImDrawList* list) {
        for (auto* w : c->Windows) if (w->DrawList == list) {
            const auto size = w->RootWindow ? w->RootWindow->Size : w->Size;
            return size.x >= c->IO.DisplaySize.x * .8f && size.y >= c->IO.DisplaySize.y * .8f;
        }
        return !list->_OwnerName || strcmp(list->_OwnerName, "##Foreground");
    }
    void cut(ImGuiContext* c) {
        if (c != m_context || c->FrameCount != m_frame) return;
        if (describe) {
            drawings.clear();
            int v = 0;
            for (auto* viewport : c->Viewports) {
                for (auto* list : viewport->DrawDataP.CmdLists) {
                    Drawing d{list->_OwnerName ? list->_OwnerName : "", v, list->CmdBuffer.Size, list->VtxBuffer.Size, 0};
                    for (auto& x : list->VtxBuffer) d.nearPointer += std::abs(x.pos.x - px) < 400 && std::abs(x.pos.y - py) < 400;
                    drawings.push_back(std::move(d));
                }
                ++v;
            }
        }
        for (auto* viewport : c->Viewports) for (auto* list : viewport->DrawDataP.CmdLists) {
            if (list == keep) continue;
            const char* name = list->_OwnerName ? list->_OwnerName : "";
            const bool kept = tables > 0 && (!strcmp(name, "##Background") || !strcmp(name, "##Foreground") || strstr(name, "Atlas") || strstr(name, "atlas") || strstr(name, "umour")) && keepTables(list, tables);
            if (kept && describe) for (auto& d : drawings) if (d.name == name) d.tables = 1;
            for (auto& hole : m_holes) cutCommands(list, hole);
            if (list->_OwnerName && (!strcmp(list->_OwnerName, "##Foreground") || !strcmp(list->_OwnerName, "##Background"))) for (auto& hole : outside) cutCommands(list, hole);
            if ((!m_behind.empty() || !fixed.empty()) && ofTheWorld(c, list)) {
                cutShapes(list, fixed);
                for (auto& hole : m_behind) hole.rows.empty() ? cutCommands(list, hole.rect) : cutAround(list, hole);
            }
            if (kept) for (auto& cmd : list->CmdBuffer) if (isKept(cmd)) cmd.UserCallbackData = nullptr;
        }
    }
};
}
