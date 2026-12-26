#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/systems/multiplayer/bedrock/handlers/Handlers.hpp"
#include "network/bedrock/ClientIdentity.hpp"
#include "world/level/block/BlockPalette.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace perlin {
    bedrock::GameSession::GameSession() : GameSession(BlockPalette::Instance()) {}

    bedrock::GameSession::GameSession(BlockPalette& palette)
        : perlin::GameSession(palette, session::bedrockRules) {
        Handlers::Bind(*this);
        chunkPipeline.Start();
    }

    bedrock::GameSession::~GameSession() {
        Retire();
    }

    session::PlayerActions& bedrock::GameSession::Actions() {
        return bedrockPlayer;
    }

    session::InventoryActions& bedrock::GameSession::Inventory() {
        return inventoryState;
    }

    bool bedrock::GameSession::Connect(const std::string& host, uint16_t port) {
        return bedrockSession.ConnectWithRetry(host, port, false);
    }

    void bedrock::GameSession::Retire() {
        perlin::GameSession::Retire();
        if (Connection().authTask.valid())
            Connection().authTask.wait();
        chunkPipeline.Stop();
    }

    void bedrock::GameSession::Disconnect() {
        Connection().transferRequested = false;
        if (Connection().transferThread.joinable() && !bedrockSession.IsTransferWorker())
            Connection().transferThread.join();
        Connection().stage = perlin::session::ConnectionStage::Disconnected;
        bedrockSession.StopBatchPipeline();
        ClearLectern();
        bedrockSession.Disconnect();
    }

    // The player moves from PlayerSpawn on, behind the loading screen too.
    bool bedrock::GameSession::PlayerInWorld() const {
        return Loading().spawnSeen || Loading().Initialized();
    }

    bool bedrock::GameSession::CanUpdate() const {
        return !Connection().Cancelled() && (!Connection().transferring.load(std::memory_order_acquire) ||
                                             bedrockSession.IsTransferWorker());
    }

    void bedrock::GameSession::Update() {
        if (CanUpdate() && (!Connection().transferRequested || bedrockSession.IsTransferWorker())) {
            bedrockSession.Update();
            RefreshLectern();
        }
    }

    void bedrock::GameSession::FlushPackets() {
        if (CanUpdate())
            bedrockSession.Flush();
    }

    void bedrock::GameSession::StartRequestedTransfer() {
        if (CanUpdate() && Connection().transferRequested && !bedrockSession.IsTransferWorker())
            bedrockSession.BeginTransfer();
    }

    bool bedrock::GameSession::RequestReconnect() {
        if (Connection().transferring || Connection().lastHost.empty() ||
            (bedrockSession.net && bedrockSession.net->IsLocalLoopback()))
            return false;
        Connection().transferHost = Connection().lastHost;
        Connection().transferPort = Connection().lastPort;
        Connection().report.Clear();
        Connection().reconnectRequested = true;
        Connection().transferRequested = true;
        return true;
    }

    net::context::Settings bedrock::GameSession::PacketCodecSettings() const {
        return Connection().codec.load();
    }

    void bedrock::GameSession::SetPackDirectory(const std::string& dir) {
        bedrockSession.packs.SetDirectory(dir);
    }

    std::vector<PackDownloader::PackFile> bedrock::GameSession::ServerPackFiles() const {
        return bedrockSession.packs.Files();
    }

    PackDownloader::Progress bedrock::GameSession::PackProgress() const {
        return bedrockSession.packs.GetProgress();
    }

    std::string bedrock::GameSession::ServerBrand() const {
        return bedrockSession.serverBrand;
    }

    void bedrock::GameSession::SetNetherNetSignaling(SignalingRoute route) {
        signalingRoute = route;
    }

    void bedrock::GameSession::SetInjectedTransport(std::unique_ptr<Transport> transport) {
        bedrockSession.injectedTransport = std::move(transport);
    }

    void bedrock::GameSession::SetEmbeddedAccountCacheKey(std::string loginKey) {
        Connection().SetAccount(nullptr, std::move(loginKey));
    }

    void bedrock::GameSession::PlayEmote(emotes::Id id) {
        const auto flags = Player().ActorFlags();
        const bool swimming = (flags[0] & entity::flag::Swimming) != 0 ||
                              (flags[1] & proto::FlagsMetadataFlags2::Crawling) != 0;
        if (swimming || Movement().RidingUid() != 0)
            return;
        if (CanPlayEmotes() && Entities().StartLocalEmote(id))
            bedrockPlayer.SendEmote(id);
    }

    void bedrock::GameSession::ResetPlayerState() {
        ClearLectern();
        Player().Reset();
        Movement().ResetSeat();
        Connection().SetShieldItem(-1);
        ServerUi().Reset();
        Camera().Reset();
        ServerUi().locatorWaypoints.clear();
        ServerUi().trackedPlayerLocations.clear();
        World().screenAnimation = {};
        inventoryState.ResetRevisions();
        Player().vitals = session::Vitals{};
        Player().ResetEffects();
        Movement().serverMotions.clear();
        Cooldowns().running.Clear();
        Cooldowns().definitions.clear();
        Carried().inventory = session::InventoryView{};
        inventoryState.ResetContainerState();
        for (proto::ItemV4& raw : inventoryState.inventoryRaw)
            raw = proto::ItemV4{};
        for (proto::ItemV4& raw : inventoryState.extraRaw)
            raw = proto::ItemV4{};
        inventoryState.ForgetInventoryRequests(false);
        Movement().ridingUid = 0;
        Player().immobile = false;
        inventoryState.recipes.clear();
        ResetCreativeCatalog();
        inventoryState.craftedRecipe = -1;
        ServerUi().titleText = TitleTextState{};
    }

    void bedrock::GameSession::AdoptWorld(perlin::GameSession& other) {
        if (&other == this)
            return;
        auto& source = Of(other);
        source.WaitChunkWorkIdle();
        std::scoped_lock lock(chunkPipeline.commitMutex, source.chunkPipeline.commitMutex);
        chunkPipeline.CancelQueuedWork();
        source.chunkPipeline.CancelQueuedWork();

        perlin::GameSession::AdoptWorld(source);
        chunkPipeline.ResetTracking();
        source.chunkPipeline.ResetTracking();
    }

    void bedrock::GameSession::WaitChunkWorkIdle() {
        chunkPipeline.WaitUntilIdle();
    }

    bool bedrock::GameSession::ChunkWorkIdle() {
        return chunkPipeline.Idle();
    }

    void bedrock::GameSession::ReplayEpoch(int64_t epoch) {
        if (epoch == NetLevel().Epoch())
            return;
        WaitChunkWorkIdle();
        std::lock_guard commitLock(chunkPipeline.commitMutex);
        NetLevel().SetEpoch(epoch);
    }

    bool bedrock::GameSession::ReplayRewindWorld(int64_t epoch) {
        WaitChunkWorkIdle();
        std::lock_guard lock(chunkPipeline.commitMutex);
        if (!chunkPipeline.Rewind(NetLevel(), epoch))
            return false;
        chunkPipeline.ResetTracking();
        chunkPipeline.completionCv.notify_all();
        return true;
    }

    void bedrock::GameSession::ResetWorldForDimension() {
        ClearLectern();
        LocalActors().Clear();
        Loading().viewRadiusChunks = 0;
        std::lock_guard commitLock(chunkPipeline.commitMutex);
        ServerUi().DropForms();
        chunkPipeline.CancelQueuedWork();
        if (!Observers().worldRetained) {
            NetLevel().Clear();
            BlockEntities().Clear();
        }
        chunkPipeline.ResetTracking();
        chunkPipeline.ClearBlobWaits();
        {
            std::lock_guard lock(Observers().blobMutex);
            Observers().usedBlobs.clear();
        }

        std::lock_guard requestLock(chunkPipeline.requestMutex);
        chunkPipeline.seenColumns.clear();
        chunkPipeline.ClearColumns();
    }

    bool bedrock::GameSession::ColumnSettled(int cx, int cz) const {
        std::lock_guard<std::mutex> lk(chunkPipeline.requestMutex);
        if (!chunkPipeline.seenColumns.contains({cx, cz}))
            return false;
        return chunkPipeline.colPending.find({cx, cz}) == chunkPipeline.colPending.end();
    }

    void bedrock::GameSession::RequestChunkRadiusNow() {
        bedrockSession.RequestChunkRadius();
    }

    void bedrock::GameSession::RequestChunks(int budget) {
        chunkPipeline.PumpRequests(budget);
    }

    void bedrock::GameSession::ReloadChunks() {
        chunkPipeline.Reload();
    }

    bool bedrock::GameSession::ServerAuthoritativeBlockBreaking() const {
        return bedrockSession.serverAuthBreaking;
    }

    void bedrock::GameSession::NoteBrokenSupport(glm::ivec3 cell,
                                                 std::vector<std::pair<glm::ivec3, uint16_t>> gone) {
        std::lock_guard commitLock(chunkPipeline.commitMutex);
        BlockChanges().brokenSupports.push_back({cell, std::move(gone), std::chrono::steady_clock::now()});
    }
}
