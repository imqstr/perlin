#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/screen/screens/title/AccountPanel.hpp"
#include <cassert>

int main() {
    using namespace perlin::ui;
    using namespace perlin::ui::account_panel;
    TitleModel m;
    m.page = TitlePage::Accounts;
    m.accounts = {{"offline", "Guest", false, false, "", false, ""},
                  {"java", "Player", true, false, "", true, ""},
                  {"bedrock", "Tag", true, true, "", false, ""}};
    auto& p = m.accountPanel;
    Refresh(m);
    assert(p.active == 2 && p.saved.size() == 2);
    assert(Route(m, kAdd) == kAccountAddMicrosoft);
    const char* actions[] = {kAccountAddMicrosoft, kAccountAddJava, kAccountAddOffline};
    for (int i = 0; i < 3; ++i) {
        assert(Route(m, kEditions).empty());
        assert(Route(m, kOptions[i]).empty());
        assert(Route(m, kAdd) == actions[i]);
    }
    assert(Route(m, kEditions).empty());
    assert(Route(m, kCancel).empty() && p.edition == 2);
    assert(Route(m, kSearch).empty() && p.focused);
    p.search = "jAvA";
    Refresh(m);
    assert(p.saved.size() == 1 && p.saved[0] == 1 && p.active == 2);
    assert(Route(m, "accrow_1") == "accrow_1" && p.search.empty());
    assert(Route(m, "acclink_0").empty() && p.dialog == AccountDialog::None);
    assert(Route(m, "acclink_1").empty() && p.dialog == AccountDialog::Link);
    std::swap(m.accounts[0], m.accounts[1]);
    Refresh(m);
    assert(Route(m, kConfirm) == "acclink_0");
    assert(Route(m, "accrm_1").empty());
    assert(Route(m, kCancel).empty() && p.dialog == AccountDialog::None);
    assert(Route(m, "accrm_1").empty());
    m.accounts.erase(m.accounts.begin() + 1);
    Refresh(m);
    assert(Route(m, kConfirm).empty());
    m.accounts = {{"linked", "Tag / Player", true, false, "head", false, "partner"}};
    p.search = "Player";
    Refresh(m);
    assert(p.saved.size() == 1 && p.active < 0);
    assert(Route(m, "accrm_0").empty() && p.dialog == AccountDialog::None);
    assert(Route(m, "accunlink_0").empty());
    assert(Route(m, kConfirm) == "accunlink_0");
    m.accounts.clear();
    Refresh(m);
    assert(p.saved.empty() && p.active < 0);
    for (int i = 0; i < 30; ++i)
        m.accounts.push_back({std::to_string(i), "Player", true, i == 10, "", false, ""});
    Refresh(m);
    m.accountScroll = 50;
    for (int w : {320, 426, 640, 960}) {
        const int h = w * 9 / 16;
        const Layout full(m, w, h);
        assert(full.y >= 0 && full.y + full.height <= h);
        assert(full.scroll + full.rows == int(p.saved.size()));
        assert(full.bar.maxScroll > 0);
        p.search = "no matches";
        Refresh(m);
        const Layout empty(m, w, h);
        assert(empty.y == full.y && empty.scroll == 0 && empty.bar.maxScroll == 0);
        p.search.clear();
        Refresh(m);
    }
}
