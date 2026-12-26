#pragma once
#include "client/ui/Notifications.hpp"
#include "client/ui/Scene.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace perlin {
    class RenderContext;
    struct Texture;
}

namespace perlin::ui {
    class UiBackend {
    public:
        UiBackend();
        ~UiBackend();

        bool Initialize(RenderContext& renderer);
        void Shutdown();
        bool Ready() const {
            return ready;
        }
        using ImageSource = std::function<bool(const std::string& url, Texture& image)>;
        void SetImageSource(ImageSource source);

        void Resize(int guiW, int guiH, int scale);
        const SceneDoc& Document() const;
        bool SetDocument(const Scene& scene, std::string& error);
        bool SetDocument(SceneDoc&& doc, std::string& error);
        bool SetDocument(const SceneDoc& doc, std::string& error) {
            return SetDocument(doc.scene, error);
        }
        bool SetOverlay(const Scene& scene, std::string& error);
        bool SetOverlay(const SceneDoc& doc, std::string& error) {
            return SetOverlay(doc.scene, error);
        }
        bool SetOverlay(SceneDoc&& doc, std::string& error);
        void ClearOverlay();
        std::string AddGalleryImage(Texture texture);
        // Detached outgoing forms render without participating in hover or input.
        bool DetachOverlay(std::chrono::steady_clock::time_point deadline);
        bool SetExitOverlay(const SceneDoc& doc, std::string& error);
        void ClearExitOverlay();
        bool HasExitOverlay() const;
        bool SetPluginLayer(const Scene& scene, std::string& error);
        bool SetPluginLayer(const SceneDoc& doc, std::string& error) {
            return SetPluginLayer(doc.scene, error);
        }
        void ClearPluginLayer();
        bool SetServerLayer(const Scene& scene, std::string& error);
        bool SetServerLayer(const SceneDoc& doc, std::string& error) {
            return SetServerLayer(doc.scene, error);
        }
        void ClearServerLayer();
        Notifications::Target RenderNotification(Notifications::Frame frame, bool menuCard, float pointerX,
                                                 float pointerY, bool titleFooter);
        void SetPrimaryDown(bool down);
        bool HasPluginLayer() const;
        bool HasOverlay() const;
        void MoveOverlayElement(const char* id, int guiX, int guiY);

        void MouseMove(float guiX, float guiY);
        std::string OverlayHover();
        SceneHit OverlayHit();
        std::string OverlayHoveredAnimatedWidget();
        // Where the overlay leaves room for a 3D model, in GUI units.
        struct ModelPreview {
            float x = 0, y = 0, w = 0, h = 0;
            float clipLeft = 0, clipTop = 0, clipRight = 0, clipBottom = 0;
            bool followsCursor = false, turnsWithDrag = false;
            std::optional<int64_t> actorId;
        };
        std::vector<ModelPreview> OverlayModels();
        bool OverlayHoverClickSound(std::string& name, float& volume, float& pitch);
        std::string HoverLink();
        void Update();
        void Render();
        void ReloadTextures();
        void UnloadDocuments();

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
        bool ready = false;
    };
}
