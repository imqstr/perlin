#include "client/ui/engine_host/HudEngine.hpp"

#include "client/systems/gfx/RenderContext.hpp"
#include "client/systems/i18n/Lang.hpp"
#include "client/systems/model/EffectData.hpp"
#include "client/systems/sprites/UiAssets.hpp"
#include "client/ui/HudData.hpp"
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include "util/FileIo.hpp"
#include "util/JsonValue.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace perlin::ui::engine_host {
    namespace {
        namespace fs = std::filesystem;

        // Scan budgets. The corpus is every ui/**.json the packs provide, so the
        // walk is capped rather than trusted.
        constexpr std::size_t MaxScanValues{ std::size_t{ 1 } << 20 };
        constexpr int MaxScanDepth{ 32 };
        constexpr std::size_t MaxBindingNames{ NameTable::MaxNames };
        constexpr std::size_t MaxGlobalNames{ 4096 };
        constexpr std::size_t MaxNameBytes{ 128 };
        constexpr std::size_t MaxTokensPerString{ 64 };
        constexpr std::size_t MaxDocuments{ 8192 };
        constexpr std::size_t MaxEffects{ 256 };
        constexpr std::size_t MaxDiagnostics{ 64 };
        // Lines diagnostics() appends on top of the recorded ones.
        constexpr std::size_t SummaryLines{ 8 };

        // The vanilla contrast layer: far more files than documents, so each
        // folder gets its own walk and the byte budget bounds the read.
        constexpr std::size_t MaxVanillaFiles{ 8192 };
        constexpr std::size_t MaxVanillaBytes{ std::size_t{ 64 } << 20 };
        constexpr std::size_t MaxVanillaFileBytes{ std::size_t{ 8 } << 20 };

        // Token separators, identical to ExprCompiler's, so a scanned name hashes
        // to the same value the engine compiled for the binding.
        constexpr std::string_view TokenSeparators{ "()+-*/<>=!%'\" \t\r\n\v\f" };

        bool readEnabled() {
            const char* raw = std::getenv("PERLIN_ENGINE_HUD");
            if (!raw) return false;
            const std::string_view value(raw);
            return value == "1" || value == "on" || value == "true" || value == "ON" || value == "On"
                   || value == "TRUE" || value == "True";
        }

        // Perlin values are richer than the engine's scalar UiValue: arrays and
        // objects have no engine equivalent and are dropped by the caller.
        std::optional<engine::UiValue> toEngineValue(const json::Value& value) {
            switch (value.type) {
            case json::Value::Type::Bool:
                return engine::UiValue{ value.boolean };
            case json::Value::Type::Number:
                return engine::UiValue{ value.number };
            case json::Value::Type::String:
                return engine::UiValue{ value.string };
            case json::Value::Type::Null:
            case json::Value::Type::Array:
            case json::Value::Type::Object:
                break;
            }
            return std::nullopt;
        }

        // A two-element numeric pair is what UiGlobalVariables::mSizes carries
        // (the engine turns it back into a two-entry array).
        std::optional<std::array<engine::UiValue, 2>> toSizePair(const json::Value& value) {
            if (value.type != json::Value::Type::Array || value.array.size() != 2) return std::nullopt;
            std::array<engine::UiValue, 2> out{};
            for (std::size_t i{}; i < out.size(); ++i) {
                auto converted = toEngineValue(value.array[i]);
                if (!converted) return std::nullopt;
                out[i] = std::move(*converted);
            }
            return out;
        }

        // Perlin's platform/feature flags, the same map the old HUD merged into
        // its root variables.
        const ui::Vars& rootVariables() {
            static const ui::Vars vars = ui::EngineRootVariables();
            return vars;
        }
        bool rootValue(std::string_view name, json::Value& out) {
            const auto& vars = rootVariables();
            const auto found = vars.find(std::string(name));
            if (found == vars.end()) return false;
            out = found->second;
            return true;
        }

        engine::HudGameMode engineMode(ui::GameMode mode) {
            switch (mode) {
            case ui::GameMode::Survival:
                return engine::HudGameMode::Survival;
            case ui::GameMode::Creative:
                return engine::HudGameMode::Creative;
            case ui::GameMode::Adventure:
                return engine::HudGameMode::Adventure;
            case ui::GameMode::Spectator:
                return engine::HudGameMode::Spectator;
            }
            return engine::HudGameMode::Survival;
        }

        engine::HudEffect effectRecord(const ui::HudEffect& effect) {
            engine::HudEffect out{};
            if (effect.id > 0) out.mId = static_cast<std::uint32_t>(effect.id);
            out.mAmplifier = effect.amplifier;
            out.mDurationTicks = effect.ticks;
            out.mAmbient = effect.ambient;
            // Perlin spells an endless effect as a negative or very large tick
            // count; the engine wants that as a flag.
            out.mInfinite = effect.ticks < 0 || effect.ticks >= 32767 * 20;
            out.mShowIcon = true;
            ui::EffectInfo info;
            // The engine draws "textures/ui/<name>_effect", the same file Perlin
            // reaches through its "mcres:effect_<name>.png" alias.
            if (effect.id > 0 && ui::GetEffectInfo(effect.id, info) && info.texture && *info.texture)
                out.mIconPath = std::string("textures/ui/") + info.texture + "_effect";
            return out;
        }

        // Perlin's HUD snapshot -> the engine's. Everything not listed here is
        // left at the engine's default and is called out in the host report.
        void applyHudState(const HudState& state, engine::HudState& out) {
            out = engine::HudState{};
            out.mHealth = state.health;
            out.mMaxHealth = state.maxHealth;
            out.mAbsorption = state.absorption;
            out.mFood = state.food;
            out.mSaturation = state.saturation;
            out.mArmor = state.armor;
            out.mAir = state.air;
            out.mMaxAir = state.maxAir;
            out.mTick = state.tick;
            out.mHardcore = state.hardcore;
            // Perlin's snapshot carries no third-person flag and its HUD draws the
            // crosshair whenever the state asks for it, so first person is the
            // honest mapping.
            out.mFirstPerson = true;
            out.mHideGui = !state.visible;
            const auto effects = std::min(state.effects.size(), MaxEffects);
            out.mEffects.reserve(effects);
            for (std::size_t i{}; i < effects; ++i) out.mEffects.push_back(effectRecord(state.effects[i]));

            auto& view = out.mPresentation;
            view.mMode = engineMode(state.mode);
            view.mWorldMode = view.mMode;
            // The engine reads mBreathing as "air is replenishing", which is what
            // keeps its bubbles hidden; Perlin only knows "submerged" and the air
            // level it derived from it.
            view.mBreathing = !state.inWater && state.air >= state.maxAir;
            view.mFreeze = state.freezing ? 1.f : 0.f;
            view.mPreviousHealth = state.displayHealth;
            view.mShowCrosshair = state.showCrosshair;
            // Perlin's health blink window is the closest thing to a hurt timer:
            // the engine only uses it to shake the hearts.
            const auto blink = static_cast<long long>(state.healthBlinkUntil) - static_cast<long long>(state.tick);
            view.mHurtTicks = static_cast<std::int32_t>(std::clamp<long long>(blink, 0, 100));
        }

        // Walks the corpus collecting the '#' and '$' spellings the engine will
        // have hashed, so binding hashes can be resolved back to names.
        class NameScan {
        public:
            void read(const engine::LenientValue& root) {
                this->value(root, 0);
            }
            std::vector<std::string> mBindings{};
            std::vector<std::string> mGlobals{};

        private:
            void add(std::string_view name) {
                if (name.size() < 2 || name.size() > MaxNameBytes) return;
                if (name.front() == '#') {
                    if (mBindings.size() < MaxBindingNames) mBindings.emplace_back(name);
                } else if (name.front() == '$') {
                    if (mGlobals.size() < MaxGlobalNames) mGlobals.emplace_back(name);
                }
            }
            void tokens(std::string_view text) {
                // Only expressions and references can hold a name; most strings
                // in the corpus are paths and labels.
                if (text.find_first_of("#$") == std::string_view::npos) return;
                std::size_t at{};
                for (std::size_t count{}; count < MaxTokensPerString; ++count) {
                    const auto start = text.find_first_not_of(TokenSeparators, at);
                    if (start == std::string_view::npos) return;
                    const auto end = text.find_first_of(TokenSeparators, start);
                    this->add(text.substr(start, end == std::string_view::npos ? end : end - start));
                    if (end == std::string_view::npos) return;
                    at = end;
                }
            }
            void value(const engine::LenientValue& node, int depth) {
                if (++mVisited > MaxScanValues || depth > MaxScanDepth) return;
                switch (node.kind()) {
                case engine::JsonKind::String:
                    if (const auto text = node.asString()) this->tokens(*text);
                    break;
                case engine::JsonKind::Array:
                    for (const auto& element : node.elements())
                        this->value(element, depth + 1);
                    break;
                case engine::JsonKind::Object:
                    for (const auto& member : node.members()) {
                        if (member.mKey.starts_with('$') || member.mKey.starts_with('#')) this->add(member.mKey);
                        this->value(member.mValue, depth + 1);
                    }
                    break;
                default:
                    break;
                }
            }

            std::size_t mVisited{};
        };

        // The vanilla pack is the base contrast layer: the mounted pack stack sits
        // above it and the engine needs its ui/_ui_defs.json or nothing builds.
        // Folders are walked one by one because the pack root holds thousands of
        // textures that a single bounded walk would spend the file budget on
        // before it reached ui/.
        PackLayer readVanillaLayer(const std::string& vanillaRoot) {
            PackLayer layer;
            layer.mName = "vanilla";
            const std::string root = vanillaRoot;
            if (root.empty()) return layer;
            const std::string language = i18n::Lang::Get().Language();
            // The engine flattens the string table per key, so every locale would
            // fight over one value. Keep the fallback locale and the running
            // language, fallback first because the merge lets later files win.
            const auto wanted = [&](std::string_view path) {
                if (path.starts_with("ui/")) return path.ends_with(".json");
                // Bitmap font pages and metadata are part of the font inputs.
                if (path.starts_with("font/")) return true;
                return path == "texts/en_US.lang" || (!language.empty() && path == "texts/" + language + ".lang");
            };
            std::error_code ec;
            std::size_t bytes{};
            for (const auto* folder : { "ui", "font", "texts" }) {
                const fs::path base = fs::path(root) / folder;
                if (!fs::is_directory(base, ec)) {
                    ec.clear();
                    continue;
                }
                std::vector<fs::path> files;
                for (fs::recursive_directory_iterator it{ base, fs::directory_options::skip_permission_denied, ec }, end;
                     !ec && it != end; it.increment(ec)) {
                    if (!it->is_regular_file(ec)) continue;
                    files.push_back(it->path());
                    if (files.size() >= MaxVanillaFiles) break;
                }
                std::ranges::sort(files);
                for (const auto& path : files) {
                    if (layer.mFiles.size() >= MaxVanillaFiles || bytes >= MaxVanillaBytes) break;
                    auto relative = std::string(folder) + "/" + fs::relative(path, base, ec).generic_string();
                    if (ec) {
                        ec.clear();
                        continue;
                    }
                    if (!wanted(relative)) continue;
                    std::string text;
                    if (!file::Read(path, text)) continue;
                    if (text.empty() || text.size() > MaxVanillaFileBytes || text.size() > MaxVanillaBytes - bytes)
                        continue;
                    bytes += text.size();
                    auto& stored = layer.mFiles.emplace_back(std::move(relative), std::vector<std::byte>(text.size()));
                    std::memcpy(stored.second.data(), text.data(), text.size());
                }
            }
            return layer;
        }

        std::string joined(std::string_view label, std::size_t value) {
            return std::string(label) + std::to_string(value);
        }
    } // namespace

    // --------------------------------------------------------------- provider

    // Answers the HUD screen's bindings. Perlin's HudData already implements the
    // '#' lookups from its HudState; '#' names it does not know and every '$'
    // name fall through to the root variables.
    class HudEngineData final : public EngineData {
    public:
        explicit HudEngineData(std::span<const std::string> names) {
            for (const auto& name : names) this->mNames.add(name);
            // Host conventions the corpus does not spell out: the JSON envelopes a
            // scalar-only controller has to use for structured content.
            this->mNames.addField("#hotbar_items_json");
            this->mNames.addField("#bundle_items_json");
        }
        void setState(const HudState* state) {
            mState = state;
        }
        bool global(std::string_view name, engine::UiValue& out) const override {
            if (!mState) return false;
            // The hotbar and bundle renderers read one bounded JSON array document
            // because a binding value is scalar only. The envelope is rebuilt only
            // when a slot changes, since the binding is asked every frame.
            if (name == "#hotbar_items_json" || name == "hotbar_items_json") {
                out = hotbarEnvelope();
                return true;
            }
            json::Value value;
            // HudData answers '#' names only; '$' names are host variables, so the
            // cheap lookup goes first for them.
            const bool found = name.starts_with('$')
                                   ? rootValue(name, value)
                                   : (ui::HudData{ *mState }.Global(std::string(name), value) || rootValue(name, value));
            if (!found) return false;
            const auto converted = toEngineValue(value);
            if (!converted) return false;
            out = *converted;
            return true;
        }
        int collectionSize(std::string_view collection) const override {
            if (!mState) return 0;
            const ui::HudData data{ *mState };
            return data.CollectionSize(std::string(collection));
        }
        bool collectionValue(
            std::string_view collection, int index, std::string_view binding, engine::UiValue& out
        ) const override {
            if (!mState) return false;
            const ui::HudData data{ *mState };
            json::Value value;
            if (!data.CollectionValue(std::string(collection), index, std::string(binding), value)) return false;
            const auto converted = toEngineValue(value);
            if (!converted) return false;
            out = *converted;
            return true;
        }
        std::vector<FactoryRow> factory(std::string_view name) const override {
            std::vector<FactoryRow> rows;
            if (!mState) return rows;
            const ui::HudData data{ *mState };
            for (const auto& item : data.Factory(std::string(name))) {
                FactoryRow row;
                row.mId = item.id;
                row.mCollection = item.collection;
                row.mIndex = item.index;
                row.mIdentity = item.identity;
                row.mAge = item.age;
                for (const auto& [key, value] : item.vars)
                    if (auto converted = toEngineValue(value)) row.mVars.emplace(key, std::move(*converted));
                rows.push_back(std::move(row));
            }
            return rows;
        }
        [[nodiscard]] bool alive() const override {
            return true;
        }

    private:
        // One record per slot, in order, with holes preserved: the renderer lays the
        // array out row-major inside the control, so an empty slot must stay empty
        // rather than shift its neighbours.
        std::string hotbarEnvelope() const {
            std::uint64_t signature = 1469598103934665603ULL;
            for (const auto& item : mState->hotbar) {
                const auto mix = [&signature](std::uint64_t v) {
                    signature = (signature ^ v) * 1099511628211ULL;
                };
                mix(item.count);
                mix(item.aux);
                mix(item.enchanted ? 1U : 0U);
                mix(static_cast<std::uint64_t>(item.name.size()));
                for (const char c : item.name) mix(static_cast<unsigned char>(c));
            }
            if (signature == mHotbarSignature && !mHotbarJson.empty()) return mHotbarJson;
            mHotbarSignature = signature;
            json::Value list = json::Value::MakeArray();
            for (const auto& item : mState->hotbar) {
                json::Value record = json::Value::MakeObject();
                if (!item.Empty()) {
                    record.Set("#item_identifier", json::Value(item.name));
                    record.Set("#item_variant", json::Value(item.aux));
                    record.Set("#item_count", json::Value(item.count));
                    record.Set("#item_enchanted", json::Value(item.enchanted));
                }
                list.Push(std::move(record));
            }
            mHotbarJson = list.Dump();
            return mHotbarJson;
        }
        mutable std::uint64_t mHotbarSignature{};
        mutable std::string mHotbarJson{};
        const HudState* mState{};
    };

    // ------------------------------------------------------------------- host

    HudEngine::HudEngine(RenderContext& renderer, ::perlin::ui::UiAssets& images, ::perlin::TexturePack& packs)
        : mRenderer(&renderer), mImages(images), mPacks(packs) {
    }
    HudEngine::~HudEngine() = default;
    bool HudEngine::enabled() {
        static const bool on = readEnabled();
        return on;
    }
    EngineRuntime* HudEngine::runtime() const {
        return mRuntime.get();
    }
    EngineRuntime* HudEngine::ensureRuntime() {
        if (mRuntime) return mRuntime.get();
        if (!mRenderer) return nullptr;
        EngineRuntime::Config config{};
        mBackend = std::make_unique<PerlinUiBackend>(*mRenderer);
        mAssets = std::make_unique<EngineAssets>(*mRenderer, *mBackend, mImages);
        mRuntime = std::make_unique<EngineRuntime>(*mRenderer, *mAssets, std::move(config));
        bindPerlinItemIcons(mRuntime->icons(), mImages, *mAssets);
        bindPerlinPreviews(mRuntime->previews(), mImages, *mAssets);
        // A reload rebuilds the runtime, so the published doll key is restored
        // rather than waiting for the driver to publish it again.
        mRuntime->previews().setDollKey(mDollKey);
        mPushed = false;
        mScreen = {};
        mReloaded = false;
        this->diagnose("runtime created");
        return mRuntime.get();
    }
    bool HudEngine::initialize(RenderContext& renderer) {
        if (mRenderer != &renderer) {
            this->reset();
            mRenderer = &renderer;
        }
        // The runtime itself is built by the first update(), once the HUD has a
        // frame to drive it with.
        const bool ready = mRenderer != nullptr;
        this->diagnose(ready ? "renderer bound" : "renderer unavailable");
        return ready;
    }
    void HudEngine::reset() {
        mRuntime.reset();
        mAssets.reset();
        mBackend.reset();
        mScreen = {};
        mPushed = false;
        mReloaded = false;
        mContentGeneration = 0;
        mDocuments.reset();
        mData.reset();
        mGlobals.reset();
        mScanned = nullptr;
        mScannedGeneration = 0;
        mGlobalsDocuments = nullptr;
        mGlobalsGeneration = 0;
        mBindingNames.clear();
        mGlobalNames.clear();
        mDiagnostics.clear();
    }
    void HudEngine::reload() {
        if (!mRenderer) return;
        // A new runtime per reload: the engine decodes and uploads textures for the
        // life of its asset service, and a pack change replaces those files. Letting
        // the old runtime go also drops its published documents and screens.
        mRuntime.reset();
        auto* runtime = this->ensureRuntime();
        if (!runtime) return;
        std::vector<PackLayer> layers;
        auto vanilla = readVanillaLayer(mImages.VanillaRoot());
        if (!vanilla.mFiles.empty()) layers.push_back(std::move(vanilla));
        for (auto& layer : collectPackLayers(mPacks))
            layers.push_back(std::move(layer));
        const auto generation = ++mContentGeneration;
        auto content = buildEngineContent(
            layers, generation, [this](std::string_view path, ::perlin::Texture& out) {
                return mImages.Image(std::string(path), out);
            }
        );
        mDocuments = content.mDocuments;
        mDiagnostics = std::move(content.mDiagnostics);
        if (mDiagnostics.size() > MaxDiagnostics - SummaryLines)
            mDiagnostics.erase(mDiagnostics.begin(), mDiagnostics.end() - (MaxDiagnostics - SummaryLines));
        this->diagnose(joined("content: layers ", layers.size()));
        this->diagnose(joined("content: documents ", mDocuments ? mDocuments->mByPath.size() : 0));
        Log("engine-ui", "hud content: {} layers, {} documents", layers.size(),
            mDocuments ? mDocuments->mByPath.size() : 0);
        // The corpus changed: names and globals must be rebuilt, and the screen is
        // pushed again so the new content is picked up by a fresh screen.
        mScanned = nullptr;
        mScannedGeneration = 0;
        mGlobalsDocuments = nullptr;
        mGlobalsGeneration = 0;
        mData.reset();
        mPushed = false;
        mScreen = {};
        mReloaded = true;
        runtime->setContent(std::move(content));
    }
    void HudEngine::scanDocuments(const engine::content::UiDocumentSet& documents) {
        if (mScanned == &documents && mScannedGeneration == mContentGeneration) return;
        mScanned = &documents;
        mScannedGeneration = mContentGeneration;
        NameScan scan;
        std::size_t count{};
        // Names are capped, so the corpus is walked in priority order: the global
        // variable document first (it defines the '$' set every screen shares),
        // then the HUD documents, then everything else.
        const auto priority = [](std::string_view path) {
            if (path == "ui/_global_variables.json") return 0;
            return path.contains("hud") ? 1 : 2;
        };
        for (int rank = 0; rank < 3; ++rank) {
            for (const auto& entry : documents.mByPath) {
                if (priority(entry.first) != rank) continue;
                if (++count > MaxDocuments) break;
                for (const auto& document : entry.second) scan.read(document.mJson.root());
            }
        }
        mBindingNames = std::move(scan.mBindings);
        mGlobalNames = std::move(scan.mGlobals);
        std::ranges::sort(mBindingNames);
        std::ranges::sort(mGlobalNames);
        for (auto* list : { &mBindingNames, &mGlobalNames }) {
            const auto tail = std::ranges::unique(*list);
            list->erase(tail.begin(), tail.end());
        }
        this->diagnose(joined("names: bindings ", mBindingNames.size()));
        this->diagnose(joined("names: globals ", mGlobalNames.size()));
        Log("engine-ui", "hud names: {} bindings, {} globals", mBindingNames.size(), mGlobalNames.size());
    }
    void HudEngine::setGlobalsFrom(const ui::UiData& provider, const engine::content::UiDocumentSet& documents) {
        auto* runtime = this->runtime();
        if (!runtime) return;
        this->scanDocuments(documents);
        // Cheap signature: the same corpus at the same content generation yields
        // the same '$' answers (root variables are process constants, and the
        // provider's per-frame values only reach '#' names).
        if (mGlobals && mGlobalsDocuments == &documents && mGlobalsGeneration == mScannedGeneration) return;
        auto globals = std::make_shared<engine::UiGlobalVariables>();
        std::size_t values{};
        for (const auto& name : mGlobalNames) {
            json::Value value;
            if (!provider.Global(name, value) && !rootValue(name, value)) continue;
            if (auto converted = toEngineValue(value)) {
                globals->mValues.emplace(name, std::move(*converted));
                ++values;
                continue;
            }
            if (auto pair = toSizePair(value)) {
                globals->mSizes.emplace(name, std::move(*pair));
                ++values;
            }
        }
        mGlobalsDocuments = &documents;
        mGlobalsGeneration = mScannedGeneration;
        // The engine rebuilds every screen tree when the snapshot differs, so an
        // unchanged rebuild is dropped here instead of being republished.
        if (mGlobals && *mGlobals == *globals) return;
        mGlobals = std::move(globals);
        runtime->setGlobals(mGlobals);
        this->diagnose(joined("globals: values ", values));
    }
    void HudEngine::update(
        const HudState& state, glm::uvec2 extent, float guiScale, double timeSeconds, float deltaSeconds
    ) {
        if (!mRenderer) return;
        if (!mReloaded) this->reload();
        auto* runtime = this->runtime();
        if (!runtime) return;
        if (mDocuments) this->setGlobalsFrom(ui::HudData{ state }, *mDocuments);
        if (mData) mData->setState(&state);
        if (!extent.x || !extent.y) return;
        engine::HudState hud;
        applyHudState(state, hud);
        runtime->update(
            { .mExtent = extent,
              .mGuiScale = std::isfinite(guiScale) && guiScale > 0.f ? guiScale : 1.f,
              .mTimeSeconds = timeSeconds,
              .mDeltaSeconds = std::isfinite(deltaSeconds) ? std::max(deltaSeconds, 0.f) : 0.f,
              .mHud = &hud }
        );
        // Pushed after the first frame so the name is validated against published
        // content; the screen draws from the next frame on.
        if (!mPushed) {
            mData = std::make_shared<HudEngineData>(std::span<const std::string>(mBindingNames));
            mData->setState(&state);
            mScreen = runtime->push("hud.hud_screen", mData);
            mPushed = mScreen != engine::UiScreenId{};
            this->diagnose(mPushed ? "screen pushed: hud.hud_screen" : "screen rejected: hud.hud_screen");
            Log("engine-ui", "hud screen {}", mPushed ? "pushed" : "rejected");
        }
    }
    void HudEngine::render() {
        auto* runtime = this->runtime();
        if (!runtime) {
            // Cleared underneath the HUD (level unload, teardown): forget the
            // screen so the next update() starts a fresh one.
            mScreen = {};
            mPushed = false;
            mData.reset();
            return;
        }
        // Draw records were submitted by the engine's own backend during update(),
        // so presentation only has to restore a screen that went away.
        if (!mPushed && mData && runtime->hasContent()) {
            mScreen = runtime->push("hud.hud_screen", mData);
            mPushed = mScreen != engine::UiScreenId{};
        }
    }
    void HudEngine::input(std::span<const engine::UiInputEvent> events) {
        if (auto* runtime = this->runtime(); runtime && !events.empty()) runtime->input(events);
    }
    bool HudEngine::active() const {
        const auto* runtime = this->runtime();
        return runtime && mPushed && runtime->hasContent();
    }
    std::vector<std::string> HudEngine::diagnostics() const {
        std::vector<std::string> out = mDiagnostics;
        const auto* runtime = this->runtime();
        out.push_back(runtime ? "runtime: present" : "runtime: absent");
        out.push_back(joined("content generation: ", mContentGeneration));
        if (runtime) out.push_back(joined("published generation: ", runtime->contentGeneration()));
        out.push_back(joined("bindings: ", mBindingNames.size()));
        out.push_back(joined("globals: ", mGlobals ? mGlobals->mValues.size() + mGlobals->mSizes.size() : 0));
        out.push_back(this->active() ? "hud screen: active" : "hud screen: inactive");
        return out;
    }
    void HudEngine::diagnose(std::string text) {
        if (text.empty()) return;
        // Keep the newest lines; the summary in diagnostics() is appended after
        // these and must not squeeze them out.
        if (mDiagnostics.size() >= MaxDiagnostics - SummaryLines) mDiagnostics.erase(mDiagnostics.begin());
        mDiagnostics.push_back(std::move(text));
    }
} // namespace perlin::ui::engine_host
