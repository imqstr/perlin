#pragma once
#include "client/ui/TitleModel.hpp"
#include "client/ui/Scene.hpp"
#include "client/ui/Scrollbar.hpp"
#include <algorithm>
#include <cctype>

namespace perlin::ui::account_panel {
    inline constexpr auto kSearch = "account_search";
    inline constexpr auto kClear = "account_clear";
    inline constexpr auto kEditions = "account_editions";
    inline constexpr const char* kLabels[] = {"Bedrock", "Java", "Offline"};
    inline constexpr const char* kOptions[] = {"account_bedrock", "account_java", "account_offline"};
    inline constexpr auto kAdd = "account_add";
    inline constexpr auto kCancel = "account_dismiss";
    inline constexpr auto kConfirm = "account_confirm";

    inline bool CanLink(const AccountRow& a, const AccountRow& b) {
        return a.microsoft && b.microsoft && a.java != b.java && !a.name.empty() && !b.name.empty() &&
               a.linkedId.empty() && b.linkedId.empty() && a.id != b.id;
    }

    inline const char* Edition(const AccountRow& a) {
        return a.java ? "Java" : a.microsoft ? "Bedrock" : "Offline";
    }

    inline const AccountRow* Target(const TitleModel& m) {
        const auto& p = m.accountPanel;
        const auto it = std::ranges::find(m.accounts, p.target, &AccountRow::id);
        if (it == m.accounts.end())
            return nullptr;
        switch (p.dialog) {
        case AccountDialog::Remove:
            return it->linkedId.empty() ? &*it : nullptr;
        case AccountDialog::Unlink:
            return !p.partner.empty() && it->linkedId == p.partner ? &*it : nullptr;
        case AccountDialog::Link:
            for (const auto& a : m.accounts)
                if (a.active && a.id == p.partner && CanLink(a, *it))
                    return &*it;
            break;
        default:
            break;
        }
        return nullptr;
    }

    inline void Refresh(TitleModel& m) {
        auto& p = m.accountPanel;
        p.saved.clear();
        p.active = -1;
        for (int i = 0; i < int(m.accounts.size()); ++i) {
            const auto& a = m.accounts[i];
            if (a.active) {
                p.active = i;
                continue;
            }
            if (!p.search.empty()) {
                const auto key = a.name + (a.linkedId.empty() ? std::string(" ") + Edition(a)
                                                              : " Bedrock Java linked");
                if (std::search(key.begin(), key.end(), p.search.begin(), p.search.end(),
                                [](unsigned char x, unsigned char y) {
                                    return std::tolower(x) == std::tolower(y);
                                }) == key.end())
                    continue;
            }
            p.saved.push_back(i);
        }
        if (p.dialog != AccountDialog::None && p.dialog != AccountDialog::Editions && !Target(m))
            p.Dismiss();
    }

    // Translate panel gestures into existing title actions. Confirm by stable IDs, even if the
    // account service has reordered the snapshot since the dialog opened.
    inline std::string Route(TitleModel& m, const std::string& hit) {
        auto& p = m.accountPanel;
        p.focused = false;
        if (p.dialog == AccountDialog::Editions) {
            for (int i = 0; i < 3; ++i)
                if (hit == kOptions[i])
                    p.edition = i;
            p.Dismiss();
            return {};
        }
        const auto resetSearch = [&] {
            p.search.clear();
            m.accountScroll = 0;
        };
        if (p.dialog != AccountDialog::None) {
            std::string result;
            if (hit == kConfirm) {
                if (const auto* target = Target(m)) {
                    const char* prefix = p.dialog == AccountDialog::Remove ? kAccountRemovePrefix
                                         : p.dialog == AccountDialog::Link ? kAccountLinkPrefix
                                                                            : kAccountUnlinkPrefix;
                    result = prefix + std::to_string(target - m.accounts.data());
                    resetSearch();
                }
            }
            if (hit == kConfirm || hit == kCancel)
                p.Dismiss();
            return result;
        }
        if (hit == kSearch || hit == kClear) {
            p.focused = true;
            if (hit == kClear)
                resetSearch();
            return {};
        }
        if (hit == kEditions) {
            p.dialog = AccountDialog::Editions;
            return {};
        }
        if (hit == kAdd) {
            resetSearch();
            return p.edition == 0 ? kAccountAddMicrosoft : p.edition == 1 ? kAccountAddJava : kAccountAddOffline;
        }
        if (hit.starts_with(kAccountRowPrefix) || hit == kAccountDone) {
            resetSearch();
            return hit;
        }
        for (int i = 0; i < int(m.accounts.size()); ++i) {
            const auto suffix = std::to_string(i);
            const auto& row = m.accounts[i];
            if (hit == kAccountRemovePrefix + suffix)
                p.dialog = AccountDialog::Remove;
            else if (hit == kAccountLinkPrefix + suffix)
                p.dialog = AccountDialog::Link;
            else if (hit == kAccountUnlinkPrefix + suffix)
                p.dialog = AccountDialog::Unlink;
            else
                continue;
            p.target = row.id;
            p.partner = p.dialog == AccountDialog::Link && p.active >= 0 ? m.accounts[p.active].id : row.linkedId;
            if (!Target(m))
                p.Dismiss();
            break;
        }
        return {};
    }

    struct Layout {
        int x, y, width, height, row, listY, rows, scroll;
        Scrollbar bar;
        Layout(const TitleModel& m, int w, int h) {
            const auto& p = m.accountPanel;
            const int count = int(p.saved.size());
            width = std::min(410, w - 16);
            x = (w - width) / 2;
            row = std::clamp((h - 108) / 4, 32, 41);
            const int pinned = p.active < 0 ? 0 : row + 20;
            const int fixed = 50 + 30 + pinned;
            // Keep the search field stationary as matches disappear.
            const int saved = int(m.accounts.size()) - int(p.active >= 0);
            rows = std::clamp((h - fixed - 8) / row, 1, std::max(1, saved));
            height = fixed + rows * row;
            y = (h - height) / 2;
            listY = y + 25 + 22 + pinned;
            const int limit = std::max(0, count - rows);
            scroll = std::clamp(m.accountScroll, 0, limit);
            if (limit && m.page == TitlePage::Accounts && p.dialog == AccountDialog::None)
                bar = MakeScrollbar(x + width - 8, listY, rows * row - 2, count * row, scroll, limit);
        }
    };

    void Draw(SceneBuilder& b, const TitleModel& m, int w, int h);
}
