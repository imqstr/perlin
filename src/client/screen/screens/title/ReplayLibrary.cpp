#include "client/screen/screens/title/ReplayLibrary.hpp"
#include "client/systems/bindings/Keys.hpp"
#include "client/systems/replay/Timeline.hpp"
#include "client/ui/TextEdit.hpp"
#include "client/systems/replay/ReplayController.hpp"
#include "client/ui/ReplayControls.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <set>
#include <string_view>
#include <vector>

namespace perlin::screen {
    namespace fs = std::filesystem;
    using Clock = std::chrono::steady_clock;

    namespace {
        constexpr auto kDoubleClickWindow = std::chrono::milliseconds(400);

        enum class ReplaySort { Created, Name, Server, Duration, Size, Count };

        bool ReplayLess(const ui::ReplayEntry& left, const ui::ReplayEntry& right, ReplaySort sort) {
            switch (sort) {
            case ReplaySort::Name:
                return left.name < right.name;
            case ReplaySort::Server:
                // The displayed server line also includes the player and game version.
                return left.line2 < right.line2;
            case ReplaySort::Duration:
                return left.durationMs < right.durationMs;
            case ReplaySort::Size:
                return left.sizeBytes < right.sizeBytes;
            default:
                return left.created < right.created;
            }
        }

        const ui::ReplayEntry* SelectedReplay(const ui::TitleModel& title) {
            if (title.replaySelected < 0 || title.replaySelected >= static_cast<int>(title.replays.size()))
                return nullptr;
            return &title.replays[static_cast<size_t>(title.replaySelected)];
        }

        std::string SizeText(uintmax_t bytes) {
            char buf[48];
            if (bytes >= (1u << 30))
                std::snprintf(buf, sizeof buf, "%.1f GB", static_cast<double>(bytes) / (1u << 30));
            else if (bytes >= (1u << 20))
                std::snprintf(buf, sizeof buf, "%.1f MB", static_cast<double>(bytes) / (1u << 20));
            else
                std::snprintf(buf, sizeof buf, "%.0f KB", static_cast<double>(bytes) / 1024.0);
            return buf;
        }

        std::string DateText(long long unixTime) {
            if (unixTime <= 0)
                return "unknown date";
            const std::time_t t = static_cast<std::time_t>(unixTime);
            std::tm tmv{};
#ifdef _WIN32
            localtime_s(&tmv, &t);
#else
            localtime_r(&t, &tmv);
#endif
            char buf[64];
            std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M", &tmv);
            return buf;
        }
    }

    void ReplayLibrary::Refresh() {
        std::error_code ec;
        fs::create_directories(replay::ReplayDirectory(), ec);
        if (!recoveryChecked) {
            recoveryChecked = true;
            std::string recovered;
            if (replay::ReplayController::RecoverInterrupted(recovered))
                deps.title.replayMessage = "Recovered an interrupted recording";
        }
        std::vector<ui::ReplayEntry> list;
        for (const auto& file : fs::directory_iterator(replay::ReplayDirectory(), ec)) {
            if (!file.is_regular_file(ec) || file.path().extension() != replay::kExtension)
                continue;
            const std::string key = file.path().string();
            CachedMeta& cached = metaCache[key];
            const auto mtime = file.last_write_time(ec);
            const uintmax_t size = file.file_size(ec);
            if (cached.mtime != mtime || cached.size != size || (!cached.ok && cached.error.empty())) {
                cached = CachedMeta{};
                cached.mtime = mtime;
                cached.size = size;
                cached.ok = replay::Reader::ReadMetadata(key, cached.meta, nullptr, cached.error);
            }
            ui::ReplayEntry entry;
            entry.file = key;
            entry.sizeBytes = static_cast<long long>(size);
            if (cached.ok) {
                entry.name = cached.meta.name.empty() ? file.path().stem().string() : cached.meta.name;
                entry.created = cached.meta.createdUnix;
                entry.durationMs = cached.meta.durationMs;
                entry.line1 = ui::FormatReplayTime(cached.meta.durationMs) + "  -  " +
                              DateText(cached.meta.createdUnix) + "  -  " + SizeText(size);
                entry.line2 =
                    (cached.meta.server.empty() ? std::string("unknown server") : cached.meta.server) +
                    "  -  " + cached.meta.playerName +
                    (cached.meta.gameVersion.empty() ? std::string() : "  -  " + cached.meta.gameVersion);
            } else {
                entry.name = file.path().stem().string();
                entry.broken = true;
                entry.line1 = "Can't open: " + cached.error;
                entry.line2 = file.path().filename().string();
            }
            list.push_back(std::move(entry));
        }
        const auto sort = static_cast<ReplaySort>(deps.title.replaySort);
        const bool descending = deps.title.replaySortDesc;
        std::ranges::stable_sort(
            list, [sort, descending](const ui::ReplayEntry& left, const ui::ReplayEntry& right) {
                return descending ? ReplayLess(right, left, sort) : ReplayLess(left, right, sort);
            });
        std::string selected;
        if (const auto* entry = SelectedReplay(deps.title))
            selected = entry->file;
        deps.title.replays = std::move(list);
        deps.title.replaySelected = -1;
        for (size_t i = 0; i < deps.title.replays.size(); i++)
            if (deps.title.replays[i].file == selected)
                deps.title.replaySelected = static_cast<int>(i);
        deps.invalidate();
    }

    bool ReplayLibrary::Typed(const InputManager::Typed& t) {
        const int key = t.key;
        const bool character = t.character;
        if (deps.title.page == ui::TitlePage::ReplayRename) {
            if (!character && key == Key::Enter)
                Click(ui::kReplayRenameOk);
            else
                ui::TextEdit::Focused().Apply(t, deps.title.replayName, ui::TextLimits{.maxBytes = 60});
            return true;
        }
        if (deps.title.page == ui::TitlePage::Replays) {
            const int count = static_cast<int>(deps.title.replays.size());
            if (!character && key == Key::Enter) {
                Click(ui::kReplayPlay);
            } else if (!character && key == Key::Down && count) {
                deps.title.replaySelected = std::min(count - 1, deps.title.replaySelected + 1);
            } else if (!character && key == Key::Up && count) {
                deps.title.replaySelected = std::max(0, deps.title.replaySelected - 1);
            } else if (!character && key == Key::Delete && deps.title.replaySelected >= 0) {
                deps.title.page = ui::TitlePage::ReplayDelete;
            }
            return true;
        }
        return deps.title.page == ui::TitlePage::ReplayDelete;
    }

    bool ReplayLibrary::Click(const std::string& hover) {
        const auto now = Clock::now();
        if (hover == ui::kTitleReplays) {
            deps.title.page = ui::TitlePage::Replays;
            deps.title.replayMessage.clear();
            deps.title.replaySelected = -1;
            deps.title.replayScroll = 0;
            Refresh();
            return true;
        }
        if (deps.title.page != ui::TitlePage::Replays && deps.title.page != ui::TitlePage::ReplayRename &&
            deps.title.page != ui::TitlePage::ReplayDelete)
            return false;
        constexpr std::string_view rowPrefix = ui::kReplayRowPrefix;
        if (hover.starts_with(rowPrefix)) {
            const int row = std::atoi(hover.c_str() + rowPrefix.size());
            deps.title.replaySelected = row;
            if (row == clickRow && now - clickAt < kDoubleClickWindow)
                Click(ui::kReplayPlay);
            clickRow = row;
            clickAt = now;
            return true;
        }
        if (hover == ui::kReplayPlay) {
            if (const ui::ReplayEntry* e = SelectedReplay(deps.title); e && !e->broken)
                deps.play(e->file);
            return true;
        }
        if (hover == ui::kReplayDone) {
            deps.title.page = ui::TitlePage::Main;
            return true;
        }
        if (hover == ui::kReplayFolder) {
            std::error_code ec;
            fs::create_directories(replay::ReplayDirectory(), ec);
            std::string p = replay::ReplayDirectory();
            std::replace(p.begin(), p.end(), '\\', '/');
            deps.openUrl("file:///" + (!p.empty() && p[0] == '/' ? p.substr(1) : p));
            return true;
        }
        if (hover == ui::kReplaySort) {
            deps.title.replaySort = (deps.title.replaySort + 1) % static_cast<int>(ReplaySort::Count);
            Refresh();
            return true;
        }
        if (hover == ui::kReplayDirection) {
            deps.title.replaySortDesc = !deps.title.replaySortDesc;
            Refresh();
            return true;
        }
        if (hover == ui::kReplayRename) {
            if (const ui::ReplayEntry* e = SelectedReplay(deps.title)) {
                deps.title.replayName = e->name;
                deps.title.page = ui::TitlePage::ReplayRename;
            }
            return true;
        }
        if (hover == ui::kReplayDelete) {
            if (SelectedReplay(deps.title))
                deps.title.page = ui::TitlePage::ReplayDelete;
            return true;
        }
        if (hover == ui::kReplayDialogCancel) {
            deps.title.page = ui::TitlePage::Replays;
            return true;
        }
        if (hover == ui::kReplayRenameOk) {
            if (const ui::ReplayEntry* e = SelectedReplay(deps.title)) {
                replay::Metadata meta;
                std::string error;
                const std::string file = e->file;
                if (replay::Reader::ReadMetadata(file, meta, nullptr, error)) {
                    meta.name = deps.title.replayName.empty() ? meta.name : deps.title.replayName;
                    if (replay::UpdateArchiveFile(file, "metadata.json", meta.ToJson().Dump(2), error))
                        deps.title.replayMessage = "Saved";
                    else
                        deps.title.replayMessage = "Could not save: " + error;
                } else {
                    deps.title.replayMessage = "Could not read the replay: " + error;
                }
                metaCache.erase(file);
            }
            deps.title.page = ui::TitlePage::Replays;
            Refresh();
            return true;
        }
        if (hover == ui::kReplayDeleteOk) {
            if (const ui::ReplayEntry* e = SelectedReplay(deps.title)) {
                std::error_code ec;
                fs::remove(e->file, ec);
                metaCache.erase(e->file);
                deps.title.replayMessage = ec ? "Could not delete: " + ec.message() : "Deleted";
            }
            deps.title.replaySelected = -1;
            deps.title.page = ui::TitlePage::Replays;
            Refresh();
            return true;
        }
        return false;
    }

    bool ReplayLibrary::Import(const std::string& source) {
        std::error_code ec;
        const auto reject = [&](const std::string& message) {
            deps.title.replayMessage = message;
            deps.announce("\xC2\xA7"
                          "c" +
                          message);
            return false;
        };
        replay::Reader reader;
        std::string error;
        if (!reader.Open(source, error))
            return reject("Not a valid replay: " + error);
        const auto editor = reader.ReadFile("editor.json");
        replay::Timeline timeline;
        if (!editor.empty() && !replay::Timeline::FromJson(editor, timeline))
            return reject("Could not import: invalid editor timeline");

        const fs::path directory = replay::ReplayDirectory();
        fs::create_directories(directory, ec);
        if (ec)
            return reject("Could not import: " + ec.message());
        const auto stem = replay::SafeFileName(fs::path(source).stem().string());
        fs::path dest, media;
        for (int n = 1;; ++n) {
            dest = directory / (stem + (n == 1 ? "" : "_" + std::to_string(n)) + replay::kExtension);
            media = dest.string() + ".media";
            if (fs::exists(dest, ec))
                continue;
            if (ec)
                return reject("Could not import: " + ec.message());
            if (!fs::exists(media, ec))
                break;
        }
        if (ec)
            return reject("Could not import: " + ec.message());

        // Publish the archive only once all referenced clips are in place.
        std::set<std::string> files;
        for (const auto& clip : timeline.media)
            files.insert(clip.file);
        if (!files.empty() && !fs::create_directory(media, ec))
            return reject("Could not create replay media directory");
        const auto rollback = [&](const std::string& message) {
            if (!files.empty())
                fs::remove_all(media, ec);
            return reject("Could not import: " + message);
        };
        for (const auto& file : files) {
            const auto from = fs::path(source + ".media") / file;
            if (!fs::is_regular_file(fs::symlink_status(from, ec)) ||
                !fs::copy_file(from, media / file, fs::copy_options::none, ec))
                return rollback("cannot copy media " + file);
        }
        if (!fs::copy_file(source, dest, fs::copy_options::none, ec))
            return rollback(ec.message());
        deps.title.replayMessage = "Imported " + dest.filename().string();
        deps.announce("\xC2\xA7"
                      "aImported replay " +
                      dest.filename().string());
        if (deps.title.page == ui::TitlePage::Replays)
            Refresh();
        return true;
    }
}
