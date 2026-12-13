#pragma once
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
namespace perlin::ui::engine {
    struct MenuMediaState;
    struct MenuSplashState;
    struct MenuCreditBlock {
        std::string mText{};
        std::string mImage{};
        glm::vec2 mImageSize{};
        std::uint32_t mColor{ 0xffffffffu };
        float mGapAfter{};
        bool mCentered{ true };
    };
    struct MenuCredits {
        glm::vec2 mTitleSize{ 128, 32 };
        std::vector<MenuCreditBlock> mPoem{};
        std::vector<MenuCreditBlock> mCredits{};
        std::vector<MenuCreditBlock> mQuote{};
    };
    struct MenuBannerLayer {
        std::string mTexture{};
        std::uint32_t mDye{ 0xffffffffu };
    };
    struct MenuBanner {
        MenuBannerLayer mBase{};
        std::vector<MenuBannerLayer> mPatterns{};
        glm::vec4 mFrontUv{ 0, 0, 1, 1 };
        float mAspect{ .5f };
    };
    struct MenuState {
        std::shared_ptr<const MenuMediaState> mMedia{};
        std::shared_ptr<const MenuSplashState> mSplash{};
        std::shared_ptr<const MenuCredits> mCredits{};
        std::unordered_map<std::string, MenuBanner> mBanners{};
        std::vector<std::string> mDebugLines{};
        bool mDebugEnabled{};
        std::optional<std::int64_t> mTrialTicks{};
        std::string mFilteredPlayerName{};
    };
} // namespace perlin::ui::engine
