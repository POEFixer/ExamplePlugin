#pragma once
// Two reads of the game that are there only while asked for (POEFixer 438 and later):
//   GameTooltipCard: what the game's own tooltip belongs to, read once per frame (ctx->Ui.ReadGameTooltip).
//   CharacterCard:   the character's class and passives, read twice a second (ctx->Game.ReadCharacterBuild).

#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include "../../../POEFixer/imgui/imgui.h"
#include "Text.h"
#include <chrono>
#include <iterator>
#include <string>

namespace Examples {

class GameTooltipCard {
public:
    void Draw(const PluginSDK::Context* ctx) {
        if (!ctx || !ImGui::CollapsingHeader(I18n::TrId("tooltip_title"), ImGuiTreeNodeFlags_DefaultOpen)) return;
        if (!ctx->Ui.HasGameTooltip()) {
            ImGui::TextDisabled("%s", I18n::Tr("character_needs_438"));
            return;
        }
        // Everything here is of this frame: the item may be gone in the next one, and the box moves.
        const PluginSDK::UiService::GameTooltip tooltip = ctx->Ui.ReadGameTooltip();
        if (!tooltip.Shown) {
            ImGui::TextDisabled("%s", tooltip.Status == 0 ? I18n::Tr("tooltip_none") : I18n::Tr("character_unreadable"));
            return;
        }
        switch (tooltip.Kind) {
        case PluginSDK::TooltipKind::Item: {
            std::string name = ctx->Inventory.ReadItemUniqueName(tooltip.ItemEntity);
            if (name.empty()) name = ctx->Inventory.ReadItemBaseTypeName(tooltip.ItemEntity);
            Show(I18n::TrF("tooltip_item", { { "name", name } }));
            break;
        }
        case PluginSDK::TooltipKind::Passive:
            Show(I18n::TrF("tooltip_passive", { { "name", tooltip.PassiveName }, { "id", Num("%d", tooltip.PassiveId) } }));
            break;
        case PluginSDK::TooltipKind::Other:
            Show(I18n::TrF("tooltip_other", { { "name", ctx->Ui.GetControlName(tooltip.Element) } }));
            break;
        }
        // Not known on an element's very first hover, and in the first frames of a hover still the box of the one before.
        if (tooltip.Rect.ok)
            Show(I18n::TrF("tooltip_box", { { "x", Num("%.0f", tooltip.Rect.x) }, { "y", Num("%.0f", tooltip.Rect.y) },
                                            { "width", Num("%.0f", tooltip.Rect.w) }, { "height", Num("%.0f", tooltip.Rect.h) } }));
        else
            ImGui::TextDisabled("%s", I18n::Tr("tooltip_no_box"));
        m_rect = tooltip.Rect;
    }

    // A frame around the tooltip this frame's Draw() found, then forgets it. Call it after the window ended, as PluginUiExplorer::DrawHighlights().
    void DrawFrame() {
        if (m_rect.ok)
            ImGui::GetForegroundDrawList()->AddRect(ImVec2(m_rect.x, m_rect.y), ImVec2(m_rect.x + m_rect.w, m_rect.y + m_rect.h),
                                                    IM_COL32(80, 220, 255, 255), 0.0f, 2.0f, ImDrawFlags_StrokeCenter);
        m_rect = {};
    }

private:
    PluginSDK::UiService::ScreenRect m_rect;
};

class CharacterCard {
public:
    void Draw(const PluginSDK::Context* ctx) {
        if (!ctx || !ImGui::CollapsingHeader(I18n::TrId("character_title"), ImGuiTreeNodeFlags_DefaultOpen)) return;
        if (!ctx->Game.HasCharacterBuild()) {
            ImGui::TextDisabled("%s", I18n::Tr("character_needs_438"));
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        if (!m_read || now - m_readAt >= std::chrono::milliseconds(500)) {
            // A reading that fails (an area being loaded, a passive just being taken) keeps nothing of the last one.
            m_build = ctx->Game.ReadCharacterBuild();
            m_read = true;
            m_readAt = now;
        }
        if (m_build.Status < 0) {
            ImGui::TextDisabled("%s", I18n::Tr("character_unreadable"));
            return;
        }
        // Characters.dat's names, the game's own.
        static constexpr const char* kClasses[] = { "Marauder", "Witch", "Ranger", "Duelist", "Shadow", "Templar",
                                                    "Warrior", "Sorceress", "Huntress", "Mercenary", "Monk", "Druid" };
        const bool known = m_build.ClassId >= 0 && m_build.ClassId < static_cast<int>(std::size(kClasses));
        Show(I18n::TrF("character_class", { { "class", known ? kClasses[m_build.ClassId] : Num("%d", m_build.ClassId) },
                                            { "ascendancy", Num("%d", m_build.AscendancyId) }, { "level", Num("%d", m_build.Level) } }));
        int weaponSets = 0, granted = 0, sockets = 0;
        for (const PluginSDK::CharacterPassive& passive : m_build.Passives) {
            weaponSets += passive.WeaponSet != 0 ? 1 : 0;
            granted    += passive.IsGranted ? 1 : 0;
            sockets    += passive.IsJewelSocket ? 1 : 0;
        }
        Show(I18n::TrF("character_passives", { { "count", Num("%d", static_cast<int>(m_build.Passives.size())) }, { "sets", Num("%d", weaponSets) },
                                               { "granted", Num("%d", granted) }, { "sockets", Num("%d", sockets) } }));
    }

private:
    PluginSDK::CharacterBuild m_build;
    bool m_read = false;
    std::chrono::steady_clock::time_point m_readAt{};
};

} // namespace Examples
