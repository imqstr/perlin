#include "client/systems/replay/ReplayController.hpp"
#include "client/systems/replay/ReplayPose.hpp"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <string_view>
#include <cstdlib>
#include <utility>
#include "util/Log.hpp"
#include "util/FileIo.hpp"

namespace perlin::replay {
    namespace fs = std::filesystem;

    namespace {
        enum class TimestampUse { Filename, Title };

        std::string LocalTimestamp(TimestampUse use) {
            const std::time_t now = std::time(nullptr);
            std::tm local{};
#ifdef _WIN32
            localtime_s(&local, &now);
#else
            localtime_r(&now, &local);
#endif
            char buffer[64];
            const char* format = use == TimestampUse::Filename ? "%Y-%m-%d_%H-%M-%S" : "%Y-%m-%d %H:%M:%S";
            std::strftime(buffer, sizeof buffer, format, &local);
            return buffer;
        }

        constexpr std::string_view kChunkPrefix = "chunk_";
        constexpr size_t kSnapshotByteLimit = 160u << 20;

        std::string WorkDir() {
            return ReplayDirectory() + "/.recording";
        }
    }

    void ReplayController::SessionSnapshot(const SnapshotSink& sink) const {
        javaCache ? javaCache->Snapshot(sink) : cache.Snapshot(sink);
    }

    ReplayController::Tap ReplayController::NewSessionTap(std::unique_ptr<SessionCache> sessionCache) {
        std::lock_guard lock(tapGate);
        const uint64_t sessionGeneration = ++generation;
        cache.Reset();
        javaCache = std::move(sessionCache);
        return [this, sessionGeneration](int source, uint32_t id, const std::vector<uint8_t>& body) {
            std::lock_guard lock(tapGate);
            if (generation.load() != sessionGeneration)
                return;
            if (javaCache) {
                const Dir dir = source == recording::Outgoing ? Dir::ToServer : Dir::ToClient;
                if (!javaCache->Keeps(dir, id))
                    return;
                javaCache->OnPacket(dir, id, body);
                // The recorder filters by Bedrock packet numbers.
                recorder.Push(dir, id, body, true);
                return;
            }
            if (source == recording::Outgoing)
                cache.OnToServer(id, body);
            else
                cache.OnToClient(id, body);
            recorder.Push(source == recording::Outgoing ? Dir::ToServer : Dir::ToClient, id, body,
                          source == recording::Injected);
        };
    }

    void ReplayController::DetachSession() {
        std::lock_guard lock(tapGate);
        generation++;
        cache.Reset();
        javaCache.reset();
    }

    bool ReplayController::StartRecording(const LiveInfo& info, const std::string& perlinVersion,
                                          std::string& error) {
        std::lock_guard lock(tapGate);
        if (recorder.Active())
            return false;
        Metadata metadata;
        metadata.name = "Replay " + LocalTimestamp(TimestampUse::Title);
        metadata.server = info.server;
        metadata.gameVersion = info.gameVersion;
        metadata.playerName = info.playerName;
        metadata.playerUuid = info.playerUuid;
        metadata.version = info.java ? kFormatVersion : kBedrockFormatVersion;
        metadata.perlinVersion = perlinVersion;
        metadata.protocol = info.protocol;
        metadata.createdUnix = static_cast<int64_t>(std::time(nullptr));
        metadata.localRuntimeId = info.runtimeId;
        metadata.startPose = info.pose;
        recordingPacks = info.packs;
        return recorder.Start(
            WorkDir(), std::move(metadata),
            [this](const SnapshotSink& sink) {
                SessionSnapshot(sink);
            },
            error, info.snapshotMs, kSnapshotByteLimit);
    }

    std::string ReplayController::RecordingBlobPath() {
        return WorkDir() + "/" + kBlobFile;
    }

    bool ReplayController::StopRecording(std::string& outPath, std::string& error) {
        if (!recorder.Active()) {
            error = "not recording";
            return false;
        }
        outPath = ReplayDirectory() + "/" + LocalTimestamp(TimestampUse::Filename) + kExtension;
        int suffix = 2;
        while (fs::exists(outPath)) {
            outPath = ReplayDirectory() + "/" + LocalTimestamp(TimestampUse::Filename) + "_" +
                      std::to_string(suffix++) + kExtension;
        }
        if (!recorder.Stop(outPath, {}, error))
            return false;
        if (!recordingPacks.empty()) {
            std::vector<ArchiveAdd> additions;
            json::Value list = json::Value::MakeArray();
            std::set<std::string> seen;
            for (const auto& pack : recordingPacks) {
                if (!seen.insert(pack.fileName).second)
                    continue;
                ArchiveAdd payload;
                payload.name = "packs/" + SafeFileName(pack.fileName);
                payload.diskPath = pack.path;
                additions.push_back(payload);
                json::Value entry = json::Value::MakeObject();
                entry.Set("file", json::Value(payload.name));
                entry.Set("uuid", json::Value(pack.uuid));
                entry.Set("key", json::Value(pack.key));
                list.Push(entry);
            }
            ArchiveAdd index;
            index.name = "packs.json";
            index.content = list.Dump(2);
            additions.push_back(index);
            std::string packError;
            if (!AddArchiveFiles(outPath, additions, packError))
                Log("replay", "could not store the resource packs: {}", packError);
        }
        recordingPacks.clear();
        return true;
    }

    bool ReplayController::RecoverInterrupted(std::string& recoveredPath) {
        const fs::path dir = WorkDir();
        std::error_code ec;
        if (!fs::exists(dir, ec))
            return false;
        std::vector<fs::path> files;
        for (const auto& e : fs::directory_iterator(dir, ec))
            if (e.path().filename().string().starts_with(kChunkPrefix))
                files.push_back(e.path());
        if (files.empty()) {
            fs::remove_all(dir, ec);
            return false;
        }
        std::ranges::sort(files, [](const fs::path& a, const fs::path& b) {
            auto chunkNumber = [](const fs::path& candidate) {
                return std::atoi(candidate.filename().string().c_str() + kChunkPrefix.size());
            };
            return chunkNumber(a) < chunkNumber(b);
        });
        Metadata metadata;
        metadata.name = "Recovered replay " + LocalTimestamp(TimestampUse::Title);
        metadata.createdUnix = static_cast<int64_t>(std::time(nullptr));
        std::ifstream pending(dir / "pending.json", std::ios::binary);
        if (pending) {
            std::string text;
            file::ReadRest(pending, text);
            json::Value document;
            std::string parseError;
            Metadata loaded;
            if (json::Value::Parse(text, document, parseError) &&
                Metadata::FromJson(document, loaded, parseError)) {
                metadata = loaded;
                metadata.name = "Recovered " + loaded.name;
            }
        }
        metadata.chunks.clear();
        uint32_t durationMs = 0;
        for (const fs::path& filePath : files) {
            std::ifstream in(filePath, std::ios::binary);
            std::vector<uint8_t> raw;
            file::ReadRest(in, raw);
            ChunkInfo chunk;
            chunk.file = filePath.filename().string();
            size_t pos = 0;
            bool first = true;
            while (pos < raw.size()) {
                RecordView record;
                const size_t consumed = DecodeRecord(raw.data() + pos, raw.size() - pos, record);
                if (!consumed)
                    break;
                pos += consumed;
                if (first) {
                    chunk.startMs = record.timeMs;
                    first = false;
                }
                chunk.endMs = record.timeMs;
                chunk.records++;
                durationMs = std::max(durationMs, record.timeMs);
            }
            if (chunk.records)
                metadata.chunks.push_back(chunk);
        }
        if (metadata.chunks.empty()) {
            fs::remove_all(dir, ec);
            return false;
        }
        metadata.durationMs = durationMs;
        recoveredPath =
            ReplayDirectory() + "/recovered_" + LocalTimestamp(TimestampUse::Filename) + kExtension;
        std::string error;
        const bool ok = PackArchive(dir.string(), metadata, {}, recoveredPath, error);
        if (ok)
            fs::remove_all(dir, ec);
        return ok;
    }

    std::vector<ReplayController::StoredPack> ReplayController::StoredPacks() {
        std::vector<StoredPack> out;
        if (!reader)
            return out;
        const std::string text = reader->ReadFile("packs.json");
        json::Value document;
        std::string parseError;
        if (text.empty() || !json::Value::Parse(text, document, parseError) || !document.IsArray())
            return out;
        for (const json::Value& entry : document.ArrayOrEmpty()) {
            StoredPack pack;
            const auto readString = [&](const char* keyName) {
                const json::Value* value = entry.Find(keyName);
                return value ? value->StringOr("") : std::string();
            };
            pack.file = readString("file");
            pack.uuid = readString("uuid");
            pack.key = readString("key");
            if (!pack.file.empty())
                out.push_back(pack);
        }
        return out;
    }

    bool ReplayController::Open(const std::string& filePath, std::string& error) {
        auto opened = std::make_unique<Reader>();
        if (!opened->Open(filePath, error))
            return false;
        reader = std::move(opened);
        meta = reader->Meta();
        path = filePath;
        paused = false;
        speed = 1.0;
        seekTarget = -1;
        restartRequested = false;
        checkpointPoses.clear();
        Rewind();
        return true;
    }

    void ReplayController::Close() {
        reader.reset();
        DropChunk();
        laterChunk = {};
        current = {};
        path.clear();
        meta = Metadata{};
        checkpointPoses.clear();
        recorded = {};
        recordedAtMs = 0;
        poseLookaheadReady = false;
        timeMs = 0;
        seekTarget = -1;
        ended = false;
    }

    void ReplayController::Rewind() {
        chunkIndex = 0;
        DropChunk();
        laterChunk = {};
        timeMs = 0;
        ended = false;
        useSnapshot = false;
        RestoreRecordedPose(0);
    }

    void ReplayController::Seek(double targetMs) {
        targetMs = std::clamp(targetMs, 0.0, static_cast<double>(meta.durationMs));
        size_t checkpoint = 0;
        for (size_t i = 0; i < meta.chunks.size(); i++)
            if (meta.chunks[i].snapshot && meta.chunks[i].startMs <= targetMs)
                checkpoint = i;
        const bool backwards = targetMs < timeMs;
        if (backwards) {
            restartRequested = true;
            chunkIndex = checkpoint;
            DropChunk();
            laterChunk = {};
            timeMs = checkpoint == 0 ? 0 : meta.chunks[checkpoint].startMs;
            useSnapshot = checkpoint != 0;
            RestoreRecordedPose(checkpoint);
        }
        seekTarget = targetMs;
        ended = false;
    }

    void ReplayController::RestoreRecordedPose(size_t index) {
        poseLookaheadReady = false;
        recorded = StartEyePose(meta.startPose);
        recordedAtMs = 0;
        if (!reader || index == 0)
            return;
        if (auto it = checkpointPoses.find(index); it != checkpointPoses.end()) {
            recorded = it->second.first;
            recordedAtMs = it->second.second;
            return;
        }
        // A world snapshot contains incoming packets, not the outgoing local
        // player's pose. Recover the last AuthInput before the checkpoint.
        // Cache the result so repeated scrubbing across the same checkpoint is cheap.
        ArchiveFile previous;
        std::string error;
        for (size_t i = index; i > 0; --i) {
            if (meta.chunks[i - 1].snapshot || !reader->LoadChunk(i - 1, previous, error))
                continue;
            bool found = false;
            for (size_t at = 0; at < previous.size;) {
                RecordView record;
                at += DecodeRecord(previous.data.get() + at, previous.size - at, record);
                if (ReadAuthInputPose(record, recorded)) {
                    recordedAtMs = record.timeMs;
                    found = true;
                }
            }
            if (found)
                break;
        }
        checkpointPoses.emplace(index, std::pair{recorded, recordedAtMs});
    }

    void ReplayController::DropChunk() {
        chunk = {};
        chunkLoaded = false;
        recordIndex = recordOffset = 0;
    }

    void ReplayController::NextChunk() {
        DropChunk();
        chunkIndex++;
        if (chunkIndex < meta.chunks.size() && meta.chunks[chunkIndex].snapshot)
            checkpointPoses.try_emplace(chunkIndex, std::pair{recorded, recordedAtMs});
    }

    void ReplayController::LoadChunkFor(size_t index) {
        DropChunk();
        if (laterChunk.data && laterIndex == index) {
            chunk = std::exchange(laterChunk, {});
            chunkLoaded = true;
            return;
        }
        laterChunk = {};
        std::string error;
        chunkLoaded = reader && reader->LoadChunk(index, chunk, error);
    }

    bool ReplayController::Advance(double dtMs, const std::function<void(const Record&)>& inject,
                                   double budgetMs, const std::function<void(double)>& advanceClock) {
        if (!reader)
            return false;
        constexpr size_t kBudgetCheckInterval = 64;
        const auto started = std::chrono::steady_clock::now();
        double targetMs = timeMs;
        if (seekTarget >= 0)
            targetMs = seekTarget;
        else if (!paused)
            targetMs = timeMs + std::max(0.0, std::isfinite(dtMs) ? dtMs : 0.0) * speed;
        else
            return true;
        if (targetMs >= meta.durationMs)
            targetMs = meta.durationMs;
        const auto clockTo = [&](double ms) {
            ms = std::clamp(ms, timeMs, targetMs);
            if (ms > timeMs && advanceClock)
                advanceClock(ms);
            timeMs = ms;
        };
        for (;;) {
            if (!chunkLoaded) {
                if (chunkIndex >= meta.chunks.size()) {
                    ended = true;
                    break;
                }
                if (meta.chunks[chunkIndex].snapshot && !useSnapshot) {
                    // Only a seek needs the stored state.
                    if (meta.chunks[chunkIndex].startMs > targetMs)
                        break;
                    clockTo(meta.chunks[chunkIndex].startMs);
                    NextChunk();
                    continue;
                }
                LoadChunkFor(chunkIndex);
                if (!chunkLoaded) {
                    ended = true;
                    break;
                }
            }
            bool progressed = false;
            while (recordOffset < chunk.size) {
                RecordView record;
                const size_t size =
                    DecodeRecord(chunk.data.get() + recordOffset, chunk.size - recordOffset, record);
                if (record.timeMs > targetMs)
                    break;
                clockTo(record.timeMs);
                const auto whole = [&]() -> const Record& {
                    current.dir = record.dir;
                    current.timeMs = record.timeMs;
                    current.id = record.id;
                    current.body.assign(record.body.begin(), record.body.end());
                    return current;
                };
                if (record.dir == Dir::Snapshot) {
                    if (useSnapshot)
                        inject(whole());
                } else if (record.dir == Dir::ToServer) {
                    if (ReadAuthInputPose(record, recorded)) {
                        recordedAtMs = record.timeMs;
                        poseLookaheadReady = false;
                    }
                    if (clientSink)
                        clientSink(whole());
                } else {
                    inject(whole());
                }
                recordIndex++;
                recordOffset += size;
                progressed = true;
                if (budgetMs > 0 && recordIndex % kBudgetCheckInterval == 0 &&
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started)
                            .count() > budgetMs) {
                    return true;
                }
            }
            if (recordOffset >= chunk.size) {
                useSnapshot = false;
                NextChunk();
                if (!progressed && chunkIndex >= meta.chunks.size())
                    break;
                continue;
            }
            break;
        }
        clockTo(targetMs);
        if (seekTarget >= 0 && timeMs >= seekTarget)
            seekTarget = -1;
        if (timeMs >= meta.durationMs && chunkIndex >= meta.chunks.size())
            ended = true;
        return !ended;
    }

    void ReplayController::AddPlaybackMarker(const std::string& name, uint32_t atMs) {
        Marker m;
        m.timeMs = atMs;
        m.name = name;
        meta.markers.push_back(m);
        std::ranges::sort(meta.markers, [](const Marker& a, const Marker& b) {
            return a.timeMs < b.timeMs;
        });
    }

    bool ReplayController::SaveMarkers(std::string& error) {
        return SaveArchiveFile("metadata.json", meta.ToJson().Dump(2), error);
    }

    bool ReplayController::SaveArchiveFile(const std::string& name, const std::string& content,
                                           std::string& error) {
        if (path.empty())
            return false;
        reader.reset();
        const bool ok = UpdateArchiveFile(path, name, content, error);
        auto reopened = std::make_unique<Reader>();
        std::string reopenError;
        if (reopened->Open(path, reopenError))
            reader = std::move(reopened);
        return ok;
    }

    Pose ReplayController::InterpolatedPose() const {
        if (!recorded.known || !reader)
            return recorded;
        if (!poseLookaheadReady) {
            nextRecorded = {};
            nextRecordedAtMs = 0;
            const double horizonMs = recordedAtMs + kMaxPoseGapMs;
            const auto scan = [&](const ArchiveFile& file, size_t offset) {
                while (offset < file.size) {
                    RecordView record;
                    offset += DecodeRecord(file.data.get() + offset, file.size - offset, record);
                    if (record.timeMs > horizonMs)
                        return true;
                    if (record.timeMs <= recordedAtMs || !ReadAuthInputPose(record, nextRecorded))
                        continue;
                    nextRecordedAtMs = record.timeMs;
                    return true;
                }
                return false;
            };
            if (!chunkLoaded || !scan(chunk, recordOffset)) {
                // A dense burst of world/entity packets or a snapshot boundary
                // must not interrupt the recorded player's interpolation.
                std::string error;
                for (size_t i = chunkIndex + (chunkLoaded ? 1 : 0);
                     i < meta.chunks.size() && meta.chunks[i].startMs <= horizonMs; ++i) {
                    if (meta.chunks[i].snapshot)
                        continue;
                    if (!laterChunk.data || laterIndex != i) {
                        if (!reader->LoadChunk(i, laterChunk, error))
                            break;
                        laterIndex = i;
                    }
                    if (scan(laterChunk, 0))
                        break;
                }
            }
            poseLookaheadReady = true;
        }
        return InterpolateReplayPose(recorded, recordedAtMs, nextRecorded, nextRecordedAtMs, timeMs);
    }
}
