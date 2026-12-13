#pragma once
#include "client/ui/engine/UiTypes.hpp"
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <optional>
#include <string>
namespace perlin::ui::engine {
    enum class PreviewKind : std::uint8_t {
        PaperDoll,
        Player,
        Horse,
        Item,
        Hotbar,
        FlyingItem,
        EnchantingBook,
        Equipment,
        ActorPortrait,
        Structure,
        Panorama,
        Bundle
    };
    struct ItemIconKey {
        std::string mItem{};
        std::uint32_t mVariant{};
        std::uint32_t mCount{};
        bool mEnchanted{};
    };
    struct ItemIcon {
        UiTextureHandle mTexture{};
        glm::vec4 mUvRect{ 0.f, 0.f, 1.f, 1.f };
    };
    struct PreviewRequest {
        PreviewKind mKind{};
        std::uint64_t mSubject{};
        ItemIconKey mItem{};
        glm::uvec2 mExtent{};
        glm::vec2 mRotation{};
    };
    class IPreviewRenderService {
    public:
        virtual ~IPreviewRenderService() = default;
        [[nodiscard]] virtual PreviewTicket request(const PreviewRequest& request) = 0;
        [[nodiscard]] virtual std::optional<UiTextureHandle> poll(PreviewTicket ticket) = 0;
        virtual void release(PreviewTicket ticket) = 0;
    };
    class IItemIconService {
    public:
        virtual ~IItemIconService() = default;
        [[nodiscard]] virtual std::optional<ItemIcon> icon(const ItemIconKey& key) = 0;
    };
} // namespace perlin::ui::engine
