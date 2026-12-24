#include "client/screen/screens/title/AccountPanel.hpp"

#include <gtest/gtest.h>

using namespace perlin::ui;
using namespace perlin::ui::account_panel;

class AccountPanelTest : public testing::Test {
protected:
    AccountPanelTest() {
        m.page = TitlePage::Accounts;
        m.accounts = {{"offline", "Guest", false, false, "", false, ""},
                      {"java", "Player", true, false, "", true, ""},
                      {"bedrock", "Tag", true, true, "", false, ""}};
        Refresh(m);
    }
    TitleModel m;
    AccountPanelState& p = m.accountPanel;
};

TEST_F(AccountPanelTest, ActionsAskForTheirEdition) {
    using namespace perlin::ui;
    using namespace perlin::ui::account_panel;
    EXPECT_EQ(p.active, 2);
    ASSERT_EQ(p.saved.size(), 2);
    EXPECT_EQ(Route(m, kAdd), kAccountAddMicrosoft);
    const char* actions[] = {kAccountAddMicrosoft, kAccountAddJava, kAccountAddOffline};
    for (int i = 0; i < 3; ++i) {
        EXPECT_TRUE(Route(m, kEditions).empty());
        EXPECT_TRUE(Route(m, kOptions[i]).empty());
        EXPECT_EQ(Route(m, kAdd), actions[i]);
    }
    EXPECT_TRUE(Route(m, kEditions).empty());
    EXPECT_TRUE(Route(m, kCancel).empty());
    EXPECT_EQ(p.edition, 2);
    EXPECT_TRUE(Route(m, kSearch).empty());
    EXPECT_TRUE(p.focused);
}

TEST_F(AccountPanelTest, SearchFindsAccounts) {
    using namespace perlin::ui;
    using namespace perlin::ui::account_panel;
    p.search = "jAvA";
    Refresh(m);
    ASSERT_EQ(p.saved.size(), 1);
    EXPECT_EQ(p.saved[0], 1);
    EXPECT_EQ(p.active, 2);
    EXPECT_EQ(Route(m, "accrow_1"), "accrow_1");
    EXPECT_TRUE(p.search.empty());
    EXPECT_TRUE(Route(m, "acclink_0").empty());
    EXPECT_EQ(p.dialog, AccountDialog::None);
    EXPECT_TRUE(Route(m, "acclink_1").empty());
    EXPECT_EQ(p.dialog, AccountDialog::Link);
    std::swap(m.accounts[0], m.accounts[1]);
    Refresh(m);
    EXPECT_EQ(Route(m, kConfirm), "acclink_0");
    EXPECT_TRUE(Route(m, "accrm_1").empty());
    EXPECT_TRUE(Route(m, kCancel).empty());
    EXPECT_EQ(p.dialog, AccountDialog::None);
    EXPECT_TRUE(Route(m, "accrm_1").empty());
    m.accounts.erase(m.accounts.begin() + 1);
    Refresh(m);
    EXPECT_TRUE(Route(m, kConfirm).empty());
}

TEST_F(AccountPanelTest, LinkedAccountsShowOnce) {
    using namespace perlin::ui;
    using namespace perlin::ui::account_panel;
    m.accounts = {{"linked", "Tag / Player", true, false, "head", false, "partner"}};
    p.search = "Player";
    Refresh(m);
    EXPECT_EQ(p.saved.size(), 1);
    EXPECT_LT(p.active, 0);
    EXPECT_TRUE(Route(m, "accrm_0").empty());
    EXPECT_EQ(p.dialog, AccountDialog::None);
    EXPECT_TRUE(Route(m, "accunlink_0").empty());
    EXPECT_EQ(Route(m, kConfirm), "accunlink_0");
}

TEST_F(AccountPanelTest, LayoutFitsEveryScreen) {
    using namespace perlin::ui;
    using namespace perlin::ui::account_panel;
    m.accounts.clear();
    Refresh(m);
    EXPECT_TRUE(p.saved.empty());
    EXPECT_LT(p.active, 0);
    for (int i = 0; i < 30; ++i)
        m.accounts.push_back({std::to_string(i), "Player", true, i == 10, "", false, ""});
    Refresh(m);
    m.accountScroll = 50;
    for (int w : {320, 426, 640, 960}) {
        const int h = w * 9 / 16;
        const Layout full(m, w, h);
        EXPECT_GE(full.y, 0);
        EXPECT_LE(full.y + full.height, h);
        EXPECT_EQ(full.scroll + full.rows, int(p.saved.size()));
        EXPECT_GT(full.bar.maxScroll, 0);
        p.search = "no matches";
        Refresh(m);
        const Layout empty(m, w, h);
        EXPECT_EQ(empty.y, full.y);
        EXPECT_EQ(empty.scroll, 0);
        EXPECT_EQ(empty.bar.maxScroll, 0);
        p.search.clear();
        Refresh(m);
    }
}
