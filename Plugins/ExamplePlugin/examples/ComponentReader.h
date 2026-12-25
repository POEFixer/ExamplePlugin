#pragma once
// The component addresses that come with every entity (Entity::Components), read through
// ctx->Components.ReadXxx(), and the service's enumerators and helpers.

#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include "../../../POEFixer/imgui/imgui.h"
#include "ExampleEntities.h"   // EntityList
#include "SdkStatus.h"
#include "Text.h"
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

namespace Examples {

// The first items on the ground. Each is a WorldItem container entity; the item itself (with the
// Mods / Base / Stack / Sockets components) is another entity, reached via
// ctx->Entities.GetWorldItemInner(containerAddress). Those reads go to the game's memory, so they are
// made once per copy of the entity list, for the rows shown, and never per frame.
struct GroundItems {
    static constexpr size_t kRows = 20;
    struct Row {
        uint32_t Id = 0;
        std::optional<PluginSDK::Entity> Inner;   // nullopt: not resolved yet
        PluginSDK::ItemMods Mods;                 // Valid == false (and all zero) when it could not be read
        std::string UniqueName, BaseTypeName;     // the game's own names: shown as the game gives them
    };
    int Total = 0;   // of the whole list
    std::vector<Row> Rows;

    void Refresh(const PluginSDK::Context* ctx, const EntityList& list) {
        if (m_revision == list.Revision) return;
        m_revision = list.Revision;
        Total = 0;
        Rows.clear();
        for (const auto& e : list.Entities) {
            if (e.EntityType != PluginSDK::EntityType::Item) continue;
            ++Total;
            if (Rows.size() >= kRows) continue;
            Row row;
            row.Id = e.Id;
            row.Inner = ctx->Entities.GetWorldItemInner(e.Address);
            if (row.Inner) {
                // The InventoryService readers resolve a container by themselves: its own address will do.
                row.Mods = ctx->Inventory.ReadItemMods(e.Address);
                row.BaseTypeName = ctx->Inventory.ReadItemBaseTypeName(e.Address);
                row.UniqueName = ctx->Inventory.ReadItemUniqueName(e.Address);
            }
            Rows.push_back(std::move(row));
        }
    }

private:
    uint64_t m_revision = 0;   // EntityList::Revision
};

// The last two parts of a metadata path ("Rings/Ring1"), ASCII.
inline std::string LastPathParts(const std::wstring& path) {
    std::string narrow;
    narrow.reserve(path.size());
    for (wchar_t c : path) narrow += (c < 128) ? static_cast<char>(c) : '?';
    const size_t last = narrow.rfind('/');
    const size_t previous = (last != std::string::npos && last > 0) ? narrow.rfind('/', last - 1) : std::string::npos;
    return previous != std::string::npos ? narrow.substr(previous + 1) : narrow;
}

// "... (12 more with Life)" under a list that stopped at its row limit.
inline void ShowMoreWith(const char* component, long long more) {
    if (more > 0)
        ImGui::TextDisabled("%s", I18n::TrF("components_more_with",
            { { "count", Num("%lld", more) }, { "component", component } }).c_str());
}

inline void ShowComponentReaderDemo(const PluginSDK::Context* ctx,
                                    const PluginSDK::Snapshot& snapshot,
                                    EntityList& list, GroundItems& ground) {
    if (!ctx) return;
    if (snapshot.State != PluginSDK::GameState::InGame) {
        ImGui::TextDisabled("%s", I18n::Tr("common_not_in_game"));
        return;
    }
    list.Refresh(ctx, snapshot.AreaChangeCounter);
    const std::vector<PluginSDK::Entity>& entities = list.Entities;

    ImGui::TextUnformatted(I18n::Tr("components_title"));
    ImGui::Separator();

    if (ImGui::CollapsingHeader(I18n::TrId("components_entity_health"))) {
        const auto withLife = std::count_if(entities.begin(), entities.end(),
            [](const PluginSDK::Entity& e) { return e.Components.HasLife(); });
        int shown = 0;
        for (const auto& entity : entities) {
            if (!entity.Components.HasLife()) continue;

            auto life = ctx->Components.ReadLife(entity.Components.Life);
            if (!life.Valid) continue;

            float hpPct = ctx->Components.GetHealthPercent(entity.Components.Life);
            Show(I18n::TrF("components_entity_hp", { { "id", Num("%u", entity.Id) },
                                                     { "current", Num("%d", life.Health.Current) },
                                                     { "max", Num("%d", life.Health.Total) },
                                                     { "percent", Num("%.0f", hpPct) } }));

            if (++shown >= 20) {
                ShowMoreWith("Life", withLife - shown);
                break;
            }
        }
        if (shown == 0) ImGui::TextDisabled("%s", I18n::Tr("components_no_life"));
    }

    if (ImGui::CollapsingHeader(I18n::TrId("components_entity_positions"))) {
        const auto withRender = std::count_if(entities.begin(), entities.end(),
            [](const PluginSDK::Entity& e) { return e.Components.HasRender(); });
        int shown = 0;
        for (const auto& entity : entities) {
            if (!entity.Components.HasRender()) continue;

            auto render = ctx->Components.ReadRender(entity.Components.Render);
            if (!render.Valid) continue;

            Show(I18n::TrF("components_entity_world", { { "id", Num("%u", entity.Id) },
                                                        { "x", Num("%.1f", render.WorldX) },
                                                        { "y", Num("%.1f", render.WorldY) },
                                                        { "z", Num("%.1f", render.WorldZ) } }));

            if (++shown >= 20) {
                ShowMoreWith("Render", withRender - shown);
                break;
            }
        }
        if (shown == 0) ImGui::TextDisabled("%s", I18n::Tr("components_no_render"));
    }

    if (ImGui::CollapsingHeader(I18n::TrId("components_ground_items"))) {
        ground.Refresh(ctx, list);
        Show(I18n::TrF("components_world_items", { { "total", Num("%d", ground.Total) } }));
        if (ground.Total == 0) {
            ImGui::TextDisabled("%s", I18n::Tr("components_walk_near_item"));
        } else {
            ImGui::Separator();
            for (const GroundItems::Row& row : ground.Rows) {
                if (!row.Inner) {
                    ImGui::TextDisabled("id=%u", row.Id);   // a field dump (code), then the note (a text)
                    ImGui::SameLine();
                    ImGui::TextDisabled("%s", I18n::Tr("components_inner_unresolved"));
                    continue;
                }

                const int rarity = row.Mods.Rarity;
                ImVec4 colour =
                    rarity == 1 ? ImVec4(0.55f, 0.65f, 1.00f, 1.0f)  // magic
                  : rarity == 2 ? ImVec4(1.00f, 0.95f, 0.45f, 1.0f)  // rare
                  : rarity == 3 ? ImVec4(1.00f, 0.60f, 0.20f, 1.0f)  // unique
                  :               ImVec4(0.95f, 0.95f, 0.95f, 1.0f); // normal
                ImGui::PushStyleColor(ImGuiCol_Text, colour);
                // A unique shows "Unique Name Base Type", any other item its base type; the end of the metadata path when
                // the game has not loaded the names yet.
                if (!row.UniqueName.empty()) {
                    ImGui::Text("%s %s", row.UniqueName.c_str(), row.BaseTypeName.c_str());
                } else if (!row.BaseTypeName.empty()) {
                    ImGui::TextUnformatted(row.BaseTypeName.c_str());
                } else {
                    ImGui::TextUnformatted(LastPathParts(row.Inner->Path).c_str());
                }
                ImGui::PopStyleColor();
                // A field dump: English, as in code.
                ImGui::TextDisabled(
                    "    id=%u  iLvl=%d  rarity=%d  ident=%s  corr=%s  +%zu/%zuM",
                    row.Id, row.Mods.ItemLevel, rarity,
                    row.Mods.IsIdentified ? "y" : "n",
                    row.Mods.IsCorrupted  ? "y" : "n",
                    row.Mods.ImplicitMods.size(), row.Mods.ExplicitMods.size());
            }
            const int more = ground.Total - static_cast<int>(ground.Rows.size());
            if (more > 0)
                ImGui::TextDisabled("%s", I18n::TrF("components_more_items", { { "count", Num("%d", more) } }).c_str());
        }
    }

    if (ImGui::CollapsingHeader(I18n::TrId("components_ground_effects"))) {
        // VisibleServerGroundEffect entities all share one metadata path: TypeId tells the variants apart
        // (ShockedGround, IgnitedGround, CausticCloud, ChilledGround, ...). ReadGroundEffect takes the ENTITY
        // address, not a component's: the host finds the "GroundEffect" component itself, and Entity::Components has
        // no entry for it. Radius is in world units (0: this variant sets none); to draw the area, project a ring
        // with ctx->Render.WorldToScreen.
        int shown = 0;
        for (const auto& entity : entities) {
            if (entity.Path.find(L"VisibleServerGroundEffect") == std::wstring::npos)
                continue;

            auto ge = ctx->Components.ReadGroundEffect(entity.Address);
            if (!ge.Valid) continue;

            Show(I18n::TrF("components_ground_effect", {
                { "id", Num("%u", entity.Id) },
                { "type", ge.TypeId.empty() ? std::string_view(I18n::Tr("components_type_unknown")) : std::string_view(ge.TypeId) } }));
            ImGui::SameLine();
            Show(I18n::TrF("components_ground_effect_radius", { { "radius", Num("%.0f", ge.Radius) } }));
            if (!ge.BuffVisual1.empty() || !ge.AoFile.empty() || !ge.EndEffect.empty()) {
                ImGui::TextDisabled("    visual=%s  ao=%s  end=%s",
                    ge.BuffVisual1.empty() ? "-" : ge.BuffVisual1.c_str(),
                    ge.AoFile.empty()      ? "-" : ge.AoFile.c_str(),
                    ge.EndEffect.empty()   ? "-" : ge.EndEffect.c_str());
            }

            if (++shown >= 20) {
                ImGui::TextDisabled("%s", I18n::Tr("components_more_ground_effects"));
                break;
            }
        }
        if (shown == 0)
            ImGui::TextDisabled("%s", I18n::Tr("components_no_ground_effects"));
    }

    if (ImGui::CollapsingHeader(I18n::TrId("components_ui_navigation"))) {
        uintptr_t gameUi = ctx->Ui.GetGameUiRoot();
        if (gameUi != 0) {
            auto children = ctx->Ui.GetChildren(gameUi);
            Show(I18n::TrF("components_ui_root_children",
                           { { "count", Num("%d", static_cast<int>(children.size())) } }));

            int limit = (static_cast<int>(children.size()) < 10) ? static_cast<int>(children.size()) : 10;
            for (int i = 0; i < limit; i++) {
                auto elem = ctx->Ui.Read(children[i]);
                if (!elem.Valid) continue;
                std::string sid = ctx->Ui.GetStringId(children[i]);

                // A field dump, as in code.
                ImGui::Text("  [%d] Type=0x%04X Visible=%s StringId=\"%s\"",
                    i, elem.ElementType,
                    elem.IsVisible ? "yes" : "no",
                    sid.c_str());
            }
            if (static_cast<int>(children.size()) > 10) {
                ImGui::Indent();   // under the list: the indent is code, never spaces in the value
                ImGui::TextDisabled("%s", I18n::TrF("components_more_children",
                    { { "count", Num("%d", static_cast<int>(children.size()) - 10) } }).c_str());
                ImGui::Unindent();
            }
        } else {
            ImGui::TextDisabled("%s", I18n::Tr("components_ui_root_missing"));
        }
    }

    if (ImGui::CollapsingHeader(I18n::TrId("components_all_readers"))) {
        const auto& player = snapshot.Player;

        auto reportComponent = [&ctx](const char* name, uintptr_t addr,
                                        bool (*tryRead)(const PluginSDK::Context*,
                                                         uintptr_t)) {
            if (addr == 0) {
                Examples::StatusBadge(Examples::StatusLevel::Warn,
                    I18n::TrF("components_reader_unset", { { "component", name } }).c_str());
                return;
            }
            if (tryRead(ctx, addr))
                Examples::StatusBadge(Examples::StatusLevel::Ok,
                    I18n::TrF("components_reader_valid", { { "component", name } }).c_str());
            else
                Examples::StatusBadge(Examples::StatusLevel::Fail,
                    I18n::TrF("components_reader_invalid", { { "component", name } }).c_str());
        };

        reportComponent("Life",        player.Components.Life,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadLife(a).Valid; });
        reportComponent("Render",      player.Components.Render,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadRender(a).Valid; });
        reportComponent("Positioned",  player.Components.Positioned,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadPositioned(a).Valid; });
        reportComponent("Targetable",  player.Components.Targetable,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadTargetable(a).Valid; });
        reportComponent("Chest",       player.Components.Chest,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadChest(a).Valid; });
        reportComponent("Shrine",      player.Components.Shrine,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadShrine(a).Valid; });
        reportComponent("Stack",       player.Components.Stack,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadStack(a).Valid; });
        reportComponent("Charges",     player.Components.Charges,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadCharges(a).Valid; });
        reportComponent("Player",      player.Components.Player,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadPlayer(a).Valid; });
        reportComponent("Animated",    player.Components.Animated,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadAnimated(a).Valid; });
        reportComponent("Transitionable", player.Components.Transitionable,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadTransitionable(a).Valid; });
        reportComponent("TriggerableBlockage", player.Components.TriggerableBlockage,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadTriggerableBlockage(a).Valid; });
        reportComponent("MinimapIcon", player.Components.MinimapIcon,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadMinimapIcon(a).Valid; });
        reportComponent("StateMachine", player.Components.StateMachine,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadStateMachine(a).Valid; });
        reportComponent("Base",        player.Components.Base,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadBase(a).Valid; });
        reportComponent("Mods",        player.Components.Mods,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadMods(a).Valid; });
        reportComponent("Stats",       player.Components.Stats,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadStats(a).Valid; });
        reportComponent("Buffs",       player.Components.Buffs,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadBuffs(a).Valid; });
        reportComponent("Actor",       player.Components.Actor,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadActor(a).Valid; });
        reportComponent("Npc",         player.Components.Npc,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadNpc(a).Valid; });
        reportComponent("DiesAfterTime", player.Components.DiesAfterTime,
            [](const PluginSDK::Context* c, uintptr_t a){ return c->Components.ReadDiesAfterTime(a).Valid; });
    }

    if (ImGui::CollapsingHeader(I18n::TrId("components_enumerators"))) {
        const auto& player = snapshot.Player;

        if (player.Components.HasBuffs()) {
            auto buffs = ctx->Components.EnumerateBuffs(player.Components.Buffs);
            Show(I18n::TrF("components_enum_buffs", { { "count", Num("%zu", buffs.size()) } }));
            Examples::StatusBadge(Examples::StatusLevel::Ok,
                I18n::TrF("components_enum_returned", { { "function", "EnumerateBuffs" } }).c_str());
        } else {
            Examples::StatusBadge(Examples::StatusLevel::Warn,
                I18n::TrF("components_address_zero", { { "component", "Buffs" } }).c_str());
        }

        if (player.Components.HasActor()) {
            auto skills = ctx->Components.EnumerateActiveSkills(player.Components.Actor);
            Show(I18n::TrF("components_enum_skills", { { "count", Num("%zu", skills.size()) } }));
            Examples::StatusBadge(Examples::StatusLevel::Ok,
                I18n::TrF("components_enum_returned", { { "function", "EnumerateActiveSkills" } }).c_str());
        } else {
            Examples::StatusBadge(Examples::StatusLevel::Warn,
                I18n::TrF("components_address_zero", { { "component", "Actor" } }).c_str());
        }

        if (player.Components.HasStats()) {
            auto stats = ctx->Components.EnumerateStats(player.Components.Stats);
            Show(I18n::TrF("components_enum_stats", { { "count", Num("%zu", stats.size()) } }));
            Examples::StatusBadge(Examples::StatusLevel::Ok,
                I18n::TrF("components_enum_returned", { { "function", "EnumerateStats" } }).c_str());
        } else {
            Examples::StatusBadge(Examples::StatusLevel::Warn,
                I18n::TrF("components_address_zero", { { "component", "Stats" } }).c_str());
        }

        // Item mods need an item entity: the "Items on Ground" header above reads them.
        ImGui::TextDisabled("%s", I18n::Tr("components_enum_item_mods"));

        // Monster mods live on monster entities (ObjectMagicProperties, OMP), not on the player: the "Monster Mods"
        // node of the Entities tab reads them with ctx->Components.EnumerateMonsterMods(OMP).
        ImGui::TextDisabled("%s", I18n::Tr("components_enum_monster_mods"));
    }

    if (ImGui::CollapsingHeader(I18n::TrId("components_helpers"))) {
        const auto& player = snapshot.Player;
        if (player.Components.HasLife()) {
            Show(I18n::TrF("components_player_alive",
                           { { "value", YesNo(ctx->Components.IsAlive(player.Components.Life)) } }));
            Show(I18n::TrF("components_hp_percent",
                           { { "percent", Num("%.1f", ctx->Components.GetHealthPercent(player.Components.Life)) } }));
            Show(I18n::TrF("components_es_percent",
                           { { "percent", Num("%.1f", ctx->Components.GetEsPercent(player.Components.Life)) } }));
            Show(I18n::TrF("components_mp_percent",
                           { { "percent", Num("%.1f", ctx->Components.GetManaPercent(player.Components.Life)) } }));
        } else {
            ImGui::TextDisabled("%s", I18n::Tr("components_no_player_life"));
        }
        if (player.Components.HasPlayer()) {
            Show(I18n::TrF("components_player_name",
                           { { "name", ctx->Components.GetPlayerName(player.Components.Player) } }));
        }
        if (player.Components.HasRender()) {
            float wx, wy, wz;
            if (ctx->Components.GetWorldPosition(player.Components.Render, wx, wy, wz)) {
                Show(I18n::TrF("components_position", { { "x", Num("%.1f", wx) },
                                                        { "y", Num("%.1f", wy) },
                                                        { "z", Num("%.1f", wz) } }));
            }
        }
        if (player.Components.HasChest()) {
            Show(I18n::TrF("components_chest_opened",
                           { { "value", YesNo(ctx->Components.IsChestOpened(player.Components.Chest)) } }));
        }

        // The item helpers need an item: the first one on the ground. Mods and Stack are components of the item inside
        // the container (GroundItems).
        ground.Refresh(ctx, list);
        for (const GroundItems::Row& row : ground.Rows) {
            if (!row.Inner || !row.Inner->Components.HasMods()) continue;
            const PluginSDK::ComponentAddresses& item = row.Inner->Components;
            ImGui::Separator();
            Show(I18n::TrF("components_item_helpers", { { "id", Num("%u", row.Id) } }));
            ImGui::Indent();
            Show(I18n::TrF("components_item_rarity",
                           { { "rarity", Num("%d", ctx->Components.GetItemRarity(item.Mods)) } }));
            ImGui::SameLine(0.0f, ImGui::GetFontSize());
            Show(I18n::TrF("components_item_identified",
                           { { "identified", YesNo(ctx->Components.IsItemIdentified(item.Mods)) } }));
            ImGui::Unindent();
            Examples::StatusBadge(Examples::StatusLevel::Ok,
                "GetItemRarity + IsItemIdentified");
            if (item.HasStack()) {
                ImGui::Indent();
                Show(I18n::TrF("components_item_stack",
                               { { "count", Num("%d", ctx->Components.GetStackCount(item.Stack)) } }));
                ImGui::Unindent();
                Examples::StatusBadge(Examples::StatusLevel::Ok, "GetStackCount");
            }
            break;  // the first one is enough
        }
    }
}

} // namespace Examples
