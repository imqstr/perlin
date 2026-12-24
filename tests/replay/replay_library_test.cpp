#include "../support/TempDirectory.hpp"
#include "util/EnvVar.hpp"
#include "client/screen/screens/title/ReplayLibrary.hpp"
#include "client/systems/replay/ReplayFormat.hpp"
#include "client/ui/ReplayControls.hpp"
#include "client/ui/TextEdit.hpp"
#include "util/Paths.hpp"

#include <gmock/gmock.h>
#include "../support/SavedEnvironment.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace perlin;

namespace perlin::ui {
    std::string FormatReplayTime(double ms) {
        return std::to_string(static_cast<long long>(ms / 1000.0)) + "s";
    }

    TextEdit& TextEdit::Focused() {
        static TextEdit none;
        return none;
    }

    bool TextEdit::Apply(const InputManager::Typed&, std::string&, const TextLimits&) {
        return false;
    }
}

TEST(ReplayLibrary, ImportsAndSortsReplays) {
    const perlin::test::TempDirectory temporary;
    const auto& root = temporary.Path();
    std::error_code ec;
    const perlin::test::SavedEnvironment environment{"PERLIN_DATA_DIR"};
    perlin::env::Set("PERLIN_DATA_DIR", root.string().c_str());

    ui::TitleModel title;
    int invalidations = 0;
    std::vector<std::string> announced, opened, played;
    screen::ReplayLibrary library(screen::ReplayLibrary::Deps{title,
                                                              [&] {
                                                                  invalidations++;
                                                              },
                                                              [&](const std::string& url) {
                                                                  opened.push_back(url);
                                                              },
                                                              [&](const std::string& file) {
                                                                  played.push_back(file);
                                                              },
                                                              [&](const std::string& text) {
                                                                  announced.push_back(text);
                                                              }});

    library.Refresh();
    EXPECT_TRUE(title.replays.empty()) << "empty directory lists no replays";
    EXPECT_TRUE(fs::exists(replay::ReplayDirectory())) << "refresh creates the replay directory";

    const fs::path junk = root / "not_a_replay.bin";
    {
        std::ofstream out(junk, std::ios::binary);
        out << "this is not a zip archive";
    }
    EXPECT_FALSE(library.Import(junk.string())) << "importing a non-replay is rejected";
    EXPECT_EQ(title.replayMessage.rfind("Not a valid replay", 0), 0)
        << "rejection is reported on the title model";
    EXPECT_EQ(announced.size(), 1) << "rejection is announced once";

    const fs::path bogus = root / "missing.perlinreplay";
    EXPECT_FALSE(library.Import(bogus.string())) << "importing a missing file is rejected";
    EXPECT_EQ(announced.size(), 2) << "second rejection is announced";

    int copied = 0;
    for (const auto& e : fs::directory_iterator(replay::ReplayDirectory(), ec))
        if (e.path().extension() == replay::kExtension)
            copied++;
    EXPECT_EQ(copied, 0) << "rejected imports leave nothing in the library";

    EXPECT_FALSE(library.Click("no_such_control")) << "unknown hover is not consumed";
    EXPECT_TRUE(played.empty()) << "no playback or url open without a selection";
    EXPECT_TRUE(opened.empty());

    replay::Metadata meta;
    meta.name = "project";
    replay::Recorder recorder;
    std::string error;
    fs::create_directories(root / "work");
    const auto src = (root / "project.perlinreplay").string();
    EXPECT_TRUE(recorder.Start((root / "work").string(), meta, {}, error)) << "start replay fixture";
    constexpr uint32_t textPacketId = 9;
    recorder.Push(replay::Dir::ToClient, textPacketId, std::vector<uint8_t>(3, 1));
    EXPECT_TRUE(recorder.Stop(src, {}, error)) << "save replay fixture";
    const fs::path dir = replay::ReplayDirectory();
    EXPECT_TRUE(library.Import(src)) << "ordinary replay imports without media";
    EXPECT_FALSE(fs::exists(dir / "project.perlinreplay.media")) << "no empty sidecar";
    const fs::path media = src + ".media";
    fs::create_directories(media);
    std::ofstream(media / "clip.png") << "pixels";
    std::ofstream(media / "unused.png") << "unused";
    EXPECT_TRUE(replay::UpdateArchiveFile(src, "editor.json", R"({"media":[
        {"file":"clip.png","start":0,"end":500},
        {"file":"clip.png","start":500,"end":1000}]})",
                                          error))
        << "add repeated media";
    EXPECT_TRUE(library.Import(src)) << "import project with repeated clip";
    const auto imported = dir / "project_2.perlinreplay.media";
    std::string content;
    std::ifstream(imported / "clip.png") >> content;
    EXPECT_EQ(content, "pixels") << "renamed project keeps media";
    EXPECT_TRUE(fs::exists(dir / "project_2.perlinreplay"));
    EXPECT_FALSE(fs::exists(imported / "unused.png")) << "unreferenced files stay outside library";
    fs::create_directory(dir / "project_3.perlinreplay.media");
    EXPECT_TRUE(library.Import(src)) << "skip occupied media directory and keep source intact";
    EXPECT_TRUE(fs::exists(dir / "project_4.perlinreplay.media/clip.png"));
    fs::remove(media / "clip.png");
    EXPECT_FALSE(library.Import(src)) << "report missing clip";
    EXPECT_THAT(title.replayMessage, testing::HasSubstr("clip.png"));
    EXPECT_FALSE(fs::exists(dir / "project_5.perlinreplay")) << "failed import leaves no project";
    EXPECT_FALSE(fs::exists(dir / "project_5.perlinreplay.media"));

    const auto setMetadata = [&](const char* file, const char* name, const char* server, int created,
                                 unsigned durationMs) {
        const auto path = (dir / file).string();
        replay::Metadata entry;
        if (!replay::Reader::ReadMetadata(path, entry, nullptr, error))
            return false;
        entry.name = name;
        entry.server = server;
        entry.createdUnix = created;
        entry.durationMs = durationMs;
        return replay::UpdateArchiveFile(path, "metadata.json", entry.ToJson().Dump(2), error);
    };
    EXPECT_TRUE(setMetadata("project.perlinreplay", "Beta", "gamma", 100, 3000))
        << "set first replay metadata";
    EXPECT_TRUE(setMetadata("project_2.perlinreplay", "Alpha", "beta", 300, 2000))
        << "set second replay metadata";
    EXPECT_TRUE(setMetadata("project_4.perlinreplay", "Gamma", "alpha", 200, 1000))
        << "set third replay metadata";
    EXPECT_TRUE(library.Click(ui::kTitleReplays)) << "open replay library";
    EXPECT_EQ(title.replays.size(), 3) << "list only imported archives";
    if (title.replays.size() == 3) {
        EXPECT_EQ(title.replays.front().name, "Alpha") << "newest replay first";
        const auto selected = title.replays.front().file;
        library.Click(std::string(ui::kReplayRowPrefix) + "0");
        library.Click(ui::kReplaySort);
        EXPECT_EQ(title.replays.front().name, "Gamma") << "descending name";
        library.Click(ui::kReplaySort);
        EXPECT_EQ(title.replays.front().name, "Beta") << "descending server";
        library.Click(ui::kReplayDirection);
        EXPECT_EQ(title.replays.front().name, "Gamma") << "ascending server";
        library.Click(ui::kReplaySort);
        EXPECT_EQ(title.replays.front().durationMs, 1000) << "ascending duration";
        library.Click(ui::kReplaySort);
        EXPECT_TRUE(std::ranges::is_sorted(title.replays, {}, &ui::ReplayEntry::sizeBytes))
            << "ascending size";
        library.Click(ui::kReplaySort);
        EXPECT_EQ(title.replays.front().created, 100) << "return to ascending creation time";
        library.Click(ui::kReplayPlay);
        ASSERT_EQ(played.size(), 1) << "selection follows the file across sorts";
        EXPECT_EQ(played.front(), selected);
    }
    library.Click(ui::kReplayFolder);
    auto directory = replay::ReplayDirectory();
    std::ranges::replace(directory, '\\', '/');
    if (directory.starts_with('/'))
        directory.erase(0, 1);
    ASSERT_EQ(opened.size(), 1) << "open replay folder URL";
    EXPECT_EQ(opened.front(), "file:///" + directory);
}
