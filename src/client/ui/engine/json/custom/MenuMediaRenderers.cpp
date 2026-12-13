#include "client/ui/engine/json/custom/MenuMediaRenderers.hpp"
#include "client/ui/engine/MenuMedia.hpp"
#include "client/ui/engine/MenuState.hpp"
#include "client/ui/engine/util/Gif.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace perlin::ui::engine::json {
    namespace {
        const MenuMediaState* media(const CustomContext& c) {
            if (!c.mInputs.mHud || !c.mInputs.mHud->mMenu) return nullptr;
            return c.mInputs.mHud->mMenu->mMedia.get();
        }
        class MediaTexture {
        public:
            explicit MediaTexture(IUiRenderBackend& backend) : mBackend{ backend } {
            }
            ~MediaTexture() {
                this->reset();
            }
            MediaTexture(const MediaTexture&) = delete;
            MediaTexture& operator=(const MediaTexture&) = delete;
            void reset() {
                if (this->mId != UiTextureId{}) this->mBackend.destroy(std::exchange(this->mId, UiTextureId{}));
            }
            UiTextureId id() const {
                return this->mId;
            }
            bool upload(glm::uvec2 size, std::span<const std::byte> rgba) {
                if (this->mId == UiTextureId{}) this->mId = this->mBackend.createTextureArray({ size, 1, UiPixelFormat::Rgba8 });
                if (this->mId == UiTextureId{}) return false;
                this->mBackend.writeTexture(this->mId, 0, { {}, size }, rgba);
                return true;
            }

        private:
            IUiRenderBackend& mBackend;
            UiTextureId mId{};
        };
        class AnimatedGif final : public HudPainter {
        public:
            explicit AnimatedGif(HudRenderServices services) : HudPainter{ services }, mTexture{ services.mUi.mBackend } {
            }

        private:
            MediaTexture mTexture;
            struct Result {
                std::optional<GifImage> mImage{};
            };
            std::shared_ptr<Result> mPending{};
            std::shared_ptr<const std::vector<std::byte>> mBytes{};
            UiJobHandle mJob{};
            std::uint64_t mRevision{};
            std::uint64_t mGeneration{};
            std::uint64_t mJobGeneration{};
            std::string mPath{};
            bool mAttempted{};
            std::optional<GifImage> mImage{};
            std::vector<double> mEnds{};
            double mElapsed{};
            std::optional<std::size_t> mShown{};
            void select(const std::string& path, const MenuGifSource& source) {
                if (this->mPath == path && this->mRevision == source.mRevision && this->mBytes == source.mBytes) return;
                this->mTexture.reset();
                this->mImage.reset();
                this->mShown.reset();
                this->mEnds.clear();
                this->mElapsed = 0;
                this->mAttempted = false;
                this->mPath = path;
                this->mBytes = source.mBytes;
                this->mRevision = source.mRevision;
                ++this->mGeneration;
            }
            bool collect() {
                auto& jobs = this->mServices.mUi.mJobs;
                if (!this->mPending || !jobs.done(this->mJob)) return false;
                auto result = std::move(this->mPending);
                if (this->mJobGeneration != this->mGeneration || !result->mImage) return false;
                this->mImage = std::move(result->mImage);
                double end{};
                const auto fallback = std::max(1U, this->mServices.mSwitches.mGifZeroDelayMs);
                for (const auto& frame : this->mImage->mFrames) {
                    end += frame.mDelayCentiseconds ? frame.mDelayCentiseconds * 10U : fallback;
                    this->mEnds.push_back(end);
                }
                return true;
            }
            void paint(const CustomContext& c, float dt) override {
                const auto path = hudString(c, "#gif_path");
                const auto* snapshot = media(c);
                MenuGifSource source;
                if (snapshot) {
                    const auto found = snapshot->mGifs.find(path);
                    if (found != snapshot->mGifs.end()) source = found->second;
                }
                this->select(path, source);
                bool started = this->collect();
                if (!this->mPending && !this->mAttempted && this->mBytes) {
                    this->mAttempted = true;
                    this->mJobGeneration = this->mGeneration;
                    this->mPending = std::make_shared<Result>();
                    this->mJob = this->mServices.mUi.mJobs.submit([bytes = this->mBytes, result = this->mPending] {
                        result->mImage = decodeGif(*bytes);
                    });
                    started = this->collect();
                }
                if (!this->mImage) return;
                const auto duration = this->mEnds.back();
                if (!started && !hudFlag(c, "#pause_gif")) this->mElapsed += static_cast<double>(dt) * 1000;
                const auto loops = this->mImage->mRepeats;
                const auto total = duration * (1. + loops.value_or(0));
                auto index = this->mEnds.size() - 1;
                if ((loops && !*loops) || this->mElapsed < total) {
                    const auto within = std::fmod(this->mElapsed, duration);
                    if (loops && !*loops) this->mElapsed = within;
                    index = static_cast<std::size_t>(
                        std::upper_bound(this->mEnds.begin(), this->mEnds.end(), within) - this->mEnds.begin()
                    );
                } else
                    this->mElapsed = total;
                if (this->mShown != index) {
                    const auto& pixels = this->mImage->mFrames[index].mPixels;
                    if (!this->mTexture.upload(
                            { this->mImage->mWidth, this->mImage->mHeight }, std::as_bytes(std::span{ pixels })
                        ))
                        return;
                    this->mShown = index;
                }
                this->mask(this->mTexture.id(), c.mRect);
            }
        };
        class ProfileImage final : public HudPainter {
        public:
            explicit ProfileImage(HudRenderServices services) : HudPainter{ services }, mTexture{ services.mUi.mBackend } {
            }

        private:
            MediaTexture mTexture;
            std::string mSelector{};
            MenuProfileImage mSource{};
            void paint(const CustomContext& c, float) override {
                const auto selected = hudString(c, "#profile_image_options");
                const auto* snapshot = media(c);
                MenuProfileImage source;
                if (snapshot) {
                    const auto found = snapshot->mProfiles.find(selected);
                    if (found != snapshot->mProfiles.end()) source = found->second;
                }
                if (source.mRgba != this->mSource.mRgba || source.mRevision != this->mSource.mRevision
                    || source.mSize != this->mSource.mSize || selected != this->mSelector) {
                    this->mTexture.reset();
                    this->mSource = source;
                    this->mSelector = selected;
                }
                if (!source.mRgba || !source.mSize.x || !source.mSize.y) return;
                constexpr std::uint64_t MaxPixels{ 4U << 20 };
                const auto count = static_cast<std::uint64_t>(source.mSize.x) * source.mSize.y;
                if (count > MaxPixels || count * 4 != source.mRgba->size()) return;
                if (this->mTexture.id() == UiTextureId{}) {
                    auto rgba = *source.mRgba;
                    for (std::size_t p = 0; p < rgba.size(); p += 4) {
                        const auto alpha = std::to_integer<unsigned>(rgba[p + 3]);
                        for (unsigned k = 0; k < 3; ++k)
                            rgba[p + k] = static_cast<std::byte>((std::to_integer<unsigned>(rgba[p + k]) * alpha + 127) / 255);
                    }
                    if (!this->mTexture.upload(source.mSize, rgba)) return;
                }
                this->mask(this->mTexture.id(), c.mRect);
            }
        };
    } // namespace
    void registerMenuMedia(CustomRendererRegistry& registry, HudRenderServices services) {
        registry.add("animated_gif_renderer", [services] { return std::make_unique<AnimatedGif>(services); });
        registry.add("profile_image_renderer", [services] { return std::make_unique<ProfileImage>(services); });
    }
} // namespace perlin::ui::engine::json
