#include "util/EnvVar.hpp"
#include "client/screen/screens/title/ReplayLibrary.hpp"
#include "client/systems/replay/ReplayFormat.hpp"
#include "client/ui/ReplayControls.hpp"
#include "client/ui/TextEdit.hpp"
#include "util/Paths.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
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

namespace {
    int failures = 0;

    void Check(bool ok, const char* what) {
        if (!ok) {
            std::fprintf(stderr, "FAIL: %s\n", what);
            failures++;
        }
    }
}

int main() {
    const fs::path root = fs::temp_directory_path() / "perlin_replay_library_test";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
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
    Check(title.replays.empty(), "empty directory lists no replays");
    Check(fs::exists(replay::ReplayDirectory()), "refresh creates the replay directory");

    const fs::path junk = root / "not_a_replay.bin";
    {
        std::ofstream out(junk, std::ios::binary);
        out << "this is not a zip archive";
    }
    Check(!library.Import(junk.string()), "importing a non-replay is rejected");
    Check(title.replayMessage.rfind("Not a valid replay", 0) == 0,
          "rejection is reported on the title model");
    Check(announced.size() == 1, "rejection is announced once");

    const fs::path bogus = root / "missing.perlinreplay";
    Check(!library.Import(bogus.string()), "importing a missing file is rejected");
    Check(announced.size() == 2, "second rejection is announced");

    int copied = 0;
    for (const auto& e : fs::directory_iterator(replay::ReplayDirectory(), ec))
        if (e.path().extension() == replay::kExtension)
            copied++;
    Check(copied == 0, "rejected imports leave nothing in the library");

    Check(!library.Click("no_such_control"), "unknown hover is not consumed");
    Check(played.empty() && opened.empty(), "no playback or url open without a selection");

    replay::Metadata meta;
    meta.name = "project";
    replay::Recorder recorder;
    std::string error;
    fs::create_directories(root / "work");
    const auto src = (root / "project.perlinreplay").string();
    Check(recorder.Start((root / "work").string(), meta, {}, error), "start replay fixture");
    constexpr uint32_t textPacketId = 9;
    recorder.Push(replay::Dir::ToClient, textPacketId, std::vector<uint8_t>(3, 1));
    Check(recorder.Stop(src, {}, error), "save replay fixture");
    const fs::path dir = replay::ReplayDirectory();
    Check(library.Import(src), "ordinary replay imports without media");
    Check(!fs::exists(dir / "project.perlinreplay.media"), "no empty sidecar");
    const fs::path media = src + ".media";
    fs::create_directories(media);
    std::ofstream(media / "clip.png") << "pixels";
    std::ofstream(media / "unused.png") << "unused";
    Check(replay::UpdateArchiveFile(src, "editor.json", R"({"media":[
        {"file":"clip.png","start":0,"end":500},
        {"file":"clip.png","start":500,"end":1000}]})",
                                    error),
          "add repeated media");
    Check(library.Import(src), "import project with repeated clip");
    const auto imported = dir / "project_2.perlinreplay.media";
    std::string content;
    std::ifstream(imported / "clip.png") >> content;
    Check(content == "pixels" && fs::exists(dir / "project_2.perlinreplay"), "renamed project keeps media");
    Check(!fs::exists(imported / "unused.png"), "unreferenced files stay outside library");
    fs::create_directory(dir / "project_3.perlinreplay.media");
    Check(library.Import(src) && fs::exists(dir / "project_4.perlinreplay.media/clip.png"),
          "skip occupied media directory and keep source intact");
    fs::remove(media / "clip.png");
    Check(!library.Import(src) && title.replayMessage.find("clip.png") != std::string::npos,
          "report missing clip");
    Check(!fs::exists(dir / "project_5.perlinreplay") && !fs::exists(dir / "project_5.perlinreplay.media"),
          "failed import leaves no project");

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
    Check(setMetadata("project.perlinreplay", "Beta", "gamma", 100, 3000), "set first replay metadata");
    Check(setMetadata("project_2.perlinreplay", "Alpha", "beta", 300, 2000), "set second replay metadata");
    Check(setMetadata("project_4.perlinreplay", "Gamma", "alpha", 200, 1000), "set third replay metadata");
    Check(library.Click(ui::kTitleReplays), "open replay library");
    Check(title.replays.size() == 3, "list only imported archives");
    if (title.replays.size() == 3) {
        Check(title.replays.front().name == "Alpha", "newest replay first");
        const auto selected = title.replays.front().file;
        library.Click(std::string(ui::kReplayRowPrefix) + "0");
        library.Click(ui::kReplaySort);
        Check(title.replays.front().name == "Gamma", "descending name");
        library.Click(ui::kReplaySort);
        Check(title.replays.front().name == "Beta", "descending server");
        library.Click(ui::kReplayDirection);
        Check(title.replays.front().name == "Gamma", "ascending server");
        library.Click(ui::kReplaySort);
        Check(title.replays.front().durationMs == 1000, "ascending duration");
        library.Click(ui::kReplaySort);
        Check(std::ranges::is_sorted(title.replays, {}, &ui::ReplayEntry::sizeBytes), "ascending size");
        library.Click(ui::kReplaySort);
        Check(title.replays.front().created == 100, "return to ascending creation time");
        library.Click(ui::kReplayPlay);
        Check(played.size() == 1 && played.front() == selected, "selection follows the file across sorts");
    }
    library.Click(ui::kReplayFolder);
    auto directory = replay::ReplayDirectory();
    std::ranges::replace(directory, '\\', '/');
    if (directory.starts_with('/'))
        directory.erase(0, 1);
    Check(opened.size() == 1 && opened.front() == "file:///" + directory, "open replay folder URL");

    fs::remove_all(root, ec);
    if (failures == 0)
        std::puts("replay_library_test: ok");
    return failures == 0 ? 0 : 1;
}
