// Tooltip: hides all overlays where the game shows a tooltip or the Well of Souls window.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#include "imgui/imgui.h"
#include "plugin_sdk/PluginSDK.h"
#include "src/Watcher.h"
#pragma comment(lib, "user32.lib")

namespace {
using namespace tip;

struct Options {
    bool hide = true, tiers = true, outline = false, record = false;
    bool operator==(const Options&) const = default;
};

struct Tooltip final : PluginSDK::Plugin {
    Options opt, saved;
    Watcher watcher{ctx()};
    Mask mask;
    bool enabled = false;
    int holes = 0;

    const char* GetName() const override { return "poe_tooltip"; }
    bool WantsOverlay() const override { return enabled; }
    std::filesystem::path file() const { return DirectoryPath() / "config" / "settings.json"; }

    void OnEnable(bool) override {
        std::ifstream in(file(), std::ios::binary);
        const auto j = json::parse(in, nullptr, false);
        auto get = [&](const char* key, bool& v) { if (j.is_object() && j.contains(key) && j[key].is_boolean()) v = j[key].get<bool>(); };
        get("hide", opt.hide); get("show_tiers", opt.tiers); get("show_frame", opt.outline); get("write_dumps", opt.record);   // the test versions saved both as "outline" and "record", switched on
        saved = opt;
        if (!HostCompatible() || enabled) return;
        apply();
        watcher.start(DirectoryPath(), PluginSDK_GetInfo()->version);
        enabled = true;
    }
    void OnDisable() override {
        watcher.stop();
        mask.detach();
        enabled = false;
        SaveSettings();
    }
    void SaveSettings() override {
        if (opt == saved || DirectoryPath().empty()) return;
        json j{{"hide", opt.hide}, {"show_tiers", opt.tiers}, {"show_frame", opt.outline}, {"write_dumps", opt.record}};
        if (writeFile(file(), j.dump(2))) saved = opt;
    }
    void apply() { watcher.record = opt.record; watcher.tiers = opt.tiers; }

    void DrawUI() override {
        if (!enabled || !HostCompatible() || !ctx()->ImGuiContext) return;
        auto* imgui = static_cast<ImGuiContext*>(ctx()->ImGuiContext);
        ImGui::SetCurrentContext(imgui);
        auto& g = ctx()->Game;
        std::vector<Rect> cut, behind;
        std::vector<std::pair<Tag, Rect>> tags;
        POINT p{};
        if (g.IsInGame() && g.IsForeground() && !g.IsMenuVisible() && Watcher::pointer(g.GetGameWindow(), p)) {
            const auto screen = g.GetScreenSize();
            // The thread says which element it is. Where it is, and whether it is still there, is read every frame.
            for (auto& f : watcher.found()) {
                Rect r;
                // The game keeps old tooltips in place, so it ends when the pointer leaves the item.
                if (!f.area.contains(static_cast<float>(p.x), static_cast<float>(p.y))) continue;
                if (!ctx()->Ui.IsVisible(f.id) || !ctx()->Ui.ComputeScreenRect(f.id, r.x, r.y, r.w, r.h) ||
                    !tooltipSized(r, static_cast<float>(screen.Width), static_cast<float>(screen.Height))) continue;
                cut.push_back(r);
                if (opt.tiers) for (auto& t : f.tags) tags.push_back({t, r});
                if (opt.outline)
                    ImGui::GetForegroundDrawList()->AddRect({r.x - 3, r.y - 3}, {r.right() + 3, r.bottom() + 3}, IM_COL32(80, 170, 255, 255), 0, 2);
            }
            if (const auto f = watcher.window(); f.id && ctx()->Ui.IsVisible(f.id)) cut.push_back(f.rect);
            if (const auto f = watcher.panel(); f.id && ctx()->Ui.IsVisible(f.id) && ctx()->Ui.IsVisible(f.owner)) behind.push_back(f.rect);
        }
        mask.keep = drawTags(tags);
        holes = static_cast<int>(cut.size());
        if (!opt.hide) { cut.clear(); behind.clear(); }
        mask.describe = watcher.dumping();
        mask.px = static_cast<float>(p.x); mask.py = static_cast<float>(p.y);
        if (mask.describe) watcher.setDrawings(mask.drawings);
        mask.set(imgui, std::move(cut), std::move(behind));
    }
    // In a window of its own, so that the mask can leave it out.
    static const ImDrawList* drawTags(const std::vector<std::pair<Tag, Rect>>& tags) {
        if (tags.empty()) return nullptr;
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
        ImGui::Begin("##poe_tooltip_tags", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                                                    ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove);
        auto* list = ImGui::GetWindowDrawList();
        list->PushClipRectFullScreen();
        for (auto& [t, r] : tags) {
            // Left of the line, in the tooltip's margin, so that it never covers the text. A long one reaches out of the tooltip.
            const float size = std::max(10.f, t.h * .58f), pad = size * .18f;
            const auto text = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0, t.text.c_str());
            const float x = std::max(1.f, r.x + t.x - text.x - 2 * pad - 1), y = r.y + t.y + (t.h - text.y) / 2;
            const ImU32 color = t.best == 1 ? IM_COL32(255, 205, 70, 255) : IM_COL32(110, 220, 120, 255);
            list->AddRectFilled({x, y - 1}, {x + text.x + 2 * pad, y + text.y + 1}, IM_COL32(15, 15, 15, 235), 3);
            list->AddRect({x, y - 1}, {x + text.x + 2 * pad, y + text.y + 1}, color, 3);
            list->AddText(ImGui::GetFont(), size, {x + pad, y}, color, t.text.c_str());
        }
        list->PopClipRect();
        ImGui::End();
        ImGui::PopStyleVar();
        return list;
    }
    void DrawSettings() override {
        if (!HostCompatible() || !ctx()->ImGuiContext) return;
        ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
        ImGui::TextWrapped("Hides the overlays of all plugins where the game shows a tooltip, so that you can read it. Everything beside the tooltip stays. Works for items while a bag, stash or shop is open, and for maps on the Atlas. The Well of Souls window is kept clear too, while it offers modifiers. Behind the Runeshape Combinations panel the radar is hidden, and the prices and weights on its rows stay.");
        ImGui::Checkbox("Hide overlays behind tooltips and game windows", &opt.hide);
        ImGui::Checkbox("Show T1 and T2 beside good modifiers", &opt.tiers);
        ImGui::SetItemTooltip("On magic and rare items, without holding Alt. Gold is tier 1, green is tier 2.\nT1+T4 means that the game added two modifiers up in one line.\nNeeds the game in English. Not on waystones, and not on modifiers with only one tier.");
        ImGui::Checkbox("Show a blue frame around the tooltip", &opt.outline);
        ImGui::SeparatorText("Diagnostics");
        ImGui::Checkbox("Write a dump file when the pointer rests on something", &opt.record);
        if (ImGui::Button("Write a dump file in 5 seconds")) watcher.dumpIn(5000);
        ImGui::TextWrapped("Dump files list the interface elements on screen with their texts, which can include chat. They stay in the plugin's dumps folder on this PC.");
        ImGui::Text("Elements read: %d, dump files written: %d, read failures: %d", watcher.elements(), watcher.written(), watcher.faults());
        apply();
        if (opt != saved && !ImGui::IsAnyItemActive()) SaveSettings();
    }
};
}
extern "C" PLUGIN_API PluginSDK::Plugin* CreatePlugin() { return new Tooltip; }
extern "C" PLUGIN_API void DestroyPlugin(PluginSDK::Plugin* p) { delete p; }
POEFIXER_PLUGIN_INFO("poe_tooltip","Tooltip","0.6.0","Tenneteu","Hides the overlays of all plugins where the game shows a tooltip, so that you can read it, and marks T1 and T2 modifiers.")
