// The tiers of an item's modifiers, and which lines of a tooltip they belong to. Pure logic, no host calls.
//
// POEFixer comes with one table per item class (Resources/mod_categories). They are read from there, not copied.
//
// Copyright (C) Tenneteu. Licensed under the GNU General Public License v3.0 (see LICENSE).
#pragma once
#include "third_party/nlohmann/json.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace tip {
// Which tiers are marked, one bit each. The last one stands for tier 10 and every weaker one.
constexpr int kTierChoices = 10;
constexpr unsigned kAllTiers = (1u << kTierChoices) - 1, kBestTiers = 3;
inline unsigned tierBit(int tier) { return tier < 1 ? 0 : 1u << (std::min(tier, kTierChoices) - 1); }

// One modifier of an item. Tier 1 is the best. `tiers` is how many there are for this item class.
struct TieredMod {
    std::string id;
    uint32_t hash = 0;
    float value = 0;
    int tier = 0, tiers = 0;                    // 0: not in the table
    std::vector<std::string> lines;             // its lines in the tooltip, as `plain` writes them
    // With a single tier there is nothing to compare.
    bool marked(unsigned chosen) const { return tiers > 1 && (tierBit(tier) & chosen); }
};

// A line without markup, capitals and numbers: "+39% to [Resistances|Fire Resistance]" is "#% to fire resistance".
inline std::string plain(const std::string& text, std::vector<float>* numbers = nullptr) {
    std::string s;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '<') { const auto end = text.find('>', i); if (end != std::string::npos) { i = end; continue; } }
        if (c == '[') {
            const auto end = text.find(']', i);
            if (end != std::string::npos) {
                const auto bar = text.find('|', i);
                const auto from = bar < end ? bar + 1 : i + 1;
                s += text.substr(from, end - from);
                i = end;
                continue;
            }
        }
        if (c != '{' && c != '}' && c != '\r') s += c;
    }
    std::string out;
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    for (size_t i = 0; i < s.size();) {
        if (digit(s[i]) || s[i] == '#') {
            if (!out.empty() && (out.back() == '+' || out.back() == '-') && (out.size() == 1 || out[out.size() - 2] == ' ')) out.pop_back();
            if (s[i] == '#') ++i;
            else {
                std::string number;
                while (i < s.size() && (digit(s[i]) || ((s[i] == '.' || s[i] == ',') && i + 1 < s.size() && digit(s[i + 1])))) { if (s[i] != ',') number += s[i]; ++i; }
                if (numbers) numbers->push_back(static_cast<float>(std::atof(number.c_str())));
            }
            out += '#';
        } else {
            const char c = s[i++];
            out += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
        }
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    return out;
}

class Tiers {
public:
    explicit Tiers(std::filesystem::path dir = {}) : m_dir(std::move(dir)) {}
    // The class of an item by its metadata path, "" if unknown.
    std::string classOf(const std::string& path) {
        if (m_classes.empty()) {
            const auto j = load("base_index.min.json");
            if (j.is_object()) for (auto& [key, value] : j.items()) if (value.is_string()) m_classes[key] = value.get<std::string>();
        }
        const auto it = m_classes.find(path);
        return it == m_classes.end() ? "" : it->second;
    }
    // Fills in the tier and the lines.
    void look(const std::string& itemClass, TieredMod& mod) {
        if (itemClass.empty()) return;
        auto [it, fresh] = m_tables.try_emplace(itemClass);
        if (fresh) it->second = table(itemClass);
        const TieredMod* found = nullptr;
        if (auto a = it->second.byHash.find(mod.hash); mod.hash && a != it->second.byHash.end()) found = &a->second;
        else if (auto b = it->second.byId.find(mod.id); b != it->second.byId.end()) found = &b->second;
        if (found) { mod.tier = found->tier; mod.tiers = found->tiers; mod.lines = found->lines; }
    }

private:
    struct Table { std::unordered_map<uint32_t, TieredMod> byHash; std::unordered_map<std::string, TieredMod> byId; };
    std::filesystem::path m_dir;
    std::unordered_map<std::string, std::string> m_classes;
    std::map<std::string, Table> m_tables;

    nlohmann::json load(const std::string& name) const {
        std::ifstream in(m_dir / name, std::ios::binary);
        return in ? nlohmann::json::parse(in, nullptr, false) : nlohmann::json();
    }
    Table table(const std::string& itemClass) const {
        Table out;
        auto file = itemClass;
        std::replace(file.begin(), file.end(), ' ', '_');
        const auto j = load(file + ".json");
        if (!j.is_object()) return out;
        for (auto* list : {"prefixes", "suffixes", "basePrefixes", "baseSuffixes", "runePrefixes", "runeSuffixes"}) {
            if (!j.contains(list) || !j[list].is_array()) continue;
            for (auto& group : j[list]) {
                if (!group.is_object() || !group.contains("tiers") || !group["tiers"].is_array()) continue;
                TieredMod mod;
                mod.tiers = static_cast<int>(group["tiers"].size());
                auto text = group.value("text", "");
                for (size_t from = 0; from <= text.size();) {       // "# to Armour / # to Evasion Rating"
                    auto to = text.find(" / ", from);
                    if (to == std::string::npos) to = text.size();
                    if (auto line = plain(text.substr(from, to - from)); !line.empty()) mod.lines.push_back(line);
                    from = to + 3;
                }
                for (auto& tier : group["tiers"]) {
                    if (!tier.is_object()) continue;
                    mod.tier = tier.value("tier", 0); mod.id = tier.value("id", ""); mod.hash = tier.value("hash32", 0u);
                    if (mod.hash) out.byHash[mod.hash] = mod;
                    if (!mod.id.empty()) out.byId[mod.id] = mod;
                }
            }
        }
        return out;
    }
};

struct TextLine { std::string text; float y = 0, h = 0, x = 0, w = 0; };
struct Tag { std::string text; int best = 0; float x = 0, y = 0, h = 0; };     // at the left end of its line. best 0: the item level, -1: damage per second

// The item level, beside the line below the name, which says what kind of item it is. That line is short and centred, so
// there is room. lines: in reading order. Nothing if the game shows the level itself, as it does with Alt.
inline std::vector<Tag> levelTag(const std::vector<TextLine>& lines, int level) {
    const TextLine *name = nullptr, *at = nullptr;
    for (auto& l : lines) {
        const auto text = plain(l.text);
        if (text.empty()) continue;
        if (text.starts_with("item level")) return {};
        if (!name) name = &l;
        // The name can have two lines, which share one box. A second box beside it, such as a rune's, is centred elsewhere.
        else if (!at && l.y > name->y && (std::abs(l.x - name->x) > .5f || std::abs(l.w - name->w) > .5f) && std::abs(l.x + l.w / 2 - name->x - name->w / 2) < 4) at = &l;
    }
    if (!name || level <= 0) return {};
    if (!at) at = name;
    return {{"iLvl " + std::to_string(level), 0, at->x - at->h * .3f, at->y, at->h}};
}

// The numbers behind the colon of a property, without its markup: "Cold Damage: <cold>{28-42}" gives 28 and 42. With
// `whole`, three digits behind a point or comma belong to a thousand, which some regions write as 1.024.
inline std::vector<double> valuesOf(const std::string& text, bool whole) {
    std::vector<double> out;
    auto digit = [&](size_t i) { return i < text.size() && text[i] >= '0' && text[i] <= '9'; };
    size_t i = text.find(':');
    for (i = i == std::string::npos ? text.size() : i + 1; i < text.size();) {
        if (text[i] == '<') { const auto end = text.find('>', i); if (end != std::string::npos) { i = end + 1; continue; } }
        if (!digit(i)) { ++i; continue; }
        std::string number;
        for (; i < text.size(); ++i) {
            if (digit(i)) { number += text[i]; continue; }
            if ((text[i] != '.' && text[i] != ',') || !digit(i + 1)) break;
            if (whole && digit(i + 2) && digit(i + 3) && !digit(i + 4)) continue;
            number += '.';
        }
        out.push_back(std::atof(number.c_str()));
    }
    return out;
}
// A weapon's physical and elemental damage per second, as the tooltip states damage and attacks, so quality, runes and
// modifiers are in it. lines: in reading order, English.
inline std::vector<Tag> damageTags(const std::vector<TextLine>& lines) {
    const TextLine *name = nullptr, *at[2] = {};
    double damage[2] = {}, attacks = 0;
    for (auto& l : lines) {
        const auto text = plain(l.text);
        if (text.empty()) continue;
        if (!name) name = &l;
        if (std::abs(l.x + l.w / 2 - name->x - name->w / 2) >= 4) continue;      // another item beside it
        if (text.starts_with("attacks per second:")) {
            if (const auto v = valuesOf(l.text, false); !v.empty()) attacks = v[0];
            break;                                                              // it stands below the damage
        }
        int kind = -1;
        if (text.starts_with("physical damage:")) kind = 0;
        for (auto* element : {"fire damage:", "cold damage:", "lightning damage:", "elemental damage:"}) if (text.starts_with(element)) kind = 1;
        if (kind < 0) continue;
        const auto v = valuesOf(l.text, true);
        for (size_t i = 0; i + 1 < v.size(); i += 2) damage[kind] += (v[i] + v[i + 1]) / 2;
        if (!at[kind]) at[kind] = &l;
    }
    std::vector<Tag> out;
    for (int kind : {0, 1}) if (at[kind] && attacks > 0 && damage[kind] > 0) {
        char text[48];
        snprintf(text, sizeof(text), "%s %.1f", kind ? "eDPS" : "pDPS", damage[kind] * attacks);
        out.push_back({text, -1, at[kind]->x - at[kind]->h * .3f, at[kind]->y, at[kind]->h});
    }
    return out;
}

// The game adds modifiers of the same kind up to one line. Its tag names them all, if one of them is chosen: "T1+T4".
inline std::vector<Tag> tagsFor(const std::vector<TextLine>& lines, const std::vector<TieredMod>& mods, unsigned chosen = kBestTiers) {
    std::map<std::string, std::vector<size_t>> places;
    std::vector<std::vector<float>> numbers(lines.size());
    for (size_t i = 0; i < lines.size(); ++i) if (const auto key = plain(lines[i].text, &numbers[i]); !key.empty()) places[key].push_back(i);
    std::map<std::string, std::vector<const TieredMod*>> wanted;
    for (auto& m : mods) if (m.tier > 0) for (auto& line : m.lines) wanted[line].push_back(&m);
    std::vector<Tag> out;
    for (auto& [key, from] : wanted) {
        const auto at = places.find(key);
        if (at == places.end() || std::none_of(from.begin(), from.end(), [&](auto* m) { return m->marked(chosen); })) continue;
        // An implicit modifier or a rune can have the same words. They stand above, so the last line counts, unless the value tells.
        size_t line = at->second.back();
        if (from.size() == 1 && from[0]->lines.size() == 1)
            for (auto i : at->second) if (!numbers[i].empty() && std::abs(numbers[i][0] - std::abs(from[0]->value)) < .01f) line = i;
        std::vector<int> tiers;
        for (auto* m : from) tiers.push_back(m->tier);
        std::sort(tiers.begin(), tiers.end());
        Tag tag;
        for (int t : tiers) tag.text += (tag.text.empty() ? "T" : "+T") + std::to_string(t);
        tag.best = 99;
        for (auto* m : from) if (m->tiers > 1) tag.best = std::min(tag.best, m->tier);
        tag.x = lines[line].x; tag.y = lines[line].y; tag.h = lines[line].h;
        out.push_back(std::move(tag));
    }
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.y < b.y; });
    return out;
}
}
