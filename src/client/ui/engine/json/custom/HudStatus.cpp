#include "client/ui/engine/json/custom/HudStatus.hpp"
#include "client/ui/engine/HudSnapshot.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/custom/HudPainter.hpp"
#include "client/ui/engine/json/custom/ICustomRenderer.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <limits>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::ui::engine::json {
    namespace {
        constexpr int IconsPerRow{ 10 }, IconPitch{ 8 }, RowPitch{ 10 }, MaxIcons{ 4096 };
        constexpr glm::vec2 IconSize{ 9, 9 };
        int points(float value) {
            if (!std::isfinite(value) || value <= 0) return 0;
            return static_cast<int>(
                std::min(std::ceil(static_cast<double>(value)), static_cast<double>(std::numeric_limits<int>::max()))
            );
        }
        int slotsFor(int value) {
            return value / 2 + value % 2;
        }
        bool active(const HudState& h, std::uint32_t id) {
            return std::ranges::any_of(
                std::span<const HudEffect>(h.mEffects).first(std::min(h.mEffects.size(), MaxHudEffectRecords)),
                [&](const HudEffect& e) { return e.mId == id && (e.mInfinite || e.mDurationTicks != 0); }
            );
        }
        std::uint64_t wallTick(double seconds) {
            if (!(seconds >= 0) || seconds >= static_cast<double>(std::numeric_limits<std::uint64_t>::max()) / 20.) return 0;
            return static_cast<std::uint64_t>(seconds * 20.);
        }
        struct SpriteSet {
            std::array<UiTextureHandle, 20> mTextures{};
            bool mReady{ true };
            template <std::size_t N>
            SpriteSet(IUiAssets& assets, const std::array<std::string_view, N>& paths, std::string_view dir = "textures/ui/") {
                static_assert(N <= 20);
                for (std::size_t i{}; i < N; ++i) {
                    auto found = assets.texture(std::string(dir) + std::string(paths[i]));
                    if (found.mStatus != UiAssetStatus::Ready) this->mReady = false;
                    this->mTextures[i] = found.mHandle;
                }
            }
        };
        struct HeartState {
            int mMax{};
            int mNow{};
            int mPrevious{};
            int mAbsorption{};
            int mHurt{};
            int mVariant{};
            bool mRegen{};
            bool mClassic{};
            bool mHardcore{};
        };
        class Hearts final : public HudPainter {
        public:
            Hearts(HudRenderServices services, bool mount) : HudPainter{ services }, mMount{ mount } {
            }

        private:
            bool mMount{};
            std::optional<HeartState> mLast{};
            std::optional<bool> mHardcoreFolder{};
            std::uint64_t mLastTick{};
            void paint(const CustomContext& c, float) override {
                const auto* h = c.mInputs.mHud;
                if (!h) return;
                const auto& p = h->mPresentation;
                const bool player = p.mPlayerPresent && !p.mPlayerRemoved;
                HeartState state{};
                int extra{};
                if (this->mMount) {
                    if (!player || !p.mVehicle || !p.mVehicle->mMob) return;
                    const auto& v = *p.mVehicle;
                    state = { std::min(200, points(v.mMaxHealth)),
                              points(v.mHealth),
                              points(v.mLastHealth),
                              0,
                              v.mHurtTicks,
                              0,
                              v.mRegeneration,
                              p.mClassic,
                              false };
                    bool creative = p.mMode == HudGameMode::Creative, air = h->mAir < h->mMaxAir;
                    extra = p.mClassic ? (creative ? 16 : (air ? -10 : 0)) : (creative ? 0 : (air ? 20 : 10));
                } else {
                    if (player) {
                        constexpr std::uint32_t Regeneration{ 10 }, Poison{ 19 }, FatalPoison{ 25 }, Wither{ 20 };
                        const int variant = active(*h, Poison) || active(*h, FatalPoison) ? 1
                                            : active(*h, Wither)                          ? 2
                                            : std::abs(p.mFreeze - 1.f) <= 1.2e-7f        ? 3
                                                                                          : 0;
                        state = { points(h->mMaxHealth),    points(h->mHealth), points(p.mPreviousHealth),
                                  points(h->mAbsorption),   p.mHurtTicks,       variant,
                                  active(*h, Regeneration), p.mClassic,         h->mHardcore };
                        this->mLast = state;
                        this->mLastTick = wallTick(c.mInputs.mTimeSeconds);
                    }
                    if (!p.mShowHealth || !this->mLast) return;
                    state = *this->mLast;
                }
                if (!c.mTransient) return;
                state.mNow = std::min(state.mNow, state.mMax);
                state.mPrevious = std::min(state.mPrevious, state.mMax);
                const int hearts = this->mMount ? state.mMax / 2 : slotsFor(state.mMax);
                const int n =
                    static_cast<int>(std::min<std::int64_t>(MaxIcons, std::int64_t{ hearts } + slotsFor(state.mAbsorption)));
                const auto tick = this->mMount ? wallTick(c.mInputs.mTimeSeconds) : this->mLastTick;
                const auto wave = state.mRegen ? static_cast<int>(tick % (static_cast<std::uint64_t>(state.mMax) + 5)) : -1;
                std::mt19937 random{ std::uint32_t(tick) * 312871u };
                std::vector<UiRect> positions(n);
                for (int i = n - 1; i >= 0; --i) {
                    const int jitter = state.mNow <= 4 ? static_cast<int>(random() & 1u) - 1 : 0;
                    const int y =
                        (state.mClassic ? -RowPitch : RowPitch) * (i / IconsPerRow) + extra + jitter + (i == wave ? 2 : 0);
                    auto origin = c.mRect.mOrigin;
                    if (this->mMount) origin = { std::trunc(origin.x), std::trunc(origin.y) };
                    const int col = i % IconsPerRow;
                    positions[i] = {
                        origin + glm::vec2{ this->mMount ? -IconPitch * (col + 1) : IconPitch * col, y },
                          IconSize
                    };
                }
                constexpr std::array<std::string_view, 20> Player{ "heart_background",
                                                                   "heart_blink",
                                                                   "heart",
                                                                   "poison_heart",
                                                                   "wither_heart",
                                                                   "freeze_heart",
                                                                   "heart_flash",
                                                                   "poison_heart_flash",
                                                                   "wither_heart_flash",
                                                                   "freeze_heart_flash",
                                                                   "heart_half",
                                                                   "poison_heart_half",
                                                                   "wither_heart_half",
                                                                   "freeze_heart_half",
                                                                   "heart_flash_half",
                                                                   "poison_heart_flash_half",
                                                                   "wither_heart_flash_half",
                                                                   "freeze_heart_flash_half",
                                                                   "absorption_heart",
                                                                   "absorption_heart_half" };
                constexpr std::array<std::string_view, 6> Mount{
                    "heart_background", "heart_blink",       "horse_heart",
                    "horse_heart_half", "horse_heart_flash", "horse_heart_flash_half"
                };
                if (!this->mHardcoreFolder) this->mHardcoreFolder = state.mHardcore;
                const auto sprites = this->mMount
                                         ? SpriteSet{ this->mServices.mUi.mAssets, Mount }
                                         : SpriteSet{ this->mServices.mUi.mAssets,
                                                      Player,
                                                      *this->mHardcoreFolder ? "textures/ui/hardcore/" : "textures/ui/" };
                if (!sprites.mReady) return;
                const bool flash = state.mHurt >= 10 && ((state.mHurt / 3) % 2);
                for (auto pos : positions)
                    this->image(sprites.mTextures[flash ? 1 : 0], pos);
                const auto layer = [&](int start, int amount, int full, int half) {
                    if (start >= n) return;
                    const int count = std::min(amount / 2, n - start);
                    for (int i{}; i < count; ++i)
                        this->image(sprites.mTextures[full], positions[start + i]);
                    if (amount % 2 && start + count < n) this->image(sprites.mTextures[half], positions[start + count]);
                };
                if (flash)
                    layer(0, state.mPrevious, this->mMount ? 4 : 6 + state.mVariant, this->mMount ? 5 : 14 + state.mVariant);
                layer(hearts, state.mAbsorption, state.mVariant == 2 ? 4 : 18, state.mVariant == 2 ? 12 : 19);
                layer(0, state.mNow, 2 + state.mVariant, this->mMount ? 3 : 10 + state.mVariant);
            }
        };
        enum class BarKind {
            Armor,
            Hunger,
            Bubbles,
            Jump,
            Dash
        };
        class StatusBar final : public HudPainter {
        public:
            StatusBar(HudRenderServices services, BarKind kind) : HudPainter{ services }, mKind{ kind } {
            }

        private:
            BarKind mKind;
            std::uint64_t mUpdates{};
            bool mPopReady{ true };
            std::mt19937 mRng{ 4919 };
            std::array<int, IconsPerRow> mShake{};
            void paint(const CustomContext& c, float) override {
                const auto* h = c.mInputs.mHud;
                if (!h) return;
                const auto& p = h->mPresentation;
                if (!c.mTransient) return;
                ++this->mUpdates;
                if (!p.mPlayerPresent || p.mPlayerRemoved) return;
                if (this->mKind == BarKind::Jump || this->mKind == BarKind::Dash) {
                    const bool replaced = hudFlag(c, "replaced_while_inactive");
                    if (!(this->mKind == BarKind::Jump ? isJumpBarVisible(*h, replaced) : isDashBarVisible(*h, replaced))) return;
                    if (this->mKind == BarKind::Dash && p.mVehicle->mDashCooldown) {
                        auto cooldown = this->texture("textures/ui/dash_cooldown");
                        if (cooldown.mStatus == UiAssetStatus::Ready) this->image(cooldown.mHandle, c.mRect);
                        return;
                    }
                    constexpr std::array<std::string_view, 2> Names{ "horse_jump_full", "horse_jump_empty" };
                    const SpriteSet sprites{ this->mServices.mUi.mAssets, Names };
                    const auto w = c.mRect.mSize.x;
                    if (!sprites.mReady || !(w > 0)) return;
                    const float filled = std::trunc(std::clamp(std::isfinite(p.mJumpCharge) ? p.mJumpCharge : 0.f, 0.f, 1.f) * w),
                                ratio = filled / w;
                    this->image(
                        sprites.mTextures[0],
                        {
                            c.mRect.mOrigin, { filled, c.mRect.mSize.y }
                    },
                        { 0, 0, ratio, 1 }
                    );
                    this->image(
                        sprites.mTextures[1],
                        {
                            c.mRect.mOrigin + glm::vec2(filled, 0), { w - filled, c.mRect.mSize.y }
                    },
                        { ratio, 0, 1 - ratio, 1 }
                    );
                    return;
                }
                int full{}, half{}, empty{}, offset{};
                std::array<std::string_view, 3> paths{};
                if (this->mKind == BarKind::Armor) {
                    auto total = std::int64_t{ points(h->mMaxHealth) }
                                 + (hudFlag(c, "#use_heart_offset", true) ? points(h->mAbsorption) : 0);
                    const int hearts = static_cast<int>(total / 2), slots = std::min(hearts, IconsPerRow);
                    offset = static_cast<int>(std::min<std::int64_t>(MaxIcons, (std::int64_t{ hearts } + 9) / 10))
                             * (p.mClassic ? -RowPitch : RowPitch);
                    const int armor = std::clamp(h->mArmor, 0, 20);
                    full = std::min(armor / 2, slots);
                    half = full < slots ? armor % 2 : 0;
                    empty = slots - full - half;
                    paths = { "armor_full", "armor_half", "armor_empty" };
                } else if (this->mKind == BarKind::Hunger) {
                    const int hunger = std::clamp(h->mFood, 0, 20);
                    full = hunger / 2;
                    half = hunger % 2;
                    empty = IconsPerRow;
                    this->shake(
                        h->mSaturation <= 0 && this->mUpdates % (3ULL * static_cast<unsigned>(std::max(h->mFood, 0)) + 1) == 0
                    );
                    if (!p.mShowHunger) return;
                    paths = active(*h, 17) ? std::array<std::string_view, 3>{ "hunger_effect_full",
                                                                              "hunger_effect_half",
                                                                              "hunger_effect_background" }
                                           : std::array<std::string_view, 3>{ "hunger_full", "hunger_half", "hunger_background" };
                } else {
                    const auto mode = p.mMode == HudGameMode::Default ? p.mWorldMode : p.mMode;
                    if (h->mMaxAir <= 0 || (p.mBreathing && h->mAir >= h->mMaxAir) || mode == HudGameMode::Creative
                        || mode == HudGameMode::Spectator) {
                        this->mPopReady = true;
                        return;
                    }
                    if (h->mAir >= h->mMaxAir)
                        full = 10;
                    else if (h->mAir > 0) {
                        full = std::clamp(static_cast<int>(std::ceil((double(h->mAir) - 2) * 10 / h->mMaxAir)), 0, 10);
                        half =
                            !p.mBreathing && full < 10 && static_cast<int>(std::ceil(double(h->mAir) * 10 / h->mMaxAir)) != full
                                ? 1
                                : 0;
                    }
                    empty = 10 - full - half;
                    if (half && this->mPopReady)
                        this->mServices.mUi.mSounds.play(
                            "hud.bubble.pop", .5f + .1f * std::max(empty - 2, 0), 1.f + .1f * std::max(empty - 4, 0)
                        );
                    this->mPopReady = !half;
                    this->shake(empty == 10);
                    paths = { "bubble", "bubble_pop", "bubble_empty" };
                }
                const SpriteSet sprites{ this->mServices.mUi.mAssets, paths };
                if (!sprites.mReady) return;
                auto group = [&](int first, int count, int sprite) {
                    for (int k = first; k < first + count; ++k) {
                        const int x = this->mKind == BarKind::Armor ? IconPitch * k : -IconPitch * (k + 1);
                        this->image(
                            sprites.mTextures[sprite], { c.mRect.mOrigin + glm::vec2(x, offset + this->mShake[k]), IconSize }
                        );
                    }
                };
                if (this->mKind == BarKind::Hunger) group(0, empty, 2);
                group(0, full, 0);
                group(full, half, 1);
                if (this->mKind != BarKind::Hunger) group(full + half, empty, 2);
            }
            void shake(bool activeShake) {
                for (auto& y : this->mShake)
                    y = activeShake ? static_cast<int>(this->mRng() & 1u) - 1 : 0;
            }
        };
    } // namespace
    void registerHudStatus(CustomRendererRegistry& registry, HudRenderServices services) {
        registry.add("heart_renderer", [services] { return std::make_unique<Hearts>(services, false); });
        registry.add("horse_heart_renderer", [services] { return std::make_unique<Hearts>(services, true); });
        for (auto [name, kind] : {
                 std::pair{ "armor_renderer",      BarKind::Armor   },
                 { "hunger_renderer",     BarKind::Hunger  },
                 { "bubbles_renderer",    BarKind::Bubbles },
                 { "horse_jump_renderer", BarKind::Jump    },
                 { "dash_renderer",       BarKind::Dash    }
        })
            registry.add(name, [services, kind] { return std::make_unique<StatusBar>(services, kind); });
    }
} // namespace perlin::ui::engine::json
