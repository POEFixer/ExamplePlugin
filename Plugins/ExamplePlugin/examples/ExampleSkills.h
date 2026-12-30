// The player's active skills, in five blocks, and his gems:
//   0. Bar slots -> DPS: which skill sits in each slot of the skill bar, with the DPS the game computed for it.
//   1. Live view: every active skill, each frame.
//   2. Timing sampler: measures how long a skill's animation takes from Actor.AnimationId, and starts again when
//      a speed buff changes. The way for a plugin that must know how long a skill takes.
//   3. DAT inspector: the first bytes of a skill's details object (Memory.Read), to find new fields.
//   4. Stat sets: the stats the game evaluated for a skill (EnumerateSkillStats), and its DPS among them.
//   5. Gems: every skill gem with its supports, level and quality (ReadSkillGems, POEFixer 438 and later).
#pragma once

#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include "../../../POEFixer/imgui/imgui.h"
#include "Text.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Examples {

struct SkillTiming {
    float    last_measured_ms = 0.0f;
    float    ema_ms = 0.0f;
    int      samples = 0;
    enum class Mode { None, Auto, Manual } mode = Mode::None;
    int32_t  last_cooldown_seen = 0;    // TotalActiveCooldowns of the previous frame
    double   cooldown_rose_ms = 0.0;    // when that count last rose: the skill was used then (Auto)
};

struct SkillsTabState {
    std::unordered_map<std::string, SkillTiming> timings;  // keyed by SkillKeys()
    std::string  manual_calibrating_skill;                 // the key of the skill to calibrate; empty if none
    bool         last_anim_was_action = false;              // not Idle/Run/Death/TakeHit
    double       transition_t_ms = 0.0;                     // when current action animation began
    bool         action_start_seen = false;                 // ... false: the sampler was opened in mid-action
    double       sampler_drawn_ms = 0.0;                    // the sampler's last frame
    uint64_t     buffs_fingerprint = 0;
    uint64_t     prev_buffs_fingerprint = 0;
    int          dat_inspect_skill_index = -1;              // for DAT Inspector
    int          stat_sets_skill_index = -1;                // for Stat Sets / DPS block
    PluginSDK::SkillGemList gems;                           // the last reading of the gems ...
    double       gems_read_ms = 0.0;                        // ... and when it was made

    // The single-shot timer of the animation line: from Idle to the next Idle, whatever the animation. It has
    // nothing to do with `timings`, which belong to a skill.
    int         auto_prev_anim_id      = -1;
    std::string auto_prev_anim_name;        // name of the animation observed last frame (for attribution)
    bool        auto_measuring         = false;
    double      auto_start_ms          = 0.0;
    float       auto_last_duration_ms  = 0.0f;
    std::string auto_last_anim_name;        // name of the most recent measured animation
};

inline double NowMs() {
    using clock = std::chrono::steady_clock;
    return std::chrono::duration<double, std::milli>(clock::now().time_since_epoch()).count();
}

// Name fragments of the buffs that change animation speed. Extend freely: the fingerprint only has to change
// when such a buff comes, goes or changes its charges.
inline bool IsSpeedBuff(std::string_view name) {
    static const char* kFragments[] = {
        "attack_speed", "cast_speed", "frenzy", "onslaught",
        "haste", "swiftness", "tailwind", "berserk",
        "adrenaline", "phasing", "speed_aura",
    };
    for (const char* f : kFragments) {
        if (name.find(f) != std::string_view::npos) return true;
    }
    return false;
}

inline uint64_t HashBuffsFingerprint(const std::vector<PluginSDK::Buff>& buffs) {
    // FNV-1a over the name and charges of the speed buffs only.
    uint64_t h = 0xcbf29ce484222325ull;
    auto mix = [&](const void* data, size_t len) {
        const uint8_t* p = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < len; ++i) {
            h ^= p[i];
            h *= 0x100000001b3ull;
        }
    };
    for (const auto& b : buffs) {
        if (!IsSpeedBuff(b.Name)) continue;
        mix(b.Name.data(), b.Name.size());
        int16_t ch = b.Charges;
        mix(&ch, sizeof(ch));
    }
    return h;
}

// The player is in the middle of a skill. The Animation enum has over a thousand entries, so the few that are
// no action are listed instead.
inline bool IsActionAnimation(int anim_id) {
    switch (anim_id) {
        case 0x0:  // Idle
        case 0x4:  // Run
        case 0x5:  // TakeHit
        case 0x6:  // Death
            return false;
        default:
            return true;
    }
}

// One key per skill that stays the same from frame to frame. The name alone is none: a skill and its
// command, or one gem socketed twice, share it. On the bar the slot tells them apart, off the bar the
// order among equal names.
inline std::vector<std::string> SkillKeys(const std::vector<PluginSDK::ActiveSkill>& skills) {
    std::vector<std::string> keys;
    keys.reserve(skills.size());
    std::unordered_map<std::string_view, int> seen;
    for (const auto& s : skills)
        keys.push_back(s.IsOnSkillBar ? s.Name + "#" + std::to_string(s.SkillSlotIndex)
                                      : s.Name + "~" + std::to_string(seen[s.Name]++));
    return keys;
}

// One gem and, indented below it, what stands in its sockets.
inline void DrawGemRow(const PluginSDK::GemInfo& gem, bool ascendancy, int depth) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    const std::string& name = gem.Name.empty() ? gem.Path : gem.Name;
    ImGui::Text("%*s%s", depth * 4, "", name.c_str());
    if (ascendancy) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", I18n::Tr("skills_gem_ascendancy"));
    }
    // -1: not known. The level is the gem's own, without what gear and passives add.
    ImGui::TableNextColumn();
    if (gem.Level > 0) ImGui::Text("%d", gem.Level); else ImGui::TextDisabled("%s", I18n::Tr("common_unknown"));
    ImGui::TableNextColumn();
    if (gem.Quality >= 0) ImGui::Text("%d%%", gem.Quality); else ImGui::TextDisabled("%s", I18n::Tr("common_unknown"));
    ImGui::TableNextColumn();
    if (gem.SocketCount > 0) ImGui::Text("%d / %d", static_cast<int>(gem.Sockets.size()), gem.SocketCount);
    for (const PluginSDK::GemInfo& inner : gem.Sockets) DrawGemRow(inner, false, depth + 1);
}

// Reads every gem and every support from the game: once a second, never on every frame.
inline void DrawSkillGems(const PluginSDK::Context* ctx, SkillsTabState& state) {
    if (!ctx->Inventory.HasSkillGems()) {
        ImGui::TextDisabled("%s", I18n::Tr("skills_gems_need_host"));
        return;
    }
    if (const double now = NowMs(); now - state.gems_read_ms >= 1000.0) {
        state.gems_read_ms = now;
        state.gems = ctx->Inventory.ReadSkillGems();
    }
    if (state.gems.Status <= 0) {
        ImGui::TextDisabled("%s", state.gems.Status == 0 ? I18n::Tr("skills_gems_none") : I18n::Tr("skills_gems_unavailable"));
        return;
    }
    if (!ImGui::BeginTable("GemsT", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) return;
    ImGui::TableSetupColumn(I18n::TrId("skills_col_skill"));
    ImGui::TableSetupColumn(I18n::TrId("skills_col_level"));
    ImGui::TableSetupColumn(I18n::TrId("inventory_quality"));
    ImGui::TableSetupColumn(I18n::TrId("inventory_sockets"));
    ImGui::TableHeadersRow();
    for (const PluginSDK::SkillGem& gem : state.gems.Gems) DrawGemRow(gem, gem.Ascendancy, 0);
    ImGui::EndTable();
}

inline void DrawSkillsPanel(const PluginSDK::Context* ctx,
                            const PluginSDK::Snapshot& snapshot,
                            SkillsTabState& state) {
    if (!snapshot.Player.Components.HasActor()) {
        ImGui::TextColored(ImVec4(1, 0.6f, 0.2f, 1), "%s", I18n::Tr("skills_no_actor"));
        return;
    }
    auto actor  = ctx->Components.ReadActor(snapshot.Player.Components.Actor);
    auto skills = ctx->Components.EnumerateActiveSkills(snapshot.Player.Components.Actor);
    auto buffs  = snapshot.Player.Components.HasBuffs()
                      ? ctx->Components.EnumerateBuffs(snapshot.Player.Components.Buffs)
                      : std::vector<PluginSDK::Buff>{};

    // Timings measured under other speed buffs do not count any more.
    state.prev_buffs_fingerprint = state.buffs_fingerprint;
    state.buffs_fingerprint = HashBuffsFingerprint(buffs);
    if (state.buffs_fingerprint != state.prev_buffs_fingerprint) {
        for (auto& kv : state.timings) {
            kv.second.samples = 0;
            kv.second.ema_ms = 0.0f;
            kv.second.last_measured_ms = 0.0f;
        }
    }

    // Block 0. The skill in bar slot i is the only one with IsOnSkillBar && SkillSlotIndex == i. A DPS overlay on
    // the bar does the same and draws over the slot's icon.
    if (ImGui::CollapsingHeader(I18n::TrId("skills_bar_dps"), ImGuiTreeNodeFlags_DefaultOpen)) {
        int maxSlot = -1;
        for (const auto& s : skills)
            if (s.IsOnSkillBar && s.SkillSlotIndex > maxSlot) maxSlot = s.SkillSlotIndex;

        if (maxSlot < 0) {
            ImGui::TextDisabled("%s", I18n::Tr("skills_no_bar_skills"));
        } else if (ImGui::BeginTable("BarSlotsT", 3,
                                     ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
            // Width 0: fits the translated header (and the slot numbers) every frame.
            ImGui::TableSetupColumn(I18n::TrId("skills_col_slot"), ImGuiTableColumnFlags_WidthFixed, 0.0f);
            ImGui::TableSetupColumn(I18n::TrId("skills_col_skill"));
            ImGui::TableSetupColumn(I18n::TrId("skills_col_game_dps"));
            ImGui::TableHeadersRow();
            for (int i = 0; i <= maxSlot; ++i) {
                const PluginSDK::ActiveSkill* found = nullptr;
                for (const auto& s : skills)
                    if (s.IsOnSkillBar && s.SkillSlotIndex == i) { found = &s; break; }

                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::Text("%d", i);
                if (!found) {
                    ImGui::TableNextColumn(); ImGui::TextDisabled("%s", I18n::Tr("common_empty"));
                    ImGui::TableNextColumn(); ImGui::TextDisabled("-");
                    continue;
                }
                ImGui::TableNextColumn(); ImGui::Text("%s", found->Name.c_str());

                // SkillDetailsAddr is good for this frame only: `skills` was enumerated in it.
                int dps100 = -1;
                for (const auto& e : ctx->Components.EnumerateSkillStats(found->SkillDetailsAddr)) {
                    if (e.StatId == 691) { dps100 = e.Value; break; }  // hundred_times_damage_per_second
                }
                ImGui::TableNextColumn();
                if (dps100 >= 0) ImGui::TextColored(ImVec4(0.3f, 1, 0.3f, 1), "%.2f", dps100 / 100.0);
                else             ImGui::TextDisabled("%s", I18n::Tr("skills_dps_not_available"));
            }
            ImGui::EndTable();
        }
    }

    // Block 5.
    if (ImGui::CollapsingHeader(I18n::TrId("skills_gems"))) DrawSkillGems(ctx, state);

    // Block 1.
    if (ImGui::CollapsingHeader(I18n::TrId("skills_live_view"), ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginTable("LiveSkillT", 8,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn(I18n::TrId("common_name"));
            ImGui::TableSetupColumn(I18n::TrId("skills_col_bar"));
            ImGui::TableSetupColumn(I18n::TrId("skills_col_stage"));
            ImGui::TableSetupColumn(I18n::TrId("skills_col_type"));
            ImGui::TableSetupColumn(I18n::TrId("skills_col_uses"));
            ImGui::TableSetupColumn(I18n::TrId("skills_col_cooldown"));
            ImGui::TableSetupColumn(I18n::TrId("common_charges"));
            ImGui::TableSetupColumn(I18n::TrId("common_usable"));
            ImGui::TableHeadersRow();
            for (const auto& s : skills) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::Text("%s", s.Name.c_str());
                ImGui::TableNextColumn();
                if (s.IsOnSkillBar) ImGui::TextColored(ImVec4(0.3f, 1, 0.3f, 1), "#%d", s.SkillSlotIndex);
                else                ImGui::TextDisabled("-");
                ImGui::TableNextColumn(); ImGui::Text("%d", s.UseStage);
                ImGui::TableNextColumn(); ImGui::Text("%d", s.CastType);
                ImGui::TableNextColumn(); ImGui::Text("%d", s.TotalUses);
                ImGui::TableNextColumn(); ImGui::Text("%d", s.TotalCooldownMs);
                ImGui::TableNextColumn();
                if (s.MaxUses > 0) {
                    int remaining = s.MaxUses - s.TotalActiveCooldowns;
                    if (remaining < 0) remaining = 0;
                    ImGui::Text("%d/%d", remaining, s.MaxUses);
                } else {
                    ImGui::TextDisabled("-/-");
                }
                ImGui::TableNextColumn();
                ImGui::TextColored(s.CanBeUsed ? ImVec4(0.3f,1,0.3f,1) : ImVec4(1,0.3f,0.3f,1),
                                   "%s", YesNo(s.CanBeUsed));
            }
            ImGui::EndTable();
        }
    }

    // Block 2.
    if (ImGui::CollapsingHeader(I18n::TrId("skills_timing_sampler"), ImGuiTreeNodeFlags_DefaultOpen)) {
        Show(I18n::TrF("skills_buffs_fingerprint",
                       { { "value", Num("0x%016llX", (unsigned long long)state.buffs_fingerprint) } }));
        ImGui::SameLine();
        Show(I18n::TrF("skills_buffs_fingerprint_state",
                       { { "state", state.buffs_fingerprint == state.prev_buffs_fingerprint
                                        ? I18n::Tr("skills_fingerprint_stable")
                                        : I18n::Tr("skills_fingerprint_changed") } }));

        const std::vector<std::string> keys = SkillKeys(skills);
        const double now_ms = NowMs();
        // Not drawn for a while (the header closed, another tab): what happened meanwhile was not seen.
        // The counts and the animation of this frame are the new starting point.
        const bool resumed = now_ms - state.sampler_drawn_ms > 250.0;
        state.sampler_drawn_ms = now_ms;

        // A skill's cooldown starts when the skill is used, at the start of its animation or close to it.
        for (size_t i = 0; i < skills.size(); ++i) {
            const auto [it, added] = state.timings.try_emplace(keys[i]);
            SkillTiming& t = it->second;
            if (!added && !resumed && skills[i].TotalActiveCooldowns > t.last_cooldown_seen)
                t.cooldown_rose_ms = now_ms;
            t.last_cooldown_seen = skills[i].TotalActiveCooldowns;
        }

        const bool is_action = IsActionAnimation(actor.AnimationId);
        const bool was_action = resumed ? is_action : state.last_anim_was_action;
        state.last_anim_was_action = is_action;
        if (resumed) {
            state.action_start_seen = false;
            state.auto_prev_anim_id = -1;
            state.auto_measuring = false;
        }

        if (!was_action && is_action) {
            state.transition_t_ms = now_ms;
            state.action_start_seen = true;
        } else if (was_action && !is_action && state.action_start_seen) {
            state.action_start_seen = false;
            const float dt = static_cast<float>(now_ms - state.transition_t_ms);

            // 1. An armed manual calibration always wins.
            std::string attributed = state.manual_calibrating_skill;
            SkillTiming::Mode used_mode = SkillTiming::Mode::Manual;
            state.manual_calibrating_skill.clear();
            if (attributed.empty()) {
                // 2. Auto: the skill whose active cooldowns rose during this action (100 ms of grace: the
                //    count and the animation are read one after the other).
                used_mode = SkillTiming::Mode::Auto;
                for (size_t i = 0; i < skills.size() && attributed.empty(); ++i) {
                    if (skills[i].MaxUses > 0 &&
                        state.timings[keys[i]].cooldown_rose_ms >= state.transition_t_ms - 100.0)
                        attributed = keys[i];
                }
            }

            if (!attributed.empty()) {
                auto& t = state.timings[attributed];
                t.last_measured_ms = dt;
                t.ema_ms = (t.samples == 0) ? dt : (0.7f * t.ema_ms + 0.3f * dt);
                t.samples += 1;
                t.mode = used_mode;
            }
        }

        // From Idle (id 0) to the next Idle. The name comes from the frame before: once the end is seen,
        // actor.AnimationName already says "Idle".
        {
            const int curId = actor.AnimationId;
            if (state.auto_prev_anim_id == -1) {
                state.auto_prev_anim_id = curId;
            } else if (state.auto_prev_anim_id == 0 && curId != 0) {
                state.auto_measuring = true;
                state.auto_start_ms  = now_ms;
            } else if (state.auto_prev_anim_id != 0 && curId == 0 && state.auto_measuring) {
                state.auto_last_duration_ms = static_cast<float>(now_ms - state.auto_start_ms);
                state.auto_last_anim_name   = state.auto_prev_anim_name;
                state.auto_measuring        = false;
            }
            state.auto_prev_anim_id   = curId;
            state.auto_prev_anim_name = actor.AnimationName;
        }

        // The animation names are the game's own.
        const char* animKind = is_action ? I18n::Tr("skills_anim_action") : I18n::Tr("skills_anim_idle");
        if (state.auto_last_duration_ms > 0.0f) {
            Show(I18n::TrF("skills_current_anim_last",
                           { { "name", actor.AnimationName },
                             { "id", Num("0x%X", actor.AnimationId) },
                             { "kind", animKind },
                             { "ms", Num("%.0f", state.auto_last_duration_ms) },
                             { "last", state.auto_last_anim_name } }));
        } else {
            Show(I18n::TrF("skills_current_anim",
                           { { "name", actor.AnimationName },
                             { "id", Num("0x%X", actor.AnimationId) },
                             { "kind", animKind } }));
        }
        ImGui::Spacing();

        if (ImGui::BeginTable("SamplerT", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn(I18n::TrId("skills_col_skill"));
            ImGui::TableSetupColumn(I18n::TrId("skills_col_mode"));
            ImGui::TableSetupColumn(I18n::TrId("skills_col_samples"));
            ImGui::TableSetupColumn(I18n::TrId("skills_col_last_ms"));
            ImGui::TableSetupColumn(I18n::TrId("skills_col_ema_ms"));
            ImGui::TableSetupColumn(I18n::TrId("skills_col_action"));
            ImGui::TableHeadersRow();
            for (size_t i = 0; i < skills.size(); ++i) {
                const PluginSDK::ActiveSkill& s = skills[i];
                ImGui::TableNextRow();
                ImGui::PushID(static_cast<int>(i));
                auto it = state.timings.find(keys[i]);
                ImGui::TableNextColumn(); ImGui::Text("%s", s.Name.c_str());
                ImGui::TableNextColumn();
                if (it == state.timings.end() || it->second.mode == SkillTiming::Mode::None) {
                    ImGui::TextDisabled("-");
                } else {
                    ImGui::Text("%s", it->second.mode == SkillTiming::Mode::Auto ? I18n::Tr("skills_mode_auto")
                                                                                 : I18n::Tr("skills_mode_manual"));
                }
                ImGui::TableNextColumn(); ImGui::Text("%d", it != state.timings.end() ? it->second.samples : 0);
                ImGui::TableNextColumn(); ImGui::Text("%.0f", it != state.timings.end() ? it->second.last_measured_ms : 0.0f);
                ImGui::TableNextColumn(); ImGui::Text("%.0f", it != state.timings.end() ? it->second.ema_ms : 0.0f);
                ImGui::TableNextColumn();
                if (!s.Name.empty() && state.manual_calibrating_skill == keys[i]) {
                    if (ImGui::SmallButton(I18n::TrId("skills_calibrate_cancel"))) state.manual_calibrating_skill.clear();
                } else {
                    if (ImGui::SmallButton(I18n::TrId("skills_calibrate"))) {
                        if (!s.Name.empty()) state.manual_calibrating_skill = keys[i];
                    }
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }

        if (ImGui::Button(I18n::TrId("skills_reset_timings"))) {
            state.timings.clear();
        }

        ImGui::Spacing();
        ImGui::TextWrapped("%s", I18n::Tr("skills_sampler_tip"));
    }

    // Block 3.
    if (ImGui::CollapsingHeader(I18n::TrId("skills_dat_inspector"))) {
        if (skills.empty()) {
            ImGui::TextDisabled("%s", I18n::Tr("skills_no_active"));
        } else {
            if (state.dat_inspect_skill_index < 0
                || state.dat_inspect_skill_index >= (int)skills.size()) {
                state.dat_inspect_skill_index = 0;
            }
            const char* current = skills[state.dat_inspect_skill_index].Name.c_str();
            if (ImGui::BeginCombo(I18n::TrId("skills_dat_skill"), current)) {
                for (int i = 0; i < (int)skills.size(); ++i) {
                    bool selected = (i == state.dat_inspect_skill_index);
                    ImGui::PushID(i);   // two skills can share a name
                    if (ImGui::Selectable(skills[i].Name.c_str(), selected)) {
                        state.dat_inspect_skill_index = i;
                    }
                    ImGui::PopID();
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            const auto& sel = skills[state.dat_inspect_skill_index];
            uintptr_t addr = sel.SkillDetailsAddr;
            ImGui::Text("SkillDetailsAddr: 0x%016llX", (unsigned long long)addr);
            uint8_t buf[0x100] = {};
            int32_t ok = 0;
            if (addr != 0) ok = ctx->Memory.Read(addr, buf, sizeof(buf));
            if (!ok) {
                ImGui::TextDisabled("%s", I18n::Tr("skills_read_failed"));
            } else {
                ImGui::BeginChild("DatHex", ImVec2(0, 260), true);
                for (size_t row = 0; row < sizeof(buf); row += 16) {
                    ImGui::Text("%04zX:", row);
                    ImGui::SameLine();
                    for (size_t col = 0; col < 16; ++col) {
                        ImGui::SameLine();
                        ImGui::Text("%02X", buf[row + col]);
                    }
                }
                ImGui::EndChild();
            }
        }
    }

    // Block 4. EnumerateSkillStats gives {SetIndex, StatId, Value}; StatId is the Stats.dat row + 1. Set 0 is the
    // skill's current context: always there, also with the panels closed, and it holds the DPS the game's skills
    // panel shows. Later sets belong to parts of the skill (a summon's or a command's minion damage). The game
    // computes the DPS stats only for contexts it displays: those of an infusion tab or the other weapon set may
    // be missing.
    if (ImGui::CollapsingHeader(I18n::TrId("skills_stat_sets"))) {
        if (skills.empty()) {
            ImGui::TextDisabled("%s", I18n::Tr("skills_no_active"));
        } else {
            if (state.stat_sets_skill_index < 0
                || state.stat_sets_skill_index >= (int)skills.size()) {
                state.stat_sets_skill_index = 0;
            }
            const char* current = skills[state.stat_sets_skill_index].Name.c_str();
            if (ImGui::BeginCombo(I18n::TrId("skills_stat_sets_skill"), current)) {
                for (int i = 0; i < (int)skills.size(); ++i) {
                    bool selected = (i == state.stat_sets_skill_index);
                    ImGui::PushID(i);
                    if (ImGui::Selectable(skills[i].Name.c_str(), selected)) {
                        state.stat_sets_skill_index = i;
                    }
                    ImGui::PopID();
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }

            const auto& sel = skills[state.stat_sets_skill_index];
            auto stats = ctx->Components.EnumerateSkillStats(sel.SkillDetailsAddr);

            // A stat can appear in several sets (a skill of several parts): the first is the game's primary evaluation.
            struct { int set = -1; int value = 0; } dps, aps, cps, avg_hit, avg_use, show_avg, cast_ms;
            for (const auto& e : stats) {
                auto take = [&](decltype(dps)& slot) {
                    if (slot.set < 0) { slot.set = e.SetIndex; slot.value = e.Value; }
                };
                switch (e.StatId) {
                    // Runtime ids of PoE2 1.0.1 (2026-12-23): a patch moves them, re-derive them by Stats.dat Id.
                    case 690:  take(aps);      break;  // hundred_times_attacks_per_second
                    case 691:  take(dps);      break;  // hundred_times_damage_per_second
                    case 694:  take(cps);      break;  // hundred_times_casts_per_second
                    case 1965: take(avg_hit);  break;  // hundred_times_average_damage_per_hit
                    case 1966: take(avg_use);  break;  // hundred_times_average_damage_per_skill_use
                    case 2063: take(show_avg); break;  // skill_show_average_damage_instead_of_dps
                    case 693:  take(cast_ms);  break;  // base_spell_cast_time_ms
                }
            }

            if (dps.set >= 0) {
                ImGui::TextColored(ImVec4(0.3f, 1, 0.3f, 1), "%s",
                    I18n::TrF("skills_game_dps", { { "dps", Num("%.2f", dps.value / 100.0) } }).c_str());
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.3f, 1, 0.3f, 1), "%s",
                    I18n::TrF("skills_game_dps_source", { { "set", Num("%d", dps.set) } }).c_str());
            } else if (show_avg.set >= 0 && show_avg.value != 0) {
                ImGui::TextColored(ImVec4(1, 0.8f, 0.3f, 1), "%s", I18n::Tr("skills_shows_average"));
            } else {
                ImGui::TextDisabled("%s", I18n::Tr("skills_no_dps_stat"));
            }
            if (aps.set >= 0)     Show(I18n::TrF("skills_attacks_per_second", { { "value", Num("%.2f", aps.value / 100.0) } }));
            if (cps.set >= 0)     Show(I18n::TrF("skills_casts_per_second", { { "value", Num("%.2f", cps.value / 100.0) } }));
            if (avg_hit.set >= 0) Show(I18n::TrF("skills_avg_damage_hit", { { "value", Num("%.2f", avg_hit.value / 100.0) } }));
            if (avg_use.set >= 0) Show(I18n::TrF("skills_avg_damage_use", { { "value", Num("%.2f", avg_use.value / 100.0) } }));
            if (cast_ms.set >= 0) Show(I18n::TrF("skills_base_cast_time", { { "value", Num("%d", cast_ms.value) } }));
            // Cross-check the game's formula: dps = rate/100 * avg (both x100).
            if (dps.set >= 0 && avg_use.set >= 0 && (aps.set >= 0 || cps.set >= 0)) {
                double rate = (aps.set >= 0 ? aps.value : cps.value) / 100.0;
                ImGui::TextDisabled("%s", I18n::TrF("skills_cross_check",
                    { { "value", Num("%.2f", rate * (avg_use.value / 100.0)) } }).c_str());
            }
            ImGui::Spacing();

            if (stats.empty()) {
                ImGui::TextDisabled("%s", I18n::Tr("skills_no_stat_sets"));
            } else {
                int currentSet = -1;
                bool setOpen = false;
                for (const auto& e : stats) {
                    if (e.SetIndex != currentSet) {
                        if (setOpen) { ImGui::EndTable(); ImGui::TreePop(); }
                        currentSet = e.SetIndex;
                        setOpen = false;
                        int count = 0;
                        for (const auto& e2 : stats) if (e2.SetIndex == currentSet) ++count;
                        // The text holds the stat count; the id after "###" only the set.
                        const std::string label =
                            I18n::TrF("skills_stat_set", { { "set", Num("%d", currentSet) },
                                                           { "count", Num("%d", count) } }) +
                            "###set" + std::to_string(currentSet);
                        if (ImGui::TreeNode(label.c_str())) {
                            if (ImGui::BeginTable("SkillStatT", 3,
                                                  ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                                // "StatId" names the SDK field.
                                ImGui::TableSetupColumn("StatId (rid+1)", ImGuiTableColumnFlags_WidthFixed, 0.0f);
                                ImGui::TableSetupColumn(I18n::TrId("common_value"), ImGuiTableColumnFlags_WidthFixed, 0.0f);
                                ImGui::TableSetupColumn(I18n::TrId("skills_col_value_100"));
                                ImGui::TableHeadersRow();
                                setOpen = true;
                            } else {
                                ImGui::TreePop();
                            }
                        }
                    }
                    if (setOpen) {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn(); ImGui::Text("%d", e.StatId);
                        ImGui::TableNextColumn(); ImGui::Text("%d", e.Value);
                        ImGui::TableNextColumn(); ImGui::Text("%.2f", e.Value / 100.0);
                    }
                }
                if (setOpen) { ImGui::EndTable(); ImGui::TreePop(); }
                ImGui::TextWrapped("%s", I18n::Tr("skills_stat_id_note"));
            }
        }
    }
}

}  // namespace Examples
