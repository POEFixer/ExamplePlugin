#pragma once
// The Inventory service: scan, enumerate, read an item's mods and stats. InventoryTab shows when to read: Scan()
// only asks the host for a reading, and GetAll() copies every inventory with all its items, so neither runs on
// every frame.

#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include "../../../POEFixer/imgui/imgui.h"
#include "Text.h"
#include <chrono>
#include <cmath>
#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

namespace Examples {

// What the tab keeps between frames: the last reading of every inventory.
struct InventoryTab {
    std::vector<PluginSDK::Inventory> Inventories;
    // item address -> rarity. A listed item carries no rarity (nor item level, identified, corrupted:
    // InventoryItem's fields are 0 there): it is read per item, once per reading of the inventories.
    std::unordered_map<uintptr_t, int> Rarities;

    // Asks for a reading every 2 s and takes it one frame and at least 60 ms later: the host's worker
    // makes it, and a GetAll() in the same call would return the one before.
    void Refresh(const PluginSDK::Context* ctx, uint64_t areaChangeCounter) {
        const auto now = std::chrono::steady_clock::now();
        if (areaChangeCounter != m_area) {   // item addresses of the area left behind
            m_area = areaChangeCounter;
            Inventories.clear();
            Rarities.clear();
            m_scanned = m_pending = false;
        }
        if (!m_scanned || now - m_scannedAt > std::chrono::milliseconds(2000)) {
            ctx->Inventory.ScanEquipment();   // every inventory; Scan(-1) alone leaves worn gear unread
            m_scannedAt = now;
            m_scanned = m_pending = true;
        } else if (m_pending && now - m_scannedAt >= std::chrono::milliseconds(60)) {
            Inventories = ctx->Inventory.GetAll();
            Rarities.clear();
            m_pending = false;
        }
        m_rarityReads = 0;
    }

    // The item's rarity, read from the game at most 64 times a frame; -1 while it is not read yet.
    int Rarity(const PluginSDK::Context* ctx, uintptr_t item) {
        if (const auto it = Rarities.find(item); it != Rarities.end()) return it->second;
        if (m_rarityReads >= 64) return -1;
        ++m_rarityReads;
        return Rarities.emplace(item, ctx->Inventory.ReadItemRarity(item)).first->second;
    }

private:
    uint64_t m_area = 0;
    bool m_scanned = false;
    bool m_pending = false;   // a reading was asked for and not taken yet
    std::chrono::steady_clock::time_point m_scannedAt{};
    int m_rarityReads = 0;    // in this frame
};

inline void DrawInventoryPanel(
    const PluginSDK::Context* ctx,
    const PluginSDK::Snapshot& snapshot,
    InventoryTab& tab) {

    if (!ctx) return;
    tab.Refresh(ctx, snapshot.AreaChangeCounter);
    const std::vector<PluginSDK::Inventory>& inventories = tab.Inventories;

    Show(I18n::TrF("inventory_count", { { "count", Num("%d", static_cast<int>(inventories.size())) } }));

    if (inventories.empty()) {
        ImGui::TextDisabled("%s", I18n::Tr("inventory_none"));
        return;
    }

    static int selectedIdx = 0;
    int invCount = static_cast<int>(inventories.size());
    if (selectedIdx >= invCount) selectedIdx = 0;

    // The entries are "[id] <the host's inventory name>" (an identifier, not translated).
    char previewLabel[64];
    {
        const auto& inv = inventories[selectedIdx];
        const char* name = ctx->Inventory.GetName(inv.InventoryId);
        snprintf(previewLabel, sizeof(previewLabel), "[%d] %s",
                 inv.InventoryId, name ? name : "");
    }

    if (ImGui::BeginCombo(I18n::TrId("inventory_inspect"), previewLabel)) {
        for (int ci = 0; ci < invCount; ci++) {
            const auto& inv = inventories[ci];
            const char* name = ctx->Inventory.GetName(inv.InventoryId);
            char itemLabel[64];
            snprintf(itemLabel, sizeof(itemLabel), "[%d] %s",
                     inv.InventoryId, name ? name : "");
            bool isSelected = (ci == selectedIdx);
            if (ImGui::Selectable(itemLabel, isSelected))
                selectedIdx = ci;
            if (isSelected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    const auto& inv = inventories[selectedIdx];

    // One "label | value" row; the label is a translated text or an SDK field name.
    auto labelCell = [](const char* label) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::TextUnformatted(label);
        ImGui::TableNextColumn();
    };

    if (ImGui::BeginTable("InvDetail", 2,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        // Width 0: the label column fits its widest translated label (see SetupNameValueColumns).
        ImGui::TableSetupColumn(I18n::TrId("common_name"), ImGuiTableColumnFlags_WidthFixed, 0.0f);
        ImGui::TableSetupColumn(I18n::TrId("common_value"), ImGuiTableColumnFlags_WidthStretch);

        labelCell(I18n::Tr("common_address"));
        char ab[20]; snprintf(ab, sizeof(ab), "0x%llX",
                              static_cast<unsigned long long>(inv.Address));
        ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.6f, 1.0f), "%s", ab);
        if (ImGui::IsItemHovered() && ImGui::IsItemClicked()) ImGui::SetClipboardText(ab);

        labelCell(I18n::Tr("inventory_boxes_x")); ImGui::Text("%d", inv.TotalBoxesX);
        labelCell(I18n::Tr("inventory_boxes_y")); ImGui::Text("%d", inv.TotalBoxesY);
        labelCell("ServerRequestCounter");        ImGui::Text("%d", inv.ServerRequestCounter);
        labelCell(I18n::Tr("inventory_items"));   ImGui::Text("%d", static_cast<int>(inv.Items.size()));

        labelCell(I18n::Tr("inventory_grid_valid"));
        ImGui::TextColored(inv.Grid.Valid ? ImVec4(0.3f,1,0.3f,1) : ImVec4(1,0.3f,0.3f,1),
                           "%s", TrueFalse(inv.Grid.Valid));

        if (inv.Grid.Valid) {
            labelCell(I18n::Tr("inventory_grid_screen"));
            ImGui::Text("%.1f, %.1f", inv.Grid.GridScreenX, inv.Grid.GridScreenY);

            labelCell(I18n::Tr("inventory_cell_size")); ImGui::Text("%.2f", inv.Grid.CellSize);
        }
        ImGui::EndTable();
    }

    if (inv.TotalBoxesX > 0 && inv.TotalBoxesY > 0 && ImGui::TreeNode(I18n::TrId("inventory_slots"))) {
        // TotalBoxesX / Y come from live game memory and can be garbage during an area change (billions a side). Never
        // size an allocation by such a number unbounded: std::vector would throw std::bad_alloc in the middle of an
        // ImGui window, and the host, which catches it, cannot restore the shared ImGui context and crashes a frame
        // later. Real special stash tabs reach about 250 a side and 1,300 slots, hence the wide bound (the host's
        // own).
        const long long exTotalSlots =
            static_cast<long long>(inv.TotalBoxesX) * inv.TotalBoxesY;
        if (inv.TotalBoxesX <= 1024 && inv.TotalBoxesY <= 1024 && exTotalSlots <= 65536) {
            std::vector<uint8_t> occupied(
                static_cast<size_t>(inv.TotalBoxesX) * inv.TotalBoxesY, 0);
            // The same care with an item's cells: hosts before desktop 426 publish them as they
            // stand in memory, so loop over the part inside the grid, never over Width and Height.
            for (const auto& it : inv.Items) {
                const long long x0 = it.SlotX > 0 ? it.SlotX : 0;
                const long long y0 = it.SlotY > 0 ? it.SlotY : 0;
                const long long xEnd = static_cast<long long>(it.SlotX) + it.Width;
                const long long yEnd = static_cast<long long>(it.SlotY) + it.Height;
                for (long long gy = y0; gy < yEnd && gy < inv.TotalBoxesY; ++gy)
                    for (long long gx = x0; gx < xEnd && gx < inv.TotalBoxesX; ++gx)
                        occupied[static_cast<size_t>(gy) * inv.TotalBoxesX + static_cast<size_t>(gx)] = 1;
            }

            float cellSize = 18.0f;
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            ImVec2 origin = ImGui::GetCursorScreenPos();
            for (int y = 0; y < inv.TotalBoxesY; y++) {
                for (int x = 0; x < inv.TotalBoxesX; x++) {
                    int idx = y * inv.TotalBoxesX + x;
                    bool occ = (idx < static_cast<int>(occupied.size()))
                        && occupied[static_cast<size_t>(idx)];
                    ImVec2 p0(origin.x + x * cellSize, origin.y + y * cellSize);
                    ImVec2 p1(p0.x + cellSize - 1, p0.y + cellSize - 1);
                    ImU32 col = occ
                        ? IM_COL32(80, 200, 80, 255)
                        : IM_COL32(60, 60, 60, 255);
                    drawList->AddRectFilled(p0, p1, col);
                    drawList->AddRect(p0, p1, IM_COL32(100, 100, 100, 255));
                }
            }
            ImGui::Dummy(ImVec2(inv.TotalBoxesX * cellSize, inv.TotalBoxesY * cellSize));
        } else {
            ImGui::TextColored(ImVec4(1, 0.5f, 0.3f, 1), "%s",
                I18n::TrF("inventory_invalid_grid", { { "width", Num("%d", inv.TotalBoxesX) },
                                                      { "height", Num("%d", inv.TotalBoxesY) } }).c_str());
        }
        ImGui::TreePop();
    }

    if (!inv.Items.empty() && ImGui::TreeNode(I18n::TrId("inventory_items"))) {
        ImVec4 rarityColors[] = {
            ImVec4(0.8f, 0.8f, 0.8f, 1.0f),
            ImVec4(0.5f, 0.5f, 1.0f, 1.0f),
            ImVec4(1.0f, 1.0f, 0.3f, 1.0f),
            ImVec4(0.8f, 0.5f, 0.2f, 1.0f),
        };
        // Built each frame (not static): the language can change between frames.
        const char* rarityNames[] = { I18n::Tr("rarity_normal"), I18n::Tr("rarity_magic"),
                                      I18n::Tr("rarity_rare"), I18n::Tr("rarity_unique") };

        // treeLabel: I18n::TrId(...). Mod names and stat lines are the game's own text.
        auto renderMods = [ctx](const char* treeLabel, const std::vector<PluginSDK::Mod>& mods) {
            if (mods.empty()) return;
            if (ImGui::TreeNode(treeLabel)) {
                for (const auto& mod : mods) {
                    // The affix type and the affix name, in front of the raw stat line.
                    const char* genTag = (mod.GenerationType == 1) ? I18n::Tr("mods_tag_prefix")
                                       : (mod.GenerationType == 2) ? I18n::Tr("mods_tag_suffix")
                                       : (mod.GenerationType == 3) ? I18n::Tr("mods_tag_implicit") : "";
                    if (genTag[0]) {
                        ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "%s ", genTag);
                        ImGui::SameLine(0, 0);
                    }
                    if (!mod.AffixName.empty()) {
                        ImGui::TextColored(ImVec4(0.8f, 0.6f, 0.9f, 1.0f), "%s ", mod.AffixName.c_str());
                        ImGui::SameLine(0, 0);
                    }
                    bool hasV0 = !std::isnan(mod.Value0);
                    bool hasV1 = !std::isnan(mod.Value1);
                    if (ctx->Inventory.HasAllModValues()) {   // POEFixer 438 and later: up to eight values
                        std::string values;
                        for (const int32_t value : mod.Values)
                            values += (values.empty() ? ": " : ", ") + std::to_string(value);
                        ImGui::Text("%s%s", mod.Name.c_str(), values.c_str());
                    }
                    else if (hasV0 && hasV1)
                        ImGui::Text("%s: %.0f - %.0f", mod.Name.c_str(), mod.Value0, mod.Value1);
                    else if (hasV0)
                        ImGui::Text("%s: %.0f", mod.Name.c_str(), mod.Value0);
                    else
                        ImGui::Text("%s", mod.Name.c_str());
                    if (ImGui::IsItemHovered() && ImGui::IsItemClicked())
                        ImGui::SetClipboardText(mod.Name.c_str());
                    // The value of each further stat (the first one is the line above).
                    for (size_t k = 1; k < mod.StatKeys.size() && k < mod.Values.size(); ++k)
                        ImGui::TextDisabled("    %s: %d", mod.StatKeys[k].c_str(), mod.Values[k]);
                    // The line as the game words it, "" when it has none.
                    float v0 = std::isnan(mod.Value0) ? 0.0f : mod.Value0;
                    float v1 = std::isnan(mod.Value1) ? 0.0f : mod.Value1;
                    std::string ig = ctx->Inventory.FormatStat(mod.StatKey, v0, v1);
                    if (!ig.empty())
                        ImGui::TextColored(ImVec4(0.55f, 0.65f, 1.0f, 1.0f), "    %s", ig.c_str());
                }
                ImGui::TreePop();
            }
        };

        for (size_t i = 0; i < inv.Items.size(); i++) {
            const auto& item = inv.Items[i];
            const int ri = std::clamp(tab.Rarity(ctx, item.Address), 0, 3);

            std::string label = !item.UniqueName.empty()
                ? item.UniqueName
                : (!item.BaseTypeName.empty() ? item.BaseTypeName : item.Path);

            char itemNodeLabel[256];
            snprintf(itemNodeLabel, sizeof(itemNodeLabel), "%s##item%zu", label.c_str(), i);
            ImGui::PushStyleColor(ImGuiCol_Text, rarityColors[ri]);
            bool open = ImGui::TreeNode(itemNodeLabel);
            ImGui::PopStyleColor();

            if (open) {
                const PluginSDK::ItemMods mods = ctx->Inventory.ReadItemMods(item.Address);
                const PluginSDK::ItemDetails details = ctx->Inventory.ReadItemDetails(item.Address);
                if (ImGui::BeginTable("ItemT", 2,
                    ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn(I18n::TrId("common_name"), ImGuiTableColumnFlags_WidthFixed, 0.0f);
                    ImGui::TableSetupColumn(I18n::TrId("common_value"), ImGuiTableColumnFlags_WidthStretch);

                    labelCell(I18n::Tr("common_address"));
                    char ab3[20]; snprintf(ab3, sizeof(ab3), "0x%llX",
                                           static_cast<unsigned long long>(item.Address));
                    ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.6f, 1.0f), "%s", ab3);

                    labelCell(I18n::Tr("inventory_slot"));
                    ImGui::Text("(%d, %d) %dx%d", item.SlotX, item.SlotY, item.Width, item.Height);

                    if (mods.Valid) {   // the item itself: its listing carries 0 for these
                        labelCell(I18n::Tr("common_rarity"));
                        ImGui::Text("%s", rarityNames[std::clamp(mods.Rarity, 0, 3)]);
                        labelCell("ItemLevel");    ImGui::Text("%d", mods.ItemLevel);
                        labelCell("IsIdentified"); ImGui::Text("%s", TrueFalse(mods.IsIdentified));
                        labelCell("IsCorrupted");  ImGui::Text("%s", TrueFalse(mods.IsCorrupted));
                    }
                    // Quality and sockets (POEFixer 438 and later). An amulet, a ring or a belt states no quality: that
                    // is unknown, not 0 %.
                    if (details.Supported) {
                        labelCell(I18n::Tr("inventory_quality"));
                        if (details.HasQuality) ImGui::Text("%d%%", details.Quality);
                        else                    ImGui::TextDisabled("%s", I18n::Tr("common_unknown"));
                        labelCell(I18n::Tr("inventory_sockets"));
                        if (details.Status != 1) ImGui::TextDisabled("%s", I18n::Tr("common_unknown"));
                        else ImGui::Text("%d / %d", static_cast<int>(details.Socketed.size()), details.SocketCount);
                        for (const PluginSDK::SocketedItem& socketed : details.Socketed) {
                            labelCell(("    #" + std::to_string(socketed.Socket + 1)).c_str());
                            ImGui::TextUnformatted(socketed.Name.empty() ? socketed.Path.c_str() : socketed.Name.c_str());
                        }
                    }
                    labelCell(I18n::Tr("inventory_stack")); ImGui::Text("%d", item.StackCount);
                    labelCell(I18n::Tr("common_path"));     ImGui::TextWrapped("%s", item.Path.c_str());

                    ImGui::EndTable();
                }

                if (mods.Valid) {
                    renderMods(I18n::TrId("mods_implicit_mods"), mods.ImplicitMods);
                    renderMods(I18n::TrId("mods_explicit_mods"), mods.ExplicitMods);
                    renderMods(I18n::TrId("mods_enchant_mods"), mods.EnchantMods);
                    renderMods(I18n::TrId("mods_hellscape_mods"), mods.HellscapeMods);
                    renderMods(I18n::TrId("mods_crucible_mods"), mods.CrucibleMods);
                    int total = static_cast<int>(
                        mods.ImplicitMods.size() + mods.ExplicitMods.size() +
                        mods.EnchantMods.size() + mods.HellscapeMods.size() +
                        mods.CrucibleMods.size());
                    if (total == 0)
                        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "%s", I18n::Tr("common_no_mods"));
                } else {
                    ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "%s", I18n::Tr("common_mods_unavailable"));
                }

                // Item base defensive stats. The Energy Shield is the one the game shows:
                // round((base + local_energy_shield) * (1 + local_energy_shield_+% / 100)).
                PluginSDK::ItemBaseStats bs = ctx->Inventory.ReadItemBaseStats(item.Address);
                auto agg = ctx->Inventory.ReadItemAggregatedStats(item.Address);
                int flatES = 0, pctES = 0;
                for (const auto& kv : agg) {
                    if (kv.first == 131) flatES = kv.second;
                    else if (kv.first == 132) pctES = kv.second;
                }
                int es = (bs.EnergyShield > 0)
                    ? static_cast<int>(std::lround((bs.EnergyShield + flatES) * (1.0 + pctES / 100.0)))
                    : 0;
                if (bs.Valid && (es || bs.Ward || bs.Armour || bs.Evasion)
                    && ImGui::TreeNode(I18n::TrId("inventory_base_stats"))) {
                    if (es)         Show(I18n::TrF("inventory_energy_shield", { { "value", Num("%d", es) } }));
                    if (bs.Ward)    Show(I18n::TrF("inventory_ward", { { "value", Num("%d", bs.Ward) } }));
                    if (bs.Armour)  Show(I18n::TrF("inventory_armour", { { "value", Num("%d", bs.Armour) } }));
                    if (bs.Evasion) Show(I18n::TrF("inventory_evasion", { { "value", Num("%d", bs.Evasion) } }));
                    ImGui::TreePop();
                }

                // Of the aggregated stats only the waystone's header properties, map_*_final_from_map. These runtime ids
                // (Stats.dat row + 1) move with game patches: re-derive them by Stats.dat Id.
                bool anyKnown = false;
                for (const auto& kv : agg)
                    if (kv.first >= 8103 && kv.first <= 8107) { anyKnown = true; break; }
                if (anyKnown && ImGui::TreeNode(I18n::TrId("inventory_aggregated_stats"))) {
                    for (const auto& kv : agg) {
                        const char* lbl = (kv.first == 8103) ? I18n::Tr("stat_item_rarity")
                                        : (kv.first == 8104) ? I18n::Tr("stat_pack_size")
                                        : (kv.first == 8105) ? I18n::Tr("stat_monster_rarity")
                                        : (kv.first == 8106) ? I18n::Tr("stat_monster_effectiveness")
                                        : (kv.first == 8107) ? I18n::Tr("stat_waystone_drop_chance") : nullptr;
                        if (lbl)
                            Show(I18n::TrF("inventory_stat_line", { { "stat", lbl },
                                                                    { "value", Num("%+d", kv.second) } }));
                    }
                    ImGui::TreePop();
                }

                ImGui::TreePop();
            }
        }
        ImGui::TreePop();
    }
}

} // namespace Examples
