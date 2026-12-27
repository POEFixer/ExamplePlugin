#pragma once
// ctx->Prices: the market prices the host loads on a background thread, from the source and league the user
// chose in Settings -> Prices, and refreshes while the program runs. Every plugin shares them: look prices
// up, never fetch them, and drop every price you kept when GetRevision() changes.
//
//   GetStatus()          trust prices only when .loaded; the category counts show how far the loading is
//   GetOrigin()          the league and the source of the prices (HasOrigin(), POEFixer 429+)
//   GetRates()           chaos per Divine Orb and per Exalted Orb
//   LookupPrice()        a tolerant match by the (English) name; chaos, divine, exalt and the price source's
//                        category. An exact name is cheap, a name without a price searches the whole database
//   LookupPriceByItem()  by the item itself, in every game language (CanLookupByItem())

#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include "../../../POEFixer/imgui/imgui.h"
#include "Text.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace Examples {

// The price categories that hold unique items. A price in one of them belongs to a unique: the same
// base also drops as a normal, magic or rare item, which must not take its unique's price.
inline bool IsUniqueCategory(const std::string& category) {
    static constexpr const char* kUnique[] = { "accessory", "armour", "flask", "jewel", "map", "weapon", "sanctum" };
    return std::any_of(std::begin(kUnique), std::end(kUnique), [&](const char* c) { return category == c; });
}

// The value of the backpack, taken once per click.
struct BackpackValue {
    static constexpr int kBackpack = 1;   // the inventory id of the backpack ("[1] ..." in the Inventories tab)

    bool Pending = false;   // a reading of the backpack was asked for
    bool Done = false;
    std::vector<std::pair<std::string, float>> Items;   // name -> chaos, the priced ones
    float TotalChaos = 0.f;

    // Scan() only asks the host's worker for a reading: GetItems() in the same call would return the
    // reading before it. So the click asks, and Update takes the reading when its stamp is a new one.
    void Start(const PluginSDK::Context* ctx) {
        *this = {};
        m_stampBefore = ctx->Inventory.ReadSnapshot(kBackpack).ScanStamp;
        ctx->Inventory.Scan(kBackpack);
        m_askedAt = std::chrono::steady_clock::now();
        Pending = true;
    }

    void Update(const PluginSDK::Context* ctx) {
        // The host's prices change while the program runs (a refresh, another league or source): what
        // was computed from older ones is dropped.
        if (Done && ctx->Prices.GetRevision() != m_priceRevision) *this = {};
        if (!Pending) return;
        const PluginSDK::InventorySnapshot bag = ctx->Inventory.ReadSnapshot(kBackpack);
        if (bag.Ready && bag.ScanStamp != m_stampBefore) {
            Price(ctx, bag.Value.Items);
        } else if (std::chrono::steady_clock::now() - m_askedAt > std::chrono::seconds(1)) {
            // No new reading: the host makes none for plugins while its own automation runs, and one
            // older than ReadSnapshot has no stamps. The last reading will do.
            Price(ctx, ctx->Inventory.GetItems(kBackpack));
        }
    }

private:
    void Price(const PluginSDK::Context* ctx, const std::vector<PluginSDK::InventoryItem>& items) {
        Pending = false;
        Done = true;
        m_priceRevision = ctx->Prices.GetRevision();
        for (const auto& item : items) {
            // The name the game shows, in the game's language. The price goes by the item's identity
            // instead, which works in every language; an older host prices by the (English) name.
            const std::string& name = !item.UniqueName.empty() ? item.UniqueName : item.BaseTypeName;
            const PluginSDK::PriceResult p = ctx->Prices.CanLookupByItem()
                ? ctx->Prices.LookupPriceByItem(item.Address) : ctx->Prices.LookupPrice(name);
            if (!p.found) continue;
            if (IsUniqueCategory(p.category) && ctx->Inventory.ReadItemRarity(item.Address) != 3) continue;
            const float chaos = p.chaos * static_cast<float>((std::max)(item.StackCount, 1));
            Items.emplace_back(name, chaos);
            TotalChaos += chaos;
        }
    }

    uint64_t m_stampBefore = 0;
    uint64_t m_priceRevision = 0;
    std::chrono::steady_clock::time_point m_askedAt{};
};

// Render one PriceResult inline: chaos | divine | exalt [category]. The currency
// abbreviations (c, div, ex) and the category are kept as the price source spells them.
inline void DrawPriceResultRow(const PluginSDK::PriceResult& p) {
    if (!p.found) {
        ImGui::TextColored(ImVec4(0.60f, 0.60f, 0.60f, 1), "%s", I18n::Tr("prices_not_found"));
        return;
    }
    ImGui::Text("%.1fc", p.chaos);
    ImGui::SameLine(); ImGui::TextDisabled("|");
    ImGui::SameLine(); ImGui::Text("%.2f div", p.divine);
    ImGui::SameLine(); ImGui::TextDisabled("|");
    ImGui::SameLine(); ImGui::Text("%.1f ex", p.exalt);
    if (!p.category.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.50f, 0.80f, 1.00f, 1), "[%s]", p.category.c_str());
    }
}

inline void DrawPricesPanel(const PluginSDK::Context* ctx) {
    if (!ctx) return;

    const ImVec4 cHead(0.40f, 0.80f, 1.00f, 1.0f);
    const ImVec4 cDim (0.55f, 0.55f, 0.55f, 1.0f);
    const ImVec4 cGood(0.30f, 0.90f, 0.30f, 1.0f);
    const ImVec4 cWarn(0.95f, 0.75f, 0.25f, 1.0f);

    PluginSDK::PriceStatus st = ctx->Prices.GetStatus();
    ImGui::TextColored(cHead, "%s", I18n::Tr("prices_status"));
    if (st.loaded) {
        ImGui::TextColored(cGood, "%s", I18n::Tr("prices_loaded"));
        ImGui::SameLine();
        Show(I18n::TrF("prices_item_count", { { "count", Num("%d", st.totalItems) } }));
    } else {
        ImGui::TextColored(cWarn, "%s", I18n::Tr("prices_loading"));
    }
    Show(I18n::TrF("prices_categories", { { "ok", Num("%d", st.catsOk) },
                                          { "pending", Num("%d", st.catsPending) },
                                          { "failed", Num("%d", st.catsFailed) } }));

    // The league and the source are names and stay as they are in every language.
    if (ctx->Prices.HasOrigin()) {
        const PluginSDK::PriceOrigin origin = ctx->Prices.GetOrigin();
        ImGui::Text("%s | %s", origin.league.empty() ? "-" : origin.league.c_str(), PluginSDK::PriceSourceName(origin.source));
    }

    PluginSDK::PriceRates rates = ctx->Prices.GetRates();
    // Two rates on one line: the separator and its gaps are code (SameLine), not part of a text.
    Show(I18n::TrF("prices_rate_divine", { { "divine", Num("%.0f", rates.divineInChaos) } }));
    ImGui::SameLine(0.0f, ImGui::GetFontSize());
    ImGui::TextDisabled("|");
    ImGui::SameLine(0.0f, ImGui::GetFontSize());
    Show(I18n::TrF("prices_rate_exalted", { { "exalted", Num("%.1f", rates.exaltedInChaos) } }));

    ImGui::Separator();

    // The query is a name as the price source knows it (English), so its default and the presets below stay English.
    ImGui::TextColored(cHead, "%s", I18n::Tr("prices_lookup_title"));
    static char query[128] = "Divine Orb";
    bool submitted = ImGui::InputText("##exPriceQuery", query, sizeof(query),
                                      ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    submitted |= ImGui::Button(I18n::TrId("prices_lookup"));
    ImGui::SameLine();
    ImGui::TextDisabled("%s", I18n::Tr("prices_lookup_hint"));

    static PluginSDK::PriceResult lastResult;
    static std::string            lastQuery;
    if (submitted && query[0]) {
        lastResult = ctx->Prices.LookupPrice(query);
        lastQuery  = query;
    }
    if (!lastQuery.empty()) {
        ImGui::Text("\"%s\":", lastQuery.c_str());
        ImGui::SameLine();
        DrawPriceResultRow(lastResult);
    }

    ImGui::Separator();

    ImGui::TextColored(cHead, "%s", I18n::Tr("prices_common_currency"));
    static const char* kPresets[] = {
        "Divine Orb", "Exalted Orb", "Chaos Orb",
        "Orb of Annulment", "Mirror of Kalandra", "Vaal Orb",
    };
    if (ImGui::BeginTable("##exPrices", 2,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn(I18n::TrId("prices_col_item"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(I18n::TrId("prices_col_price"));
        ImGui::TableHeadersRow();
        for (const char* name : kPresets) {
            PluginSDK::PriceResult p = ctx->Prices.LookupPrice(name);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(name);
            ImGui::TableSetColumnIndex(1); DrawPriceResultRow(p);
        }
        ImGui::EndTable();
    }

    ImGui::Separator();

    // Once per click, not on every frame (BackpackValue).
    ImGui::TextColored(cHead, "%s", I18n::Tr("prices_value_backpack"));
    static BackpackValue backpack;
    backpack.Update(ctx);
    ImGui::BeginDisabled(backpack.Pending);
    if (ImGui::Button(I18n::TrId("prices_scan_inventory"))) backpack.Start(ctx);
    ImGui::EndDisabled();
    if (backpack.Done) {
        ImGui::SameLine();
        float div = rates.divineInChaos > 0 ? backpack.TotalChaos / rates.divineInChaos : 0.f;
        Show(I18n::TrF("prices_total", { { "chaos", Num("%.1f", backpack.TotalChaos) },
                                         { "divine", Num("%.2f", div) } }));
        if (backpack.Items.empty()) {
            ImGui::TextColored(cDim, "%s", I18n::Tr("prices_no_priced_items"));
        } else if (ImGui::BeginTable("##exInvPrices", 2,
                ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                ImVec2(0, 160))) {
            ImGui::TableSetupColumn(I18n::TrId("prices_col_item"), ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn(I18n::TrId("prices_col_chaos"));
            ImGui::TableHeadersRow();
            for (const auto& row : backpack.Items) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(row.first.c_str());
                ImGui::TableSetColumnIndex(1); ImGui::Text("%.1f", row.second);
            }
            ImGui::EndTable();
        }
    }
}

} // namespace Examples
