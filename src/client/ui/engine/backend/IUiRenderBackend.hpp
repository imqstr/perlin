#pragma once
#include "client/ui/engine/UiTypes.hpp"
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <span>
namespace perlin::ui::engine {
    struct UiQuad {
        glm::vec4 mRect{};
        glm::vec4 mUvRect{};
        std::uint32_t mColor{};
        std::uint32_t mTexture{};
        std::uint16_t mClip{};
        std::uint16_t mAnimation{};
        std::uint32_t mFlags{};
    };
    static_assert(sizeof(UiQuad) == 48);
    enum class UiMaterial : std::uint8_t {
        Premultiplied,
        InvertBlend
    };
    enum class UiBufferKind : std::uint8_t {
        Instances,
        Clips,
        Animations,
        Vertices
    };
    struct UiBackendFeatures {
        bool mBindlessTextures{};
        bool mGpuAnimation{};
        bool mGpuQuadExpansion{};
        std::uint32_t mBoundPageLimit{};
    };
    struct UiDrawRun {
        UiMaterial mMaterial{};
        std::uint32_t mFirstInstance{};
        std::uint32_t mInstanceCount{};
        std::uint32_t mPage{};
    };
    struct UiCustomPass {
        std::uint32_t mBeforeRun{};
        std::uint32_t mId{};
    };
    struct UiScreenDraw {
        UiBufferId mInstances{};
        UiBufferId mClips{};
        UiBufferId mAnimations{};
        std::span<const UiDrawRun> mRuns{};
        std::span<const UiCustomPass> mCustomPasses{};
    };
    enum class UiLayerKind : std::uint8_t {
        Screen,
        Transient,
        FlarialSlot
    };
    struct UiLayerDraw {
        UiLayerKind mKind{};
        UiScreenId mScreenId{};
        UiScreenDraw mDraw{};
    };
    struct UiFrameDraw {
        glm::uvec2 mExtent{};
        float mGuiScale{};
        double mTime{};
        std::span<const UiLayerDraw> mLayers{};
    };
    enum class UiPixelFormat : std::uint8_t {
        Rgba8
    };
    struct UiTextureArrayDesc {
        glm::uvec2 mSize{};
        std::uint32_t mSlices{};
        UiPixelFormat mFormat{};
    };
    class IUiRenderBackend {
    public:
        virtual ~IUiRenderBackend() = default;
        [[nodiscard]] virtual UiBackendFeatures features() const = 0;
        [[nodiscard]] virtual UiBufferId createBuffer(UiBufferKind kind, std::uint32_t elementCount) = 0;
        virtual void writeBuffer(UiBufferId buffer, std::uint32_t firstElement, std::span<const std::byte> data) = 0;
        [[nodiscard]] virtual UiTextureId createTextureArray(const UiTextureArrayDesc& desc) = 0;
        virtual void
        writeTexture(UiTextureId texture, std::uint32_t slice, const UiPixelRect& rect, std::span<const std::byte> pixels) = 0;
        virtual void destroy(UiBufferId buffer) = 0;
        virtual void destroy(UiTextureId texture) = 0;
        virtual void submit(const UiFrameDraw& frame) = 0;
    };
} // namespace perlin::ui::engine
