#include "client/screen/screens/EmoteWheel.hpp"
#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/multiplayer/bedrock/Emote.hpp"

#include <chrono>
#include <cstdio>
#include <set>
#include <array>
#include <cmath>
#include "util/Strings.hpp"

using namespace perlin;
using namespace std::chrono_literals;

namespace {
    int failures = 0;

    void Check(bool ok, const char* message) {
        if (!ok) {
            std::fprintf(stderr, "FAIL: %s\n", message);
            ++failures;
        }
    }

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
        Check(ui::SceneHasId(doc, "emote.wave") && ui::SceneHasText(doc, "Wave"), "active hover");
        Check(ui::SceneHasId(doc, "emote.browse"), "browse button is in the wheel");
        for (int i = 0; i < 8; ++i) {
            const auto box = wheel.slots[i];
            Check(inside(box) && ui::SceneHasText(doc, std::to_string(i + 1)), "numbered slots fit");
            Check((hit(box).part == Part::Slot) == (i == 0), "unused slots are inert");
            Check(!wheel.browse.Contains(box.MidX(), box.y) &&
                      !box.Contains(wheel.browse.MidX(), wheel.browse.y + wheel.browse.h - 1),
                  "browse clears slot 7");
            Check(inside(wheel.assignments[i]), "assignment grid fits");
        }
        Check(inside(wheel.Card(0, 0)) && inside(wheel.clear) && inside(wheel.done), "gallery fits");
        Check(menu.Activate(hit(wheel.browse), assigned) == Id::None && menu.browsing, "open gallery");
        Check(inside(wheel.search) && hit(wheel.search).part == Part::Search, "search field fits");
        Check(menu.Count() == static_cast<int>(emotes::kCatalog.size()), "catalog visible before search");
        Check(hit(wheel.Thumb(menu)).part == Part::Scrollbar, "thumb is draggable");
        menu.Navigate(wheel.visibleRows, wheel.visibleRows);
        Check(menu.Index() == wheel.visibleRows && menu.scroll > 0, "Page Down from the initial list");
        menu.Refilter();
        menu.scroll = wheel.DragScroll(menu, wheel.track.y + wheel.track.h, 0);
        Check(menu.scroll == wheel.MaxScroll(menu), "scroll to bottom");
        const int last = menu.Count() - 1;
        const auto lastBox = wheel.Card(last, menu.scroll);
        Check(inside(lastBox) && hit(lastBox).index == last, "bottom row hit");
        Check(wheel.Preview(last, true, menu.scroll).w > 0 && !wheel.Preview(0, true, menu.scroll).w,
              "only visible rows have previews");
        Check(ui::SceneHasText(wheel.Build(menu, assigned, {}), "Zombie"), "last row is painted");
        menu.Activate(hit(wheel.search), assigned);
        Check(menu.searching, "focus search");
        menu.query = "not in list";
        menu.Refilter();
        Check(!menu.Count() && !menu.scroll && !wheel.MaxScroll(menu) &&
                  ui::SceneHasText(wheel.Build(menu, assigned, {}), "No matches") &&
                  hit(wheel.Card(0, 0)).part == Part::None,
              "empty search cannot select hidden clips");
        menu.Activate(hit(wheel.reset), assigned);
        Check(menu.query.empty() && menu.Count() > 150 && menu.searching, "clear query");
        menu.query = "  AiR Gui  ";
        menu.Refilter();
        Check(menu.Count() == 1 && menu.At(0)->id == Id::AirGuitar && !menu.At(1), "case insensitive search");
        menu.Activate(hit(wheel.Card(0, 0)), assigned);
        Check(menu.selected == Id::AirGuitar && !menu.searching, "select filtered card");
        menu.query = "wave";
        menu.Refilter();
        Check(menu.Count() == 2 && menu.At(0)->id == Id::DoubleWave && menu.At(1)->id == Id::Wave,
              "all matching rows remain sorted");
        menu.Navigate(1, wheel.visibleRows);
        menu.Navigate(1, wheel.visibleRows);
        Check(menu.selected == Id::Wave, "navigate filtered results");
        const auto gallery = wheel.Build(menu, assigned, {});
        Check(ui::SceneHasId(gallery, "emote.card.wave") && ui::SceneHasText(gallery, "Wave"),
              "library lists Wave");
        Check(menu.Activate(hit(wheel.Card(1, 0)), assigned) == Id::None && menu.selected == Id::Wave,
              "select without playing");
        for (int i = 0; i < 8; ++i) {
            Check(menu.Activate(hit(wheel.assignments[i]), assigned) == Id::None, "assign without playing");
            Check(assigned[i] == Id::Wave && std::ranges::count(assigned, Id::Wave) == 1, "move to any slot");
        }
        Check(emotes::LoadSlots(emotes::SaveSlots(assigned)) == assigned, "persist moved slot");
        menu.Activate(hit(wheel.clear), assigned);
        Check(emotes::LoadSlots(emotes::SaveSlots(assigned)) == emotes::Slots{},
              "empty wheel stays empty after load");
        menu.Activate(hit(wheel.done), assigned);
        Check(!menu.browsing && hit(wheel.slots[7]).part == Part::None, "cleared slot cannot play");
        menu.Activate(hit(wheel.browse), assigned);
        menu.query = "wave";
        menu.Refilter();
        Check(ui::SceneHasId(wheel.Build(menu, assigned, {}), "emote.card.wave"),
              "unequipped Wave is still available");
        menu.Activate(hit(wheel.Card(1, 0)), assigned);
        menu.Activate(hit(wheel.assignments[5]), assigned);
        menu.Activate(hit(wheel.done), assigned);
        Check(menu.Activate(hit(wheel.slots[5]), assigned) == Id::Wave &&
                  menu.Activate({Part::Slot, 0}, assigned) == Id::None,
              "new assignment plays");
        Check(emotes::LoadSlots({"unknown", "wave", "wave"}) == emotes::Slots{Id::None, Id::Wave},
              "skip missing and duplicate clips");
    }

    void Pages() {
        using Part = ui::EmotePart;
        using Id = emotes::Id;
        auto pages = emotes::LoadPages({"wave", "", "robot"});
        Check(pages[0][2] == Id::Robot && pages.back() == emotes::Slots{},
              "legacy settings stay on page one");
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
        Check(menu.page == 0 && menu.pageCount == 1, "locked wheel ignores arrows and scroll");
        for (int i = 0; i < 7; ++i)
            pages[0][i] = emotes::kCatalog[i + 10].id;
        pages[0][0] = Id::Wave;
        menu.SyncPages(pages);
        Check(menu.pageCount == 1, "seven slots stay on one wheel");
        pages[0][7] = Id::Robot;
        menu.SyncPages(pages);
        click(wheel.prev);
        Check(menu.page == 1 && menu.pageCount == 2, "eighth slot unlocks one more wheel");
        click(wheel.browse);
        menu.query = "guitar";
        menu.Refilter();
        click(wheel.Card(0, 0));
        click(wheel.assignments[7]);
        click(wheel.galleryNext);
        Check(menu.page == 0 && menu.selected == Id::AirGuitar && menu.Count() == 1,
              "keep selection and search");
        click(wheel.assignments[3]);
        click(wheel.galleryPrev);
        click(wheel.done);
        Check(click(wheel.slots[7]) == Id::AirGuitar && !menu.browsing, "play on the chosen page");
        click(wheel.next);
        Check(click(wheel.slots[0]) == Id::Wave && click(wheel.slots[3]) == Id::AirGuitar,
              "independent pages");
        pages[0][0] = Id::None;
        menu.SyncPages(pages);
        Check(menu.pageCount == 2, "preserve populated later wheels");
        pages[1] = {};
        menu.SyncPages(pages);
        Check(menu.pageCount == 1 && !menu.page, "relock unused trailing wheel");
        pages.back()[3] = Id::Wave;
        menu.SyncPages(pages);
        Check(menu.pageCount == 20, "legacy sparse assignments remain accessible");
        pages = {};
        for (size_t i = 0; i < emotes::kCatalog.size(); ++i)
            pages[i / 8][i % 8] = emotes::kCatalog[i].id;
        Check(emotes::LoadPages(emotes::SavePages(pages)) == pages, "all pages survive restart");
        Check(emotes::LoadPages(emotes::SavePages({})) == emotes::Pages{}, "empty wheels survive restart");
    }

    void Catalog() {
        using namespace emotes;
        Check(kCatalog.size() == 151, "150 new clips plus Wave");
        std::set<std::string_view> keys, packets;
        std::set<std::vector<float>> traces;
        std::string previous;
        const auto start = Playback::Time{};
        for (const auto& clip : kCatalog) {
            const auto name = str::Lower(std::string(clip.name));
            Check(previous < name, "strict alphabetical order");
            ui::EmoteMenu menu;
            menu.query = std::string(clip.name);
            menu.Refilter();
            menu.selected = clip.id;
            Check(menu.Index() >= 0, "display name can be searched");
            previous = name;
            Check(keys.insert(clip.key).second && packets.insert(clip.packetId).second, "unique stable keys");
            auto upper = std::string(clip.packetId);
            for (auto& c : upper)
                if (c >= 'a' && c <= 'f')
                    c = static_cast<char>(c - 'a' + 'A');
            Check(FindPacket(upper) == &clip, "case insensitive relayed UUID");
            auto event = std::string(kAnimationPrefix) + std::string(clip.key);
            Check(FindAnimation(event, kController) == &clip && !FindAnimation(event, "other") &&
                      !FindAnimation(event + ".unknown", kController),
                  "exact animation bridge namespace");
            Check(Find(clip.id) == &clip && FindPacket(clip.packetId) == &clip, "catalog lookup");
            Check(LoadSlots(SaveSlots({clip.id}))[0] == clip.id, "slot round trip");
            const auto packet = bedrock::EmotePacketFor(8, clip);
            std::vector<uint8_t> bytes;
            net::WriteStream out(bytes);
            proto::Write(out, packet);
            net::ReadStream in(bytes.data(), bytes.size());
            proto::EmotePacket decoded;
            Check(proto::Read(in, decoded) && !in.remaining() &&
                      bedrock::RemoteEmote(decoded, 7) == clip.id && decoded.emoteLengthTicks == clip.ticks,
                  "codec and remote lookup");
            emotes::Playback player;
            Check(player.Start(clip.id, start) && !player.Active(start - 1ms) &&
                      !player.Active(start + 50ms * clip.ticks),
                  "bounded playback");
            std::vector<float> trace;
            for (int frame = 0; frame <= 40; ++frame) {
                const auto pose = Sample(player, start + 50ms * clip.ticks * frame / 40);
                Check(pose.weight >= 0 && pose.weight <= 1, "finite blend");
                if (frame == 0 || frame == 40)
                    Check(!pose.weight, "rest at both ends");
                for (const auto joint :
                     {pose.head, pose.body, pose.leftArm, pose.rightArm, pose.leftLeg, pose.rightLeg})
                    for (int axis = 0; axis < 3; ++axis) {
                        Check(std::isfinite(joint[axis]), "finite pose");
                        trace.push_back(joint[axis]);
                    }
                trace.push_back(pose.rise);
            }
            Check(traces.insert(std::move(trace)).second, "unique sampled motion");
        }
        Check(!Find(Id::None) && !Find(static_cast<Id>(255)) && !FindPacket("invalid"), "reject unknown");
    }

    void Packet() {
        constexpr uint64_t actor = (uint64_t{1} << 48) + 8;
        const auto wave = bedrock::EmotePacketFor(actor, emotes::kWave);
        std::vector<uint8_t> bytes;
        net::WriteStream out(bytes);
        proto::Write(out, wave);
        net::ReadStream in(bytes.data(), bytes.size());
        proto::EmotePacket received;
        Check(proto::Read(in, received) && !in.remaining(), "packet round trip");
        Check(received.entityId == actor && received.emoteLengthTicks == 36 &&
                  received.emoteId == "63695168-0bda-5316-9e71-eb64a405dd7d" &&
                  received.flags == proto::EmotePacketFlags::MuteChat && received.xuid.empty() &&
                  received.platformId.empty(),
              "stable Wave packet and no extra identities");
        Check(bedrock::RemoteEmote(received, actor) == emotes::Id::None, "ignore self echo");
        Check(bedrock::RemoteEmote(received, 0) == emotes::Id::None, "ignore before local spawn");
        received.flags = static_cast<proto::EmotePacketFlags>(3);
        received.emoteLengthTicks = UINT32_MAX;
        Check(bedrock::RemoteEmote(received, 7) == emotes::Id::Wave, "server relay identifies Wave");
        received.emoteId += "x";
        Check(bedrock::RemoteEmote(received, 7) == emotes::Id::None, "unknown emotes ignored");
        net::ReadStream truncated(bytes.data(), bytes.size() - 1);
        Check(!proto::Read(truncated, received), "truncated packet rejected");
    }

    void Playback() {
        SimClock::EnterVirtual();
        entity::EntityTracker tracker;
        tracker.SetSelf(7, "self");
        tracker.AddPlayer(8, 80, "remote", "Player", {}, 0, 0, 0, 0, "");
        tracker.AddEntity(9, 90, "minecraft:cow", {}, 0, 0, 0, 0, 1, 0, 0, 0);
        tracker.AddPlayer(11, 110, "java", "Player", {}, 0, 0, 0, 0, "", true);
        const auto start = SimClock::Now();
        const auto wave = emotes::Id::Wave;
        Check(!tracker.StartRemoteEmote(11, wave), "Java actors never play a Bedrock emote");
        Check(!tracker.StartRemoteEmote(7, wave) && !tracker.StartRemoteEmote(9, wave) &&
                  !tracker.StartRemoteEmote(10, wave),
              "ignore self, nonplayer and missing actors");
        Check(tracker.StartLocalEmote(wave) && tracker.StartRemoteEmote(8, wave), "independent playbacks");
        entity::Entity local, remote;
        tracker.CopyLocalPresentation(local);
        Check(tracker.Find(8, remote) && remote.emote.Active(start) && local.emote.Active(start),
              "renderer snapshots contain the emote");
        Check(emotes::Sample(local.emote, start).weight == 0 &&
                  emotes::Sample(remote.emote, start + 160ms).weight == .5f &&
                  emotes::Sample(remote.emote, start + 320ms).weight == 1,
              "smooth lift");
        Check(emotes::Sample(local.emote, start + 610ms).rightArm.z >
                  emotes::Sample(remote.emote, start + 900ms).rightArm.z,
              "arm swings back and forth");
        SimClock::Advance(1100);
        Check(!tracker.StartLocalEmote(wave) && !tracker.StartRemoteEmote(8, wave),
              "duplicates cannot restart an active emote");
        tracker.RemoveRuntime(8);
        tracker.AddPlayer(8, 81, "new", "Player", {}, 0, 0, 0, 0, "");
        Check(tracker.Find(8, remote) && !remote.emote.Active(SimClock::Now()), "no runtime ID reuse leak");
        SimClock::Advance(700);
        Check(emotes::Sample(local.emote, SimClock::Now()).weight == 0 && tracker.StartLocalEmote(wave),
              "local clip length controls expiry and permits replay");
        tracker.Clear();
        tracker.CopyLocalPresentation(local);
        Check(!local.emote.Active(SimClock::Now()), "world clear ends playback");
        SimClock::ExitVirtual();
    }
}

int main() {
    Layout(176, 136);
    Layout(436, 428);
    Layout(427, 240);
    Layout(240, 427);
    Layout(320, 180);
    Pages();
    Catalog();
    Packet();
    Playback();
    return failures != 0;
}
