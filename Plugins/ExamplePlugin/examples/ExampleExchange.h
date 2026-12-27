#pragma once
// ctx->Exchange: the program's Currency Exchange (POEFixer 430+). The program places, collects and pays; a plugin
// reads what it does and, with the user's permission, adds rules of its own to it.
//
//   GetStatus()   everything about the exchange and about this plugin in it. Available says whether anything can be read
//                 (the key needs trade), Permission whether the user lets THIS plugin trade: his switch in the plugin's
//                 tab, which shows once the plugin called the exchange. No call sets it, so say where it is
//   GetOrders()   the account's orders; GetRules() the user's rules and yours. Read them when Revision moved
//   AddRule()     buy or sell, with a Total: the rule is done and gone when that many units are traded. Set the bound
//                 that protects the user (MaxPrice for a Buy, MinPrice for a Sell)
//   Start()       asks for a run and says why not. Never in a loop: GetStatus().CanStart tells when it would work
//   Stop()        you want no run any more. The user's own run goes on, with your rules in it
//
// A rule lives in memory: a plugin that is turned off (a longer loss of the connection does that too) or a program that
// closes ends it. Its open order stays in the game and any later run collects it. GetRule() still answers for a rule that
// ended while the program runs: State says how, and Total - Counted is the rest a plugin may add again.

#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include "../../../POEFixer/imgui/imgui.h"
#include "Text.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace Examples {

class ExchangeDemo {
public:
    void Draw(const PluginSDK::Context* ctx) {
        if (!ctx) return;
        const PluginSDK::ExchangeService& exchange = ctx->Exchange;
        if (!exchange.IsSupported()) {
            ImGui::TextWrapped("%s", I18n::Tr("exchange_needs_host"));
            return;
        }
        // A few map lookups under a lock: every frame is fine. The lists are copied only when something changed.
        const PluginSDK::ExchangeStatus status = exchange.GetStatus();
        DrawStatus(status);
        if (status.Available != PluginSDK::ExchangeResult::Ok) return;
        if (!m_read || status.Revision != m_revision) {
            m_read = true;
            m_revision = status.Revision;
            m_orders = exchange.GetOrders().Orders;
            m_rules = exchange.GetRules().Rules;
            m_haveRule = m_ruleId != 0 && exchange.GetRule(m_ruleId, m_rule) == PluginSDK::ExchangeResult::Ok;
        }
        ImGui::Separator();
        DrawTrade(exchange, status);
        ImGui::Separator();
        DrawOrders();
        DrawRules();
    }

    void SetHighestPrice(double price) { m_maxPrice = price; }

private:
    static constexpr ImVec4 kHead{ 0.40f, 0.80f, 1.00f, 1.0f };
    static constexpr ImVec4 kGood{ 0.30f, 0.90f, 0.30f, 1.0f };
    static constexpr ImVec4 kWarn{ 0.95f, 0.75f, 0.25f, 1.0f };

    // The answers and states are the SDK's own English words (Describe, ExchangeStateText, ExchangeReasonText).
    static void Answer(PluginSDK::ExchangeResult result) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(result == PluginSDK::ExchangeResult::Ok ? kGood : kWarn, "%s", PluginSDK::Describe(result));
        ImGui::PopTextWrapPos();
    }
    static std::string StateOf(const PluginSDK::ExchangeRule& rule) {
        std::string text = PluginSDK::ExchangeStateText(rule.State);
        if (rule.Reason != PSDK_EXCHANGE_WHY_NONE) text += std::string(": ") + PluginSDK::ExchangeReasonText(rule.Reason);
        return text;
    }
    static std::string Sentence(const PluginSDK::ExchangeRule& rule) {
        const char* const kind = rule.Kind == PluginSDK::ExchangeKind::Sell ? "Sell" : rule.Kind == PluginSDK::ExchangeKind::Buy ? "Buy" : "Flip";
        const std::string price = rule.AtMarket ? Num("market %+g%%", rule.Percent) : Num("%g", rule.Price);
        return std::string(kind) + " " + std::to_string(rule.Amount) + " " + rule.ItemName + " / " + rule.ForItemName + " @ " + price;
    }

    void DrawStatus(const PluginSDK::ExchangeStatus& status) const {
        ImGui::TextColored(kHead, "%s", I18n::Tr("exchange_status"));
        if (status.Available != PluginSDK::ExchangeResult::Ok) {
            Answer(status.Available);
            return;
        }
        // StateText and LastStopText are the program's own words, in its language.
        ImGui::PushTextWrapPos(0.0f);
        Show(status.StateText.empty() ? std::string("-") : status.StateText);
        if (!status.LastStopText.empty() && !status.Running()) Show(status.LastStopText);
        // Plugins names those that asked for a run, also while the one that is on is the user's or trade's.
        if (status.StartedBy == PSDK_EXCHANGE_BY_PLUGIN) Show(I18n::TrF("exchange_started_by", { { "plugins", status.Plugins } }));
        Show(I18n::TrF("exchange_slots", { { "free", status.SlotsFree < 0 ? std::string("?") : Num("%d", status.SlotsFree) },
                                           { "slots", Num("%d", status.Slots) },
                                           { "gold", Num("%llu", static_cast<unsigned long long>(status.GoldToday)) } }));
        if (!status.Permission) ImGui::TextColored(kWarn, "%s", I18n::Tr("exchange_not_allowed"));
        else if (status.HeldByUser) ImGui::TextColored(kWarn, "%s", I18n::Tr("exchange_held"));
        else ImGui::TextColored(kGood, "%s", I18n::Tr("exchange_allowed"));
        ImGui::PopTextWrapPos();
    }

    void DrawTrade(const PluginSDK::ExchangeService& exchange, const PluginSDK::ExchangeStatus& status) {
        ImGui::TextColored(kHead, "%s", I18n::Tr("exchange_rule_title"));
        const float field = ImGui::GetFontSize() * 14.0f;
        const auto number = [&](const char* label, double& value, const char* format) {
            ImGui::SetNextItemWidth(field);
            ImGui::InputDouble(label, &value, 0.0, 0.0, format);
            value = (std::max)(value, 0.0);
        };
        const auto count = [&](const char* label, int& value) {
            ImGui::SetNextItemWidth(field);
            ImGui::InputInt(label, &value);
            value = std::clamp(value, 1, 999999);
        };
        ImGui::SetNextItemWidth(field);
        ImGui::InputText(I18n::TrId("exchange_item"), m_item, sizeof(m_item));
        ImGui::SetNextItemWidth(field);
        ImGui::InputText(I18n::TrId("exchange_pay_with"), m_payWith, sizeof(m_payWith));
        count(I18n::TrId("exchange_amount"), m_amount);
        count(I18n::TrId("exchange_total"), m_total);
        number(I18n::TrId("exchange_max_price"), m_maxPrice, "%.4f");

        // One rule at a time, at the market's price and never above the highest one.
        const bool alive = m_haveRule && !m_rule.Ended();
        ImGui::BeginDisabled(alive || !status.Permission || m_maxPrice <= 0.0);
        if (ImGui::Button(I18n::TrId("exchange_add"))) {
            PluginSDK::ExchangeRuleRequest rule;
            rule.Kind = PluginSDK::ExchangeKind::Buy;
            rule.Item = exchange.FindItem(m_item);        // by name in any game language, or by the metadata path
            rule.ForItem = exchange.FindItem(m_payWith);
            rule.Amount = static_cast<uint32_t>(m_amount);
            rule.Total = static_cast<uint64_t>(m_total);
            rule.AtMarket = true;
            rule.MaxPrice = m_maxPrice;
            Asked(exchange.AddRule(rule, &m_ruleId));
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!alive);
        if (ImGui::Button(I18n::TrId("exchange_remove"))) Asked(exchange.RemoveRule(m_ruleId));
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(status.OwnRun || status.CanStart != PluginSDK::ExchangeResult::Ok);
        if (ImGui::Button(I18n::TrId("exchange_start"))) Asked(exchange.Start());
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!status.OwnRun);
        if (ImGui::Button(I18n::TrId("exchange_stop"))) Asked(exchange.Stop());
        ImGui::EndDisabled();

        if (m_asked) Answer(m_answer);
        else if (m_maxPrice <= 0.0) ImGui::TextDisabled("%s", I18n::Tr("exchange_set_max"));
        if (!status.OwnRun && alive && status.CanStart != PluginSDK::ExchangeResult::Ok) Answer(status.CanStart);
        if (m_haveRule) {
            ImGui::PushTextWrapPos(0.0f);
            Show(Sentence(m_rule) + ": " + StateOf(m_rule));
            Show(I18n::TrF("exchange_traded", { { "traded", Num("%llu", static_cast<unsigned long long>(m_rule.Traded)) },
                                                { "total", Num("%llu", static_cast<unsigned long long>(m_rule.Total)) } }));
            ImGui::PopTextWrapPos();
        }
    }

    void DrawOrders() const {
        ImGui::TextColored(kHead, "%s", I18n::Tr("exchange_orders"));
        if (m_orders.empty()) {
            ImGui::TextDisabled("%s", I18n::Tr("exchange_none"));
            return;
        }
        if (!ImGui::BeginTable("##exOrders", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) return;
        ImGui::TableSetupColumn(I18n::TrId("exchange_col_order"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(I18n::TrId("exchange_col_price"));
        ImGui::TableSetupColumn(I18n::TrId("exchange_col_market"));
        ImGui::TableSetupColumn(I18n::TrId("exchange_col_done"));
        ImGui::TableHeadersRow();
        for (const PluginSDK::ExchangeOrder& order : m_orders) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            Show(std::to_string(order.SellingTotal) + " " + order.SellingName + " -> " + order.BuyingName);
            ImGui::TableNextColumn();
            ImGui::Text("%u : %u", order.RatioSelling, order.RatioBuying);
            ImGui::TableNextColumn();
            if (order.MarketSelling != 0) ImGui::Text("%u : %u", order.MarketSelling, order.MarketBuying);
            else ImGui::TextDisabled("-");
            ImGui::TableNextColumn();
            const uint32_t sold = order.SellingTotal - (std::min)(order.SellingLeft, order.SellingTotal);
            ImGui::Text("%.0f%%", order.SellingTotal != 0 ? 100.0 * sold / order.SellingTotal : 0.0);
        }
        ImGui::EndTable();
    }

    void DrawRules() const {
        ImGui::TextColored(kHead, "%s", I18n::Tr("exchange_rules"));
        if (m_rules.empty()) ImGui::TextDisabled("%s", I18n::Tr("exchange_none"));
        ImGui::PushTextWrapPos(0.0f);
        for (const PluginSDK::ExchangeRule& rule : m_rules) {
            const std::string whose = rule.Own ? I18n::Tr("exchange_own_rule") : I18n::Tr("exchange_users_rule");
            Show(whose + ": " + (rule.Name.empty() ? std::string() : rule.Name + ", ") + Sentence(rule) + " (" + StateOf(rule) + ")");
        }
        ImGui::PopTextWrapPos();
    }

    void Asked(PluginSDK::ExchangeResult result) {
        m_asked = true;
        m_answer = result;
        m_read = false;   // read again at once
    }

    char m_item[64] = "Chaos Orb";
    char m_payWith[64] = "Exalted Orb";
    int m_amount = 1, m_total = 2;
    double m_maxPrice = 0.0;

    bool m_read = false, m_asked = false, m_haveRule = false;
    uint64_t m_revision = 0;
    uint32_t m_ruleId = 0;
    PluginSDK::ExchangeResult m_answer = PluginSDK::ExchangeResult::Ok;
    PluginSDK::ExchangeRule m_rule;
    std::vector<PluginSDK::ExchangeOrder> m_orders;
    std::vector<PluginSDK::ExchangeRule> m_rules;
};

} // namespace Examples
