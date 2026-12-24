#include "client/ui/UiLayout.hpp"
#include "client/ui/BackdropPolicy.hpp"
#include "client/ui/TenFont.hpp"

namespace perlin::ui {
    namespace {
        constexpr int kMaxAnimationPasses = 8;

        void DiscardPreviewNotifications(const jsonui::engine::UiServices& host) {
            // Perlin does not consume the standalone previewer's notification queue.
            if (host.anim)
                host.anim->notifications = {};
        }

        jsonui::engine::UiServices HostServices(const UiData& data, const UiServices& services) {
            auto host = static_cast<const jsonui::engine::UiServices&>(services);
            host.hostWidgetPresentation = true;
            host.cacheHostReads = true;
            if (!host.resolveFont)
                host.resolveFont = TenFont::Resolve;
            if (!host.alphaOverride) {
                host.alphaOverride = [&data](std::string_view reference,
                                             std::string_view path) -> std::optional<float> {
                    json::Value value;
                    const auto bound = [&](const char* name) -> std::optional<float> {
                        if (data.Global(name, value) && value.IsNumber())
                            return static_cast<float>(value.NumberOr());
                        return std::nullopt;
                    };
                    if (IsHudTextBackdrop(reference, path))
                        if (auto alpha = bound("#hud_text_background_alpha"))
                            return alpha;
                    if (reference.contains("chat"))
                        if (auto alpha = bound("#chat_alpha"))
                            return alpha;
                    if (HasPersistentHudTextBackdrop(reference) || HasPersistentHudTextBackdrop(path))
                        return 1.0f;
                    if (reference.contains("item_name"))
                        if (auto alpha = bound("#item_name_alpha"))
                            return alpha;
                    if (reference.contains("actionbar"))
                        if (auto alpha = bound("#actionbar_alpha"))
                            return alpha;
                    if (reference.contains("title"))
                        if (auto alpha = bound("#title_alpha"))
                            return alpha;
                    return std::nullopt;
                };
            }
            return host;
        }
    }

    std::unique_ptr<LNode> EvaluateTree(const Node& root, const UiData& data, const UiServices& services,
                                        float guiW, float guiH) {
        const auto host = HostServices(data, services);
        auto result = jsonui::engine::EvaluateTree(root, data, host, guiW, guiH);
        for (int pass = 1; pass < kMaxAnimationPasses && host.anim && host.anim->replayNeeded; ++pass)
            result = jsonui::engine::EvaluateTree(root, data, host, guiW, guiH);
        DiscardPreviewNotifications(host);
        return result;
    }

    const LNode* EvaluateTree(const Node& root, const UiData& data, const UiServices& services,
                              EvaluationCache& cache, float guiW, float guiH) {
        const auto host = HostServices(data, services);
        const LNode* result = jsonui::engine::EvaluateTree(root, data, host, cache, guiW, guiH);
        for (int pass = 1; pass < kMaxAnimationPasses && host.anim && host.anim->replayNeeded; ++pass)
            result = jsonui::engine::EvaluateTree(root, data, host, cache, guiW, guiH);
        DiscardPreviewNotifications(host);
        return result;
    }
}
