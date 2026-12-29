// Tooltip: hides all overlays where the game shows a tooltip.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#include "imgui/imgui.h"
#include "plugin_sdk/PluginSDK.h"
#include "src/Watcher.h"
#pragma comment(lib, "user32.lib")

namespace {
using namespace tip;

struct Options {
    bool hide = true, outline = false, record = false;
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
        get("hide", opt.hide); get("show_frame", opt.outline); get("write_dumps", opt.record);   // the test versions saved both as "outline" and "record", switched on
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
        json j{{"hide", opt.hide}, {"show_frame", opt.outline}, {"write_dumps", opt.record}};
        if (writeFile(file(), j.dump(2))) saved = opt;
    }
    void apply() { watcher.record = opt.record; }

    void DrawUI() override {
        if (!enabled || !HostCompatible() || !ctx()->ImGuiContext) return;
        auto* imgui = static_cast<ImGuiContext*>(ctx()->ImGuiContext);
        ImGui::SetCurrentContext(imgui);
        auto& g = ctx()->Game;
        std::vector<Rect> cut;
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
                if (opt.outline)
                    ImGui::GetForegroundDrawList()->AddRect({r.x - 3, r.y - 3}, {r.right() + 3, r.bottom() + 3}, IM_COL32(80, 170, 255, 255), 0, 2);
            }
        }
        holes = static_cast<int>(cut.size());
        if (!opt.hide) cut.clear();
        mask.describe = watcher.dumping();
        mask.px = static_cast<float>(p.x); mask.py = static_cast<float>(p.y);
        if (mask.describe) watcher.setDrawings(mask.drawings);
        mask.set(imgui, std::move(cut));
    }
    void DrawSettings() override {
        if (!HostCompatible() || !ctx()->ImGuiContext) return;
        ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
        ImGui::TextWrapped("Hides the overlays of all plugins where the game shows a tooltip, so that you can read it. Everything beside the tooltip stays. Works for items while a bag, stash or shop is open, and for maps on the Atlas.");
        ImGui::Checkbox("Hide overlays behind tooltips", &opt.hide);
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
POEFIXER_PLUGIN_INFO("poe_tooltip","Tooltip","0.3.1","Tenneteu","Hides the overlays of all plugins where the game shows a tooltip, so that you can read it.")
