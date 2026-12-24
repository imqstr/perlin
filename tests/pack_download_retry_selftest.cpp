#include "client/systems/multiplayer/PackDownloader.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "network/http/Http.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>

// This test exercises the actual downloader without network or pack mounting.
namespace perlin::http {
    Response Request(const std::string&, uint16_t, bool, const std::string&, const std::string&,
                     const std::string&, const std::string&, const std::map<std::string, std::string>&, int) {
        return {};
    }
}
namespace perlin {
    ServerPacks& ServerPacks::Instance() {
        static ServerPacks instance;
        return instance;
    }
    void ServerPacks::Replace(const std::vector<PackRef>&) {}
}

using namespace perlin;
using namespace std::chrono_literals;
static int failures = 0;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x);                                        \
            ++failures;                                                                                      \
        }                                                                                                    \
    } while (0)

int main() {
    const auto dir = std::filesystem::temp_directory_path() /
                     ("perlin-pack-retry-" + std::to_string(std::random_device{}()));
    std::filesystem::create_directories(dir);
    PackDownloader packs;
    packs.SetDirectory(dir.string());
    proto::TexturePackInfosEntry offer;
    offer.uuid.bytes[0] = 1;
    offer.version = "1.0.0";
    offer.size = 6;
    const std::string id = PackDownloader::UuidString(offer.uuid);
    const auto info =
        proto::ResourcePackDataInfoPacket{.packId = id, .maxChunkSize = 2, .chunkCount = 3, .size = 6};
    CHECK(packs.Plan({offer}).size() == 1);
    auto result = packs.OnDataInfo(info);
    CHECK(result.step == PackDownloader::Step::RequestChunk);
    // Like the game, every chunk is requested at once (up to 100).
    CHECK((result.chunks == std::vector<uint32_t>{0, 1, 2}));
    const auto now = PackDownloader::Clock::now();
    CHECK(packs.Tick(now + 1s).step == PackDownloader::Step::Ignore);
    // No responses whatsoever: retry the first missing chunk, not only gaps.
    result = packs.Tick(now + 6s);
    CHECK(result.step == PackDownloader::Step::RequestChunk && result.chunks == std::vector<uint32_t>{0});
    CHECK(packs.Tick(now + 7s).step == PackDownloader::Step::Ignore);
    // Out-of-order responses and duplicates are retained only once.
    result = packs.OnChunk({.packId = id, .chunkIndex = 1, .payload = {'c', 'd'}});
    CHECK(result.step == PackDownloader::Step::Ignore);
    packs.OnChunk({.packId = id, .chunkIndex = 1, .payload = {'c', 'd'}});
    result = packs.OnChunk({.packId = id, .chunkIndex = 0, .payload = {'a', 'b'}});
    CHECK(result.step == PackDownloader::Step::Ignore && result.chunks.empty());
    CHECK(packs.GetProgress().bytes == 4);
    result = packs.OnChunk({.packId = id, .chunkIndex = 2, .payload = {'e', 'f'}});
    CHECK(result.step == PackDownloader::Step::PackDone && packs.AllReceived());
    CHECK(packs.GetProgress().bytes == 6 && packs.GetProgress().done == 1);
    std::ifstream in(dir / (id + "_1.0.0.zip"), std::ios::binary);
    const std::string data((std::istreambuf_iterator<char>(in)), {});
    CHECK(data == "abcdef");
    in.close();
    packs.Reset();
    std::filesystem::remove_all(dir);
    CHECK(packs.Plan({offer}).size() == 1);
    packs.OnDataInfo(info);
    const auto t = PackDownloader::Clock::now();
    for (auto sec : {6, 15, 27, 42}) {
        result = packs.Tick(t + std::chrono::seconds(sec));
        CHECK(result.step == PackDownloader::Step::RequestChunk && result.chunks == std::vector<uint32_t>{0});
    }
    CHECK(packs.Tick(t + 58s).step == PackDownloader::Step::Failed);
    std::filesystem::remove_all(dir);
    packs.Reset();
    constexpr uint32_t largeChunk = 256 * 1024;
    offer.size = largeChunk * 2;
    CHECK(packs.Plan({offer}).size() == 1);
    result =
        packs.OnDataInfo({.packId = id, .maxChunkSize = largeChunk, .chunkCount = 2, .size = offer.size});
    CHECK(result.step == PackDownloader::Step::RequestChunk &&
          (result.chunks == std::vector<uint32_t>{0, 1}));
    const std::vector<uint8_t> payload(largeChunk, 42);
    result = packs.OnChunk({.packId = id, .chunkIndex = 0, .payload = payload});
    CHECK(result.step == PackDownloader::Step::Ignore && result.chunks.empty());
    result = packs.OnChunk({.packId = id, .chunkIndex = 1, .payload = payload});
    CHECK(result.step == PackDownloader::Step::PackDone && packs.AllReceived());
    std::filesystem::remove_all(dir);
    packs.Reset();
    // A Realm may advertise a different size in the initial offer.
    offer.size = 9;
    CHECK(packs.Plan({offer}).size() == 1);
    packs.OnDataInfo(info);
    packs.OnChunk({.packId = id, .chunkIndex = 0, .payload = {'a', 'b'}});
    packs.OnChunk({.packId = id, .chunkIndex = 1, .payload = {'c', 'd'}});
    CHECK(packs.OnChunk({.packId = id, .chunkIndex = 2, .payload = {'e', 'f'}}).step ==
          PackDownloader::Step::PackDone);
    packs.Reset();
    CHECK(packs.Plan({offer}).empty() && packs.Cached() == 1);
    packs.Reset();
    offer.size = 10;
    CHECK(packs.Plan({offer}).size() == 1);
    std::filesystem::remove_all(dir);
    packs.Reset();
    // Realm-sized chunks get a bounded request window, replenished on receipt.
    constexpr uint32_t realmChunk = 102400;
    offer.size = 37ull * realmChunk;
    CHECK(packs.Plan({offer}).size() == 1);
    result =
        packs.OnDataInfo({.packId = id, .maxChunkSize = realmChunk, .chunkCount = 37, .size = offer.size});
    CHECK((result.chunks == std::vector<uint32_t>{0, 1, 2, 3, 4}));
    result = packs.OnChunk({.packId = id, .chunkIndex = 0, .payload = std::vector<uint8_t>(realmChunk, 42)});
    CHECK((result.chunks == std::vector<uint32_t>{5}));
    std::filesystem::remove_all(dir);
    packs.Reset();
    // Zeqa delays chunk 0 until every other chunk has been requested.
    offer.size = 4778204;
    CHECK(packs.Plan({offer}).size() == 1);
    result =
        packs.OnDataInfo({.packId = id, .maxChunkSize = realmChunk, .chunkCount = 47, .size = offer.size});
    CHECK((result.chunks == std::vector<uint32_t>{0, 1, 2, 3, 4}));
    for (uint32_t i = 1; i < 47; ++i) {
        const auto length = i == 46 ? offer.size - 46 * realmChunk : realmChunk;
        const proto::ResourcePackChunkDataPacket reply{
            .packId = id, .chunkIndex = i, .payload = std::vector<uint8_t>(length, static_cast<uint8_t>(i))};
        result = packs.OnChunk(reply);
        if (i + 4 < 47)
            CHECK(result.chunks == std::vector<uint32_t>{i + 4});
        else
            CHECK(result.chunks.empty());
        CHECK(packs.OnChunk(reply).step == PackDownloader::Step::Ignore);
        CHECK(packs.GetProgress().bytes == (i - 1) * realmChunk + length);
    }
    result = packs.OnChunk({.packId = id, .chunkIndex = 0, .payload = std::vector<uint8_t>(realmChunk, 0)});
    CHECK(result.step == PackDownloader::Step::PackDone && packs.AllReceived());
    CHECK(packs.GetProgress().bytes == offer.size);
    std::ifstream saved(dir / (id + "_1.0.0.zip"), std::ios::binary);
    for (int i = 0; i < 47; ++i) {
        saved.seekg(i * realmChunk);
        CHECK(saved.get() == i);
    }
    saved.close();
    std::filesystem::remove_all(dir);
    packs.Reset();
    offer.size = 6;
    CHECK(packs.Plan({offer}).size() == 1);
    packs.OnDataInfo(info);
    packs.OnChunk({.packId = id, .chunkIndex = 2, .payload = {1, 2, 3, 4}});
    CHECK(packs.OnChunk({.packId = id, .chunkIndex = 1, .payload = {5, 6, 7}}).step ==
          PackDownloader::Step::Failed);
    CHECK(packs.GetProgress().bytes == 4);
    std::filesystem::remove_all(dir);
    // A replacement offer cancels incomplete and queued packs from the previous negotiation.
    auto other = offer;
    other.uuid.bytes[0] = 2;
    const auto otherId = PackDownloader::UuidString(other.uuid);
    CHECK(packs.Plan({offer, other}).size() == 2);
    CHECK(packs.OnDataInfo(info).step == PackDownloader::Step::RequestChunk);
    auto queued = info;
    queued.packId = otherId;
    CHECK(packs.OnDataInfo(queued).step == PackDownloader::Step::Ignore);
    packs.RequestValidation();
    CHECK(!packs.ReadyToMount());
    CHECK(packs.Plan({}).empty());
    CHECK(packs.AllReceived() && !packs.ReadyToMount());
    CHECK(packs.Tick(PackDownloader::Clock::now() + 1h).step == PackDownloader::Step::Ignore);
    CHECK(packs.OnChunk({.packId = id, .chunkIndex = 0, .payload = {1}}).step ==
          PackDownloader::Step::Ignore);

    // One request fits the byte budget. The server holds chunk zero until the end.
    constexpr uint32_t big = 512 * 1024;
    offer.size = 3 * big;
    CHECK(packs.Plan({offer}).size() == 1);
    result = packs.OnDataInfo({.packId = id, .maxChunkSize = big, .chunkCount = 3, .size = offer.size});
    CHECK(result.chunks == std::vector<uint32_t>{0});
    packs.RequestValidation();
    CHECK(!packs.ReadyToMount());
    result = packs.Tick(PackDownloader::Clock::now() + 6s);
    CHECK(result.chunks == std::vector<uint32_t>{1});
    const std::vector<uint8_t> bigPayload(big, 1);
    result = packs.OnChunk({.packId = id, .chunkIndex = 1, .payload = bigPayload});
    CHECK(result.chunks == std::vector<uint32_t>{2});
    packs.OnChunk({.packId = id, .chunkIndex = 2, .payload = bigPayload});
    CHECK(!packs.ReadyToMount());
    result = packs.OnChunk({.packId = id, .chunkIndex = 0, .payload = bigPayload});
    CHECK(result.step == PackDownloader::Step::PackDone && packs.ReadyToMount());
    CHECK(!packs.HasStack() && packs.Downloaded() == 1);
    std::filesystem::remove_all(dir);

    // A short final payload must not replace a cached archive or signal completion.
    offer.size = 6;
    CHECK(packs.Plan({offer}).size() == 1);
    packs.OnDataInfo(info);
    for (uint32_t i = 0; i < 3; ++i)
        result = packs.OnChunk({.packId = id, .chunkIndex = i, .payload = {1}});
    CHECK(result.step == PackDownloader::Step::Failed);
    CHECK(!packs.AllReceived() && packs.Downloaded() == 0);
    CHECK(!std::filesystem::exists(dir / (id + "_1.0.0.zip")));
    std::filesystem::remove_all(dir);
    if (!failures)
        std::puts("pack_download_retry_selftest: ok");
    return failures != 0;
}
