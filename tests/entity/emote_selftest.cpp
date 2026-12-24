#include "client/screen/screens/EmoteWheel.hpp"
#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/multiplayer/bedrock/Emote.hpp"

#include <gtest/gtest.h>
#include <chrono>
#include <set>
#include <array>
#include <cmath>
#include "util/Strings.hpp"

using namespace perlin;
using namespace std::chrono_literals;

namespace {

    void Layout(int w, int h) {
        using Part = ui::EmotePart;
        using Id = emotes::Id;
        const ui::EmoteWheel wheel(w, h);
        emotes::Slots assigned{Id::Wave};
        ui::EmoteMenu menu;
        const auto hit = [&](const ui::EmoteWheel::Box& box) {
            return wheel.Hit(box.MidX(), box.MidY(), menu, assigned);
        };
        const auto inside = [&](const ui::EmoteWheel::Box& box) {
            return box.x >= 0 && box.y >= 0 && box.x + box.w <= w && box.y + box.h <= h;
        };
        const auto doc = wheel.Build(menu, assigned, hit(wheel.slots[0]));
        EXPECT_TRUE(ui::SceneHasId(doc, "emote.wave")) << "active hover";
        EXPECT_TRUE(ui::SceneHasText(doc, "Wave"));
        EXPECT_TRUE(ui::SceneHasId(doc, "emote.browse")) << "browse button is in the wheel";
        for (int i = 0; i < 8; ++i) {
            const auto box = wheel.slots[i];
            EXPECT_TRUE(inside(box)) << "numbered slots fit";
            EXPECT_TRUE(ui::SceneHasText(doc, std::to_string(i + 1)));
            EXPECT_EQ((hit(box).part == Part::Slot), (i == 0)) << "unused slots are inert";
            EXPECT_FALSE(wheel.browse.Contains(box.MidX(), box.y)) << "browse clears slot 7";
            EXPECT_FALSE(box.Contains(wheel.browse.MidX(), wheel.browse.y + wheel.browse.h - 1));
            EXPECT_TRUE(inside(wheel.assignments[i])) << "assignment grid fits";
        }
        EXPECT_TRUE(inside(wheel.Card(0, 0))) << "gallery fits";
        EXPECT_TRUE(inside(wheel.clear));
        EXPECT_TRUE(inside(wheel.done));
        EXPECT_EQ(menu.Activate(hit(wheel.browse), assigned), Id::None) << "open gallery";
        EXPECT_TRUE(menu.browsing);
        EXPECT_TRUE(inside(wheel.search)) << "search field fits";
        EXPECT_EQ(hit(wheel.search).part, Part::Search);
        EXPECT_EQ(menu.Count(), static_cast<int>(emotes::kCatalog.size())) << "catalog visible before search";
        EXPECT_EQ(hit(wheel.Thumb(menu)).part, Part::Scrollbar) << "thumb is draggable";
        menu.Navigate(wheel.visibleRows, wheel.visibleRows);
        EXPECT_EQ(menu.Index(), wheel.visibleRows) << "Page Down from the initial list";
        EXPECT_GT(menu.scroll, 0);
        menu.Refilter();
        menu.scroll = wheel.DragScroll(menu, wheel.track.y + wheel.track.h, 0);
        EXPECT_EQ(menu.scroll, wheel.MaxScroll(menu)) << "scroll to bottom";
        const int last = menu.Count() - 1;
        const auto lastBox = wheel.Card(last, menu.scroll);
        EXPECT_TRUE(inside(lastBox)) << "bottom row hit";
        EXPECT_EQ(hit(lastBox).index, last);
        EXPECT_GT(wheel.Preview(last, true, menu.scroll).w, 0) << "only visible rows have previews";
        EXPECT_FALSE(wheel.Preview(0, true, menu.scroll).w);
        EXPECT_TRUE(ui::SceneHasText(wheel.Build(menu, assigned, {}), "Zombie")) << "last row is painted";
        menu.Activate(hit(wheel.search), assigned);
        EXPECT_TRUE(menu.searching) << "focus search";
        menu.query = "not in list";
        menu.Refilter();
        EXPECT_FALSE(menu.Count()) << "empty search cannot select hidden clips";
        EXPECT_FALSE(menu.scroll);
        EXPECT_FALSE(wheel.MaxScroll(menu));
        EXPECT_TRUE(ui::SceneHasText(wheel.Build(menu, assigned, {}), "No matches"));
        EXPECT_EQ(hit(wheel.Card(0, 0)).part, Part::None);
        menu.Activate(hit(wheel.reset), assigned);
        EXPECT_TRUE(menu.query.empty()) << "clear query";
        EXPECT_GT(menu.Count(), 150);
        EXPECT_TRUE(menu.searching);
        menu.query = "  AiR Gui  ";
        menu.Refilter();
        EXPECT_EQ(menu.Count(), 1) << "case insensitive search";
        EXPECT_EQ(menu.At(0)->id, Id::AirGuitar);
        EXPECT_FALSE(menu.At(1));
        menu.Activate(hit(wheel.Card(0, 0)), assigned);
        EXPECT_EQ(menu.selected, Id::AirGuitar) << "select filtered card";
        EXPECT_FALSE(menu.searching);
        menu.query = "wave";
        menu.Refilter();
        EXPECT_EQ(menu.Count(), 2) << "all matching rows remain sorted";
        EXPECT_EQ(menu.At(0)->id, Id::DoubleWave);
        EXPECT_EQ(menu.At(1)->id, Id::Wave);
        menu.Navigate(1, wheel.visibleRows);
        menu.Navigate(1, wheel.visibleRows);
        EXPECT_EQ(menu.selected, Id::Wave) << "navigate filtered results";
        const auto gallery = wheel.Build(menu, assigned, {});
        EXPECT_TRUE(ui::SceneHasId(gallery, "emote.card.wave")) << "library lists Wave";
        EXPECT_TRUE(ui::SceneHasText(gallery, "Wave"));
        EXPECT_EQ(menu.Activate(hit(wheel.Card(1, 0)), assigned), Id::None) << "select without playing";
        EXPECT_EQ(menu.selected, Id::Wave);
        for (int i = 0; i < 8; ++i) {
            EXPECT_EQ(menu.Activate(hit(wheel.assignments[i]), assigned), Id::None)
                << "assign without playing";
            EXPECT_EQ(assigned[i], Id::Wave) << "move to any slot";
            EXPECT_EQ(std::ranges::count(assigned, Id::Wave), 1);
        }
        EXPECT_EQ(emotes::LoadSlots(emotes::SaveSlots(assigned)), assigned) << "persist moved slot";
        menu.Activate(hit(wheel.clear), assigned);
        EXPECT_EQ(emotes::LoadSlots(emotes::SaveSlots(assigned)), emotes::Slots{})
            << "empty wheel stays empty after load";
        menu.Activate(hit(wheel.done), assigned);
        EXPECT_FALSE(menu.browsing) << "cleared slot cannot play";
        EXPECT_EQ(hit(wheel.slots[7]).part, Part::None);
        menu.Activate(hit(wheel.browse), assigned);
        menu.query = "wave";
        menu.Refilter();
        EXPECT_TRUE(ui::SceneHasId(wheel.Build(menu, assigned, {}), "emote.card.wave"))
            << "unequipped Wave is still available";
        menu.Activate(hit(wheel.Card(1, 0)), assigned);
        menu.Activate(hit(wheel.assignments[5]), assigned);
        menu.Activate(hit(wheel.done), assigned);
        EXPECT_EQ(menu.Activate(hit(wheel.slots[5]), assigned), Id::Wave) << "new assignment plays";
        EXPECT_EQ(menu.Activate({Part::Slot, 0}, assigned), Id::None);
        EXPECT_EQ(emotes::LoadSlots({"unknown", "wave", "wave"}), (emotes::Slots{Id::None, Id::Wave}))
            << "skip missing and duplicate clips";
    }

    TEST(Emote, Pages) {
        using Part = ui::EmotePart;
        using Id = emotes::Id;
        auto pages = emotes::LoadPages({"wave", "", "robot"});
        EXPECT_EQ(pages[0][2], Id::Robot) << "legacy settings stay on page one";
        EXPECT_EQ(pages.back(), emotes::Slots{});
        ui::EmoteMenu menu;
        ui::EmoteWheel wheel(320, 180);
        const auto click = [&](const auto& box) {
            auto& slots = pages[menu.page];
            auto result = menu.Activate(wheel.Hit(box.MidX(), box.MidY(), menu, slots), slots);
            menu.SyncPages(pages);
            return result;
        };
        click(wheel.prev);
        menu.TurnPage(5);
        EXPECT_EQ(menu.page, 0) << "locked wheel ignores arrows and scroll";
        EXPECT_EQ(menu.pageCount, 1);
        for (int i = 0; i < 7; ++i)
            pages[0][i] = emotes::kCatalog[i + 10].id;
        pages[0][0] = Id::Wave;
        menu.SyncPages(pages);
        EXPECT_EQ(menu.pageCount, 1) << "seven slots stay on one wheel";
        pages[0][7] = Id::Robot;
        menu.SyncPages(pages);
        click(wheel.prev);
        EXPECT_EQ(menu.page, 1) << "eighth slot unlocks one more wheel";
        EXPECT_EQ(menu.pageCount, 2);
        click(wheel.browse);
        menu.query = "guitar";
        menu.Refilter();
        click(wheel.Card(0, 0));
        click(wheel.assignments[7]);
        click(wheel.galleryNext);
        EXPECT_EQ(menu.page, 0) << "keep selection and search";
        EXPECT_EQ(menu.selected, Id::AirGuitar);
        EXPECT_EQ(menu.Count(), 1);
        click(wheel.assignments[3]);
        click(wheel.galleryPrev);
        click(wheel.done);
        EXPECT_EQ(click(wheel.slots[7]), Id::AirGuitar) << "play on the chosen page";
        EXPECT_FALSE(menu.browsing);
        click(wheel.next);
        EXPECT_EQ(click(wheel.slots[0]), Id::Wave) << "independent pages";
        EXPECT_EQ(click(wheel.slots[3]), Id::AirGuitar);
        pages[0][0] = Id::None;
        menu.SyncPages(pages);
        EXPECT_EQ(menu.pageCount, 2) << "preserve populated later wheels";
        pages[1] = {};
        menu.SyncPages(pages);
        EXPECT_EQ(menu.pageCount, 1) << "relock unused trailing wheel";
        EXPECT_FALSE(menu.page);
        pages.back()[3] = Id::Wave;
        menu.SyncPages(pages);
        EXPECT_EQ(menu.pageCount, 20) << "legacy sparse assignments remain accessible";
        pages = {};
        for (size_t i = 0; i < emotes::kCatalog.size(); ++i)
            pages[i / 8][i % 8] = emotes::kCatalog[i].id;
        EXPECT_EQ(emotes::LoadPages(emotes::SavePages(pages)), pages) << "all pages survive restart";
        EXPECT_EQ(emotes::LoadPages(emotes::SavePages({})), emotes::Pages{})
            << "empty wheels survive restart";
    }

    TEST(Emote, Catalog) {
        using namespace emotes;
        EXPECT_EQ(kCatalog.size(), 151) << "150 new clips plus Wave";
        std::set<std::string_view> keys, packets;
        std::set<std::vector<float>> traces;
        std::string previous;
        const auto start = Playback::Time{};
        for (const auto& clip : kCatalog) {
            const auto name = str::Lower(std::string(clip.name));
            EXPECT_LT(previous, name) << "strict alphabetical order";
            ui::EmoteMenu menu;
            menu.query = std::string(clip.name);
            menu.Refilter();
            menu.selected = clip.id;
            EXPECT_GE(menu.Index(), 0) << "display name can be searched";
            previous = name;
            EXPECT_TRUE(keys.insert(clip.key).second) << "unique stable keys";
            EXPECT_TRUE(packets.insert(clip.packetId).second);
            auto upper = std::string(clip.packetId);
            for (auto& c : upper)
                if (c >= 'a' && c <= 'f')
                    c = static_cast<char>(c - 'a' + 'A');
            EXPECT_EQ(FindPacket(upper), &clip) << "case insensitive relayed UUID";
            auto event = std::string(kAnimationPrefix) + std::string(clip.key);
            EXPECT_EQ(FindAnimation(event, kController), &clip) << "exact animation bridge namespace";
            EXPECT_FALSE(FindAnimation(event, "other"));
            EXPECT_FALSE(FindAnimation(event + ".unknown", kController));
            EXPECT_EQ(Find(clip.id), &clip) << "catalog lookup";
            EXPECT_EQ(FindPacket(clip.packetId), &clip);
            EXPECT_EQ(LoadSlots(SaveSlots({clip.id}))[0], clip.id) << "slot round trip";
            const auto packet = bedrock::EmotePacketFor(8, clip);
            std::vector<uint8_t> bytes;
            net::WriteStream out(bytes);
            proto::Write(out, packet);
            net::ReadStream in(bytes.data(), bytes.size());
            proto::EmotePacket decoded;
            EXPECT_TRUE(proto::Read(in, decoded)) << "codec and remote lookup";
            EXPECT_FALSE(in.remaining());
            EXPECT_EQ(bedrock::RemoteEmote(decoded, 7), clip.id);
            EXPECT_EQ(decoded.emoteLengthTicks, clip.ticks);
            emotes::Playback player;
            EXPECT_TRUE(player.Start(clip.id, start)) << "bounded playback";
            EXPECT_FALSE(player.Active(start - 1ms));
            EXPECT_FALSE(player.Active(start + 50ms * clip.ticks));
            std::vector<float> trace;
            for (int frame = 0; frame <= 40; ++frame) {
                const auto pose = Sample(player, start + 50ms * clip.ticks * frame / 40);
                EXPECT_GE(pose.weight, 0) << "finite blend";
                EXPECT_LE(pose.weight, 1);
                if (frame == 0 || frame == 40)
                    EXPECT_FALSE(pose.weight) << "rest at both ends";
                for (const auto joint :
                     {pose.head, pose.body, pose.leftArm, pose.rightArm, pose.leftLeg, pose.rightLeg})
                    for (int axis = 0; axis < 3; ++axis) {
                        EXPECT_TRUE(std::isfinite(joint[axis])) << "finite pose";
                        trace.push_back(joint[axis]);
                    }
                trace.push_back(pose.rise);
            }
            EXPECT_TRUE(traces.insert(std::move(trace)).second) << "unique sampled motion";
        }
        EXPECT_FALSE(Find(Id::None)) << "reject unknown";
        EXPECT_FALSE(Find(static_cast<Id>(255)));
        EXPECT_FALSE(FindPacket("invalid"));
    }

    TEST(Emote, Packet) {
        constexpr uint64_t actor = (uint64_t{1} << 48) + 8;
        const auto wave = bedrock::EmotePacketFor(actor, emotes::kWave);
        std::vector<uint8_t> bytes;
        net::WriteStream out(bytes);
        proto::Write(out, wave);
        net::ReadStream in(bytes.data(), bytes.size());
        proto::EmotePacket received;
        EXPECT_TRUE(proto::Read(in, received)) << "packet round trip";
        EXPECT_FALSE(in.remaining());
        EXPECT_EQ(received.entityId, actor) << "stable Wave packet and no extra identities";
        EXPECT_EQ(received.emoteLengthTicks, 36);
        EXPECT_EQ(received.emoteId, "63695168-0bda-5316-9e71-eb64a405dd7d");
        EXPECT_EQ(received.flags, proto::EmotePacketFlags::MuteChat);
        EXPECT_TRUE(received.xuid.empty());
        EXPECT_TRUE(received.platformId.empty());
        EXPECT_EQ(bedrock::RemoteEmote(received, actor), emotes::Id::None) << "ignore self echo";
        EXPECT_EQ(bedrock::RemoteEmote(received, 0), emotes::Id::None) << "ignore before local spawn";
        received.flags = static_cast<proto::EmotePacketFlags>(3);
        received.emoteLengthTicks = UINT32_MAX;
        EXPECT_EQ(bedrock::RemoteEmote(received, 7), emotes::Id::Wave) << "server relay identifies Wave";
        received.emoteId += "x";
        EXPECT_EQ(bedrock::RemoteEmote(received, 7), emotes::Id::None) << "unknown emotes ignored";
        net::ReadStream truncated(bytes.data(), bytes.size() - 1);
        EXPECT_FALSE(proto::Read(truncated, received)) << "truncated packet rejected";
    }

    TEST(Emote, Playback) {
        SimClock::EnterVirtual();
        entity::EntityTracker tracker;
        tracker.SetSelf(7, "self");
        tracker.AddPlayer(8, 80, "remote", "Player", {}, 0, 0, 0, 0, "");
        tracker.AddEntity(9, 90, "minecraft:cow", {}, 0, 0, 0, 0, 1, 0, 0, 0);
        tracker.AddPlayer(11, 110, "java", "Player", {}, 0, 0, 0, 0, "", true);
        const auto start = SimClock::Now();
        const auto wave = emotes::Id::Wave;
        EXPECT_FALSE(tracker.StartRemoteEmote(11, wave)) << "Java actors never play a Bedrock emote";
        EXPECT_FALSE(tracker.StartRemoteEmote(7, wave)) << "ignore self, nonplayer and missing actors";
        EXPECT_FALSE(tracker.StartRemoteEmote(9, wave));
        EXPECT_FALSE(tracker.StartRemoteEmote(10, wave));
        EXPECT_TRUE(tracker.StartLocalEmote(wave)) << "independent playbacks";
        EXPECT_TRUE(tracker.StartRemoteEmote(8, wave));
        entity::Entity local, remote;
        tracker.CopyLocalPresentation(local);
        EXPECT_TRUE(tracker.Find(8, remote)) << "renderer snapshots contain the emote";
        EXPECT_TRUE(remote.emote.Active(start));
        EXPECT_TRUE(local.emote.Active(start));
        EXPECT_EQ(emotes::Sample(local.emote, start).weight, 0) << "smooth lift";
        EXPECT_EQ(emotes::Sample(remote.emote, start + 160ms).weight, .5f);
        EXPECT_EQ(emotes::Sample(remote.emote, start + 320ms).weight, 1);
        EXPECT_GT(emotes::Sample(local.emote, start + 610ms).rightArm.z,
                  emotes::Sample(remote.emote, start + 900ms).rightArm.z)
            << "arm swings back and forth";
        SimClock::Advance(1100);
        EXPECT_FALSE(tracker.StartLocalEmote(wave)) << "duplicates cannot restart an active emote";
        EXPECT_FALSE(tracker.StartRemoteEmote(8, wave));
        tracker.RemoveRuntime(8);
        tracker.AddPlayer(8, 81, "new", "Player", {}, 0, 0, 0, 0, "");
        EXPECT_TRUE(tracker.Find(8, remote)) << "no runtime ID reuse leak";
        EXPECT_FALSE(remote.emote.Active(SimClock::Now()));
        SimClock::Advance(700);
        EXPECT_EQ(emotes::Sample(local.emote, SimClock::Now()).weight, 0)
            << "local clip length controls expiry and permits replay";
        EXPECT_TRUE(tracker.StartLocalEmote(wave));
        tracker.Clear();
        tracker.CopyLocalPresentation(local);
        EXPECT_FALSE(local.emote.Active(SimClock::Now())) << "world clear ends playback";
        SimClock::ExitVirtual();
    }
}

TEST(Emote, WalkingAndKnockbackEndIt) {
    SimClock::EnterVirtual();
    entity::EntityTracker tracker;
    tracker.SetSelf(7, "self");
    tracker.AddPlayer(8, 80, "remote", "Player", {}, 0, 0, 0, 0, "");
    tracker.TickInterpolation();
    entity::Entity local, remote;
    const auto weights = [&] {
        tracker.CopyLocalPresentation(local);
        EXPECT_TRUE(tracker.Find(8, remote));
        const auto now = SimClock::Now();
        return std::pair{emotes::Sample(local.emote, now).weight, emotes::Sample(remote.emote, now).weight};
    };
    EXPECT_TRUE(tracker.StartLocalEmote(emotes::Id::Wave));
    EXPECT_TRUE(tracker.StartRemoteEmote(8, emotes::Id::Wave));
    SimClock::Advance(800);
    tracker.Move(8, {0.015, 2.7, -0.015}, 0, 90, 90, false, entity::EntityTracker::MoveKind::Lerp);
    tracker.TickInterpolation();
    tracker.MoveLocalEmote({0.019, 0.4, -0.019});
    SimClock::Advance(50);
    EXPECT_EQ(weights(), std::pair(1.f, 1.f)) << "turning, jumping and small shifts keep the emote";
    tracker.Move(8, {0.015, 2.7, 0.5}, 0, 90, 90, false, entity::EntityTracker::MoveKind::Lerp);
    tracker.TickInterpolation();
    tracker.MoveLocalEmote({-0.02, 0, 0});
    float last = 1;
    for (int step = 0; step < 24; ++step) {
        const auto [own, other] = weights();
        EXPECT_NEAR(own, std::max(0.f, 1 - step / 24.f), 0.001f);
        EXPECT_NEAR(other, own, 0.001f);
        EXPECT_LE(own, last);
        last = own;
        SimClock::Advance(100.0 / 24);
    }
    SimClock::Advance(1);
    EXPECT_FALSE(local.emote.Active(SimClock::Now()));
    EXPECT_TRUE(tracker.StartLocalEmote(emotes::Id::Wave)) << "a new emote starts from the beginning";
    EXPECT_EQ(weights().first, 0);
    SimClock::Advance(400);
    EXPECT_EQ(weights().first, 1);
    SimClock::ExitVirtual();
}

TEST(Emote, WheelLayout) {
    Layout(176, 136);
    Layout(436, 428);
    Layout(427, 240);
    Layout(240, 427);
    Layout(320, 180);
}
