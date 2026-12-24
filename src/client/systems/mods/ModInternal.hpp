#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

#include "client/systems/mods/ModManager.hpp"
#include "client/systems/mods/ModSupport.hpp"
#include "util/JsonValue.hpp"
#include "host/PluginCore.hpp"
#include "host/PluginDependencies.hpp"
#include "host/WasmRuntime.hpp"

namespace perlin::mods {
    namespace fs = std::filesystem;
    using Clock = std::chrono::steady_clock;

    inline constexpr uint32_t kMaxBatchCalls = 64;
    inline constexpr uint32_t kMaxTaskInputBytes = 65536;
    inline constexpr uint8_t kGrabMouse = 1;
    inline constexpr uint8_t kGrabKeyboard = 2;

    inline thread_local const void* tlsPlugin = nullptr;
    inline constexpr const char* kRevoked = "plugin revoked";

    // Where a manifest says the plugin is, kept until the file changes.
    struct ManifestFile {
        fs::path path;
        fs::file_time_type stamp = fs::file_time_type::min();
        uintmax_t size = 0;
        bool settled = false; // a later change gets another time
        std::vector<fs::path> mains;

        bool Is(const ManifestFile& other) const {
            return settled && path == other.path && stamp == other.stamp && size == other.size;
        }
    };

    struct ModManager::FrameSnapshot {
        struct Read {
            abi::Status status = abi::Status::Unavailable;
            abi::Writer data;
        };
        std::map<abi::Op, Read> reads;
    };

    struct ModManager::Plugin {
        ModManager* owner = nullptr;

        std::string name, path, storage, root, manifest, manifestText, manifestIcon, archive;
        ManifestFile manifestFile;
        PluginDescriptor descriptor;
        fs::file_time_type stamp = fs::file_time_type::min();
        uintmax_t size = 0;
        bool enabled = true;
        std::optional<Clock::time_point> loadingSince;
        std::string error;
        int loads = 0;
        ModInfo meta;
        uint32_t permissions = static_cast<uint32_t>(abi::Permission::Storage);
        uint32_t requested = 0, safePermissions = static_cast<uint32_t>(abi::Permission::Storage);
        bool needsApproval = false;
        struct Registrations {
            struct Tex {
                int w = 0, h = 0;
                bool linear = true;
                uint64_t version = 0;
                std::shared_ptr<std::vector<uint8_t>> rgba;
                uint64_t rectFrom = 0;
                int rx0 = 0, ry0 = 0, rx1 = 0, ry1 = 0;
            };
            std::vector<PluginCommand> commands;
            std::vector<PluginKey> keys;
            std::map<std::string, UiLayer> layers;
            std::map<std::string, GfxLayer> gfxLayers;
            std::map<uint32_t, Tex> textures;
            uint32_t nextTexture = 1;
            uint64_t textureBytes = 0;
            uint64_t gfxAccepted = 0, gfxUnchanged = 0;
            std::map<std::string, abi::PluginService> services;
            std::atomic<uint8_t> grab{0};
        } reg;
        std::map<std::string, std::string> savedKeys;
        std::vector<abi::SettingDef> settings;
        std::map<std::string, std::string> savedSettings;
        bool settingsDirty = false, restartPending = false;
        std::string runtimeIcon;
        std::atomic<bool> loaded{false};
        std::atomic<bool> stuck{false};
        std::atomic<bool> revoked{false};
        AtomicSubscriptions subs;
        std::atomic<uint32_t> lastEventId{0};
        std::atomic<double> lastEventMs{0};
        std::atomic<uint64_t> observedEvents{0}, observedEventNanos{0}, observedPeakNanos{0};
        std::atomic<bool> profileEnabled{false};
        std::atomic<uint64_t> events{0}, eventNanos{0}, maxEventNanos{0}, hostCalls{0}, hostNanos{0},
            requestBytes{0}, responseBytes{0};
        void ResetProfile() {
            events = 0;
            eventNanos = 0;
            maxEventNanos = 0;
            hostCalls = 0;
            hostNanos = 0;
            requestBytes = 0;
            responseBytes = 0;
        }
        Clock::time_point lastFrameAt{}, nextSlowLog{};
        float frameDtAccum = 0;
        std::atomic<bool> asyncFrames{false};
        bool lastWasTask = false;
        uint64_t predictedCostNs = 50000;
        uint64_t serial = 0;

        std::thread thread;
        struct Job {
            enum class Kind { None, Load, Event, Quit };
            std::mutex mutex;
            std::condition_variable wake, finished;
            Kind kind = Kind::None;
            abi::Event event = abi::Event::Tick;
            std::vector<uint8_t> payload;
            bool done = false;
            bool prepared = false; // the module may call the game once the game waits for it
            bool attended = false;
            std::optional<Clock::time_point> inGameSince; // an event that the thread of the game runs itself
            std::deque<abi::AsyncWork> tasks;
            std::shared_ptr<const FrameSnapshot> snapshot;
            Clock::time_point deadline{};
            uint64_t cpuNs = 0;
            double budgetMs = 0, elapsedMs = 0, cpuMs = 0;
            uint32_t flags = 0;
            std::string error;
        } job;
        std::vector<uint8_t> wasm;
        bool withGame = false; // of the worker
        std::mutex gate;

        std::unique_ptr<WasmInstance> instance;
        std::string arch;
        uint32_t apiRevision = kDefaultApiRevision;
        GuestExports exports;
    };

    struct HostBridge {
        static bool Call(ModManager::Plugin& plugin, WasmInstance::HostContext& ctx, const uint64_t* args,
                         uint32_t count, uint64_t* results);
        static WasmInstance::Resolver Imports(ModManager::Plugin& plugin);
        static bool CallEvent(ModManager::Plugin& mod, uint32_t id, const std::vector<uint8_t>& payload,
                              uint32_t& flags, std::string& error);
    };

    void ParseManifestSettings(const json::Value& list, std::vector<abi::SettingDef>& out);
}
