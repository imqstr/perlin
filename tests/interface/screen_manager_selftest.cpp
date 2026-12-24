#include "client/screen/Frame.hpp"
#include "client/features/mods/ScreenReplacements.hpp"
#include "client/ui/OverlayTransition.hpp"
#include "client/screen/ScreenManager.hpp"

#include <gtest/gtest.h>
#include <array>
#include <functional>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace perlin::ui {
    class Hud {};
}

using namespace perlin::screen;

namespace {

    class TestScreen : public Screen {
    public:
        TestScreen(Id id, Traits traits, Claim claim, std::vector<int>& journal)
            : Screen(id, traits), claim(claim), journal(journal) {}

        Claim Update(Frame& frame) override {
            journal.push_back(static_cast<int>(GetId()));
            if (onUpdate)
                onUpdate(frame);
            return claim;
        }

        void Leave(perlin::GameSession*) override {
            journal.push_back(kLeft + static_cast<int>(GetId()));
        }

        static constexpr int kLeft = 100;
        Claim claim;
        std::function<void(Frame&)> onUpdate;

    private:
        std::vector<int>& journal;
    };

    class ExternalOpen final : public Screen {
    public:
        explicit ExternalOpen(Id id) : Screen(id, Traits{false}) {}
        Claim Update(Frame&) override {
            return Claim::None;
        }
        bool IsOpen() const override {
            ++queries;
            return external;
        }
        mutable int queries = 0;
        bool external = false;
    };
}

class ScreenManagerTest : public testing::Test {
protected:
    std::vector<int> journal;
    perlin::ui::Hud hud;
    Frame frame{hud, nullptr, 640, 480};
};

TEST_F(ScreenManagerTest, UpdateOrder) {
    const std::array<Id, kScreenCount> expected = {
        Id::Title,     Id::Disconnect, Id::Loading, Id::Replay, Id::Credits, Id::Death, Id::Form,
        Id::Inventory, Id::Pause,      Id::Bed,     Id::Chat,   Id::Asset,   Id::Emotes};
    EXPECT_EQ(kUpdateOrder, expected);
    for (std::size_t i = 0; i < kUpdateOrder.size(); i++)
        EXPECT_EQ(static_cast<std::size_t>(kUpdateOrder[i]), i);
}

TEST_F(ScreenManagerTest, ExitedScreensStayWhileTheyFade) {
    using namespace perlin::ui;
    Manager m;
    std::vector<int> events;
    auto& form = m.Emplace<TestScreen>(Id::Form, Traits{true}, Claim::None, events);
    auto& chat = m.Emplace<TestScreen>(Id::Chat, Traits{false}, Claim::None, events);
    struct Slot {
        int* current = nullptr;
    } active, exit;
    for (auto theme : {Theme::Loading, Theme::Download, Theme::Disconnect, Theme::Title}) {
        EXPECT_FALSE(SlotVisible(kSlotDocument, theme));
        EXPECT_FALSE(SlotVisible(kSlotServer, theme));
        EXPECT_FALSE(SlotVisible(kSlotExit, theme));
        EXPECT_TRUE(SlotVisible(kSlotOverlay, theme));
    }
    EXPECT_TRUE(SlotVisible(kSlotDocument, Theme::None));
    EXPECT_TRUE(SlotVisible(kSlotDocument, Theme::Pause));
    EXPECT_TRUE(SlotVisible(kSlotServer, Theme::Form));
    int visual = 7;
    active.current = &visual;
    EXPECT_TRUE(m.Open(form));
    EXPECT_TRUE(m.AnyCoveringOpen());
    EXPECT_TRUE(DetachOverlaySlot(active, exit));
    EXPECT_TRUE(m.Close(form));
    EXPECT_FALSE(active.current);
    EXPECT_EQ(exit.current, &visual);
    EXPECT_FALSE(m.AnyCoveringOpen());
    EXPECT_FALSE(m.AnyOpen());
    EXPECT_TRUE(m.Open(chat));
    EXPECT_FALSE(m.AnyCoveringOpen());
    EXPECT_TRUE(m.AnyOpen());
    EXPECT_TRUE(m.Close(chat));
    EXPECT_FALSE(m.AnyOpen());
    EXPECT_EQ(std::find(kUiInputSlots.begin(), kUiInputSlots.end(), kSlotExit), kUiInputSlots.end());
    EXPECT_NE(std::find(kUiDrawSlots.begin(), kUiDrawSlots.end(), kSlotExit), kUiDrawSlots.end());
    ExitVisualLifetime timer;
    auto start = ExitVisualLifetime::Clock::now();
    timer.deadline = start + std::chrono::seconds(2);
    EXPECT_TRUE(timer.Active(start));
    EXPECT_FALSE(timer.Active(timer.deadline));
    EXPECT_FALSE(DetachOverlaySlot(active, exit));
}

TEST_F(ScreenManagerTest, ClaimedFramesStopTheUpdate) {
    Manager m;
    auto& title = m.Emplace<TestScreen>(Id::Title, Traits{true}, Claim::Frame, journal);
    auto& pause = m.Emplace<TestScreen>(Id::Pause, Traits{true}, Claim::None, journal);
    auto& chat = m.Emplace<TestScreen>(Id::Chat, Traits{false}, Claim::None, journal);

    EXPECT_FALSE(m.IsOpen(Id::Pause));
    EXPECT_FALSE(m.AnyCoveringOpen());
    EXPECT_TRUE(m.Open(pause));
    EXPECT_FALSE(m.Open(pause));
    EXPECT_TRUE(m.IsOpen(Id::Pause));
    EXPECT_TRUE(m.AnyCoveringOpen());
    EXPECT_TRUE(m.Open(chat));
    EXPECT_TRUE(m.AnyOpen({Id::Chat, Id::Death}));
    EXPECT_FALSE(m.AnyOpen({Id::Death, Id::Form}));
    EXPECT_TRUE(m.Close(pause));
    EXPECT_FALSE(m.AnyCoveringOpen());

    m.Update(frame);
    EXPECT_EQ(journal, std::vector<int>{static_cast<int>(Id::Title)});
    EXPECT_TRUE(m.TookFrame(Id::Title));
    EXPECT_EQ(m.FrameOwner(), Id::Title);
    journal.clear();

    title.claim = Claim::None;
    m.Update(frame);
    EXPECT_EQ(journal, (std::vector<int>{static_cast<int>(Id::Title), static_cast<int>(Id::Pause),
                                         static_cast<int>(Id::Chat)}));
    EXPECT_FALSE(m.FrameOwner().has_value());
    journal.clear();

    m.Open(title);
    m.Open(pause);
    EXPECT_TRUE(m.LeaveWorld(nullptr));
    EXPECT_EQ(journal, (std::vector<int>{TestScreen::kLeft + static_cast<int>(Id::Pause),
                                         TestScreen::kLeft + static_cast<int>(Id::Chat)}));
    EXPECT_TRUE(m.IsOpen(Id::Title));
    EXPECT_FALSE(m.IsOpen(Id::Pause));
    EXPECT_FALSE(m.IsOpen(Id::Chat));
    EXPECT_FALSE(m.LeaveWorld(nullptr));
    journal.clear();
    EXPECT_EQ(m.Find(Id::Form), nullptr);
    EXPECT_EQ(m.Find(Id::Chat), &chat);
}

TEST_F(ScreenManagerTest, IneligibleScreensAreSkipped) {
    Manager m;
    auto& screen = m.Emplace<TestScreen>(Id::Pause, Traits{}, Claim::Frame, journal);
    m.Open(screen);
    journal.clear();
    m.Update(frame, [](Id id) {
        return id == Id::Pause;
    });
    EXPECT_TRUE(journal.empty());
    EXPECT_TRUE(m.TookFrame(Id::Pause));
    m.Update(frame, [](Id) {
        return false;
    });
    EXPECT_EQ(journal, std::vector<int>{static_cast<int>(Id::Pause)});
    m.Close(screen);
    journal.clear();
    int called = 0;
    m.Update(frame, [&](Id) {
        ++called;
        return true;
    });
    EXPECT_EQ(called, 0);
}

TEST_F(ScreenManagerTest, ScreensCanChangeTheListWhileUpdating) {
    Manager m;
    auto& a = m.Emplace<TestScreen>(Id::Death, Traits{}, Claim::None, journal);
    auto& b = m.Emplace<TestScreen>(Id::Form, Traits{}, Claim::None, journal);
    auto& c = m.Emplace<TestScreen>(Id::Bed, Traits{}, Claim::None, journal);
    m.Open(a);
    a.onUpdate = [&](Frame&) {
        m.Open(c);
        m.Close(a);
        m.Open(b);
    };
    journal.clear();
    m.Update(frame);
    EXPECT_EQ(journal, (std::vector<int>{static_cast<int>(Id::Death), static_cast<int>(Id::Form),
                                         static_cast<int>(Id::Bed)}));
    EXPECT_TRUE(b.IsOpen());
    EXPECT_TRUE(c.IsOpen());
    EXPECT_FALSE(a.IsOpen());
}

TEST_F(ScreenManagerTest, LaterScreensWaitForTheFrame) {
    Manager m;
    auto& first = m.Emplace<TestScreen>(Id::Death, Traits{}, Claim::Frame, journal);
    m.Emplace<TestScreen>(Id::Form, Traits{}, Claim::None, journal);
    journal.clear();
    m.Update(frame);
    EXPECT_EQ(journal, std::vector<int>{static_cast<int>(Id::Death)});
    EXPECT_TRUE(m.TookFrame(Id::Death));
    first.claim = Claim::None;
    m.Update(frame);
    EXPECT_EQ(journal, (std::vector<int>{static_cast<int>(Id::Death), static_cast<int>(Id::Death),
                                         static_cast<int>(Id::Form)}));
    EXPECT_FALSE(m.TookFrame(Id::Death));
}

TEST_F(ScreenManagerTest, IdsFollowTheUpdateOrder) {
    const Id order[] = {Id::Title, Id::Disconnect, Id::Loading, Id::Replay, Id::Credits, Id::Death,
                        Id::Form,  Id::Inventory,  Id::Pause,   Id::Bed,    Id::Chat};
    for (std::size_t i = 0; i + 1 < std::size(order); ++i)
        EXPECT_EQ(static_cast<int>(order[i]) + 1, static_cast<int>(order[i + 1]));
    EXPECT_EQ(static_cast<int>(Id::Title), 0);
    EXPECT_EQ(static_cast<std::size_t>(Id::Emotes) + 1, kScreenCount);
}

TEST_F(ScreenManagerTest, ScreensUpdateInOrder) {
    Manager m;
    m.Emplace<TestScreen>(Id::Chat, Traits{false}, Claim::None, journal);
    m.Emplace<TestScreen>(Id::Pause, Traits{true}, Claim::None, journal);
    m.Emplace<TestScreen>(Id::Title, Traits{true}, Claim::None, journal);
    journal.clear();
    m.Update(frame);
    EXPECT_EQ(journal, (std::vector<int>{static_cast<int>(Id::Title), static_cast<int>(Id::Pause),
                                         static_cast<int>(Id::Chat)}));
}

TEST_F(ScreenManagerTest, ScreensAreUniqueAndCanOpenThemselves) {
    Manager m;
    auto& external = m.Emplace<ExternalOpen>(Id::Replay);
    EXPECT_FALSE(m.IsOpen(Id::Replay));
    external.external = true;
    EXPECT_TRUE(m.IsOpen(Id::Replay));
    EXPECT_FALSE(m.AnyCoveringOpen());
    bool threw = false;
    try {
        m.Emplace<ExternalOpen>(Id::Replay);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    EXPECT_TRUE(threw);
    threw = false;
    try {
        m.Adopt(nullptr);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    EXPECT_TRUE(threw);
}

TEST_F(ScreenManagerTest, RandomScreensMatchTheReference) {
    std::mt19937 rng(5);
    for (int round = 0; round < 300; ++round) {
        Manager m;
        std::vector<TestScreen*> screens;
        std::vector<bool> model;
        for (int i = 0; i < 6; ++i) {
            screens.push_back(
                &m.Emplace<TestScreen>(static_cast<Id>(i), Traits{(i & 1) != 0}, Claim::None, journal));
            model.push_back(false);
        }
        for (int step = 0; step < 40; ++step) {
            const int i = static_cast<int>(rng() % 6);
            if (rng() & 1) {
                EXPECT_EQ(m.Open(*screens[i]), !model[i]);
                model[i] = true;
            } else {
                EXPECT_EQ(m.Close(*screens[i]), model[i]);
                model[i] = false;
            }
            bool covering = false;
            for (int k = 0; k < 6; ++k)
                covering = covering || (model[k] && (k & 1));
            EXPECT_EQ(m.AnyCoveringOpen(), covering);
            for (int k = 0; k < 6; ++k)
                EXPECT_EQ(m.IsOpen(static_cast<Id>(k)), model[k]);
        }
    }
}

TEST_F(ScreenManagerTest, NotificationsGoToTheFrontScreen) {
    Manager m;
    auto& chat = m.Emplace<ExternalOpen>(Id::Chat);
    auto& form = m.Emplace<TestScreen>(Id::Form, Traits{}, Claim::None, journal);
    auto& title = m.Emplace<TestScreen>(Id::Title, Traits{}, Claim::Frame, journal);
    auto& asset = m.Emplace<TestScreen>(Id::Asset, Traits{false}, Claim::None, journal);
    EXPECT_FALSE(m.notificationTarget());
    chat.external = true;
    EXPECT_EQ(m.notificationTarget(), Id::Chat);
    m.Open(form);
    EXPECT_EQ(m.notificationTarget(), Id::Form);
    m.Update(frame);
    EXPECT_EQ(m.notificationTarget(), Id::Title);
    m.Open(asset);
    EXPECT_EQ(m.notificationTarget(), Id::Asset);
    m.Close(asset);
    m.Close(form);
    title.claim = Claim::None;
    m.Update(frame);
    EXPECT_EQ(m.notificationTarget(), Id::Chat);
    chat.external = false;
    EXPECT_FALSE(m.notificationTarget());
}

TEST_F(ScreenManagerTest, ModsReplaceScreens) {
    perlin::ScreenReplacements<Id::Asset> replacements;
    Manager m;
    auto& chat = m.Emplace<ExternalOpen>(Id::Chat);
    chat.external = true;
    const auto eligible = [&](Id id) {
        return replacements.contains(id);
    };
    const auto replace = [&](Id id) {
        return replacements.owner(id) == "first";
    };
    m.Update(frame, eligible, replace);
    EXPECT_FALSE(m.FrameOwner());
    EXPECT_EQ(chat.queries, 0);
    EXPECT_FALSE(replacements.set(Id::Emotes, "first", true));
    EXPECT_TRUE(replacements.set(Id::Chat, "first", true));
    EXPECT_FALSE(replacements.set(Id::Chat, "second", false));
    EXPECT_FALSE(replacements.set(Id::Chat, "second", true));
    m.Update(frame, eligible, replace);
    EXPECT_TRUE(m.TookFrame(Id::Chat));
    EXPECT_EQ(chat.queries, 1);
    EXPECT_TRUE(replacements.set(Id::Title, "first", true));
    EXPECT_TRUE(replacements.set(Id::Pause, "second", true));
    EXPECT_EQ(replacements.routesFor("first"), (std::vector{Id::Title, Id::Chat}));
    replacements.removeOwner("first");
    EXPECT_FALSE(eligible(Id::Chat));
    EXPECT_FALSE(eligible(Id::Title));
    EXPECT_TRUE(eligible(Id::Pause));
    EXPECT_TRUE(replacements.set(Id::Pause, "second", false));
    EXPECT_FALSE(eligible(Id::Pause));
    m.Update(frame, eligible, replace);
    EXPECT_FALSE(m.FrameOwner());
    EXPECT_EQ(chat.queries, 1);

    auto& title = m.Emplace<TestScreen>(Id::Title, Traits{}, Claim::None, journal);
    title.onUpdate = [&](Frame&) {
        EXPECT_TRUE(replacements.set(Id::Chat, "first", true));
    };
    m.Update(frame, eligible, replace);
    EXPECT_TRUE(m.TookFrame(Id::Chat));
    EXPECT_EQ(chat.queries, 2);
}
