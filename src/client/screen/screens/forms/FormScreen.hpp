#pragma once
#include "client/screen/OverlayScreen.hpp"
#include "client/screen/ScreenHost.hpp"
#include "client/screen/Frame.hpp"
#include <chrono>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>
#include <string>
#include <memory>
#include <vector>

#include "client/systems/input/InputManager.hpp"
#include "client/ui/JsonUi.hpp"
#include "client/ui/PackWidgets.hpp"
#include "client/ui/FormInteraction.hpp"
#include "client/systems/multiplayer/DduiState.hpp"
#include "client/ui/Scene.hpp"
#include "client/ui/SceneEmit.hpp"
#include "client/ui/UiLayout.hpp"
#include "client/screen/screens/books/BookScreen.hpp"

namespace perlin {
    struct Texture;
}

namespace perlin::ui {
    struct FormElement {
        enum class Kind {
            Label,
            Header,
            Divider,
            Input,
            Toggle,
            Slider,
            StepSlider,
            Dropdown,
            Button,
            Spacer
        };
        Kind kind = Kind::Label;
        std::string text, placeholder, value, wirePath, description;
        bool visible = true, disabled = false;
        bool flag = false;
        double number = 0, min = 0, max = 1, step = 1;
        int index = 0;
        std::vector<std::string> options;
        std::vector<double> optionValues;
        mutable float trackX = 0, trackW = 0;
    };

    struct FormModel {
        enum class Type { Simple, Modal, Custom };
        uint32_t id = 0;
        Type type = Type::Simple;
        std::string title, content, button1, button2, submit;
        std::vector<FormButton> buttons;
        std::vector<FormElement> elements;
        // Of the items that buttons show in place of an image, by their number on this server.
        std::unordered_map<int, std::string> itemNames;
        bool ddui = false, showClose = true;
        int focus = -1;
        int openDropdown = -1;
    };

    inline constexpr const char* kFormCloseId = "close";

    // Packs show an item by its number and data value, packed into one integer.
    struct PackedItem {
        int id = 0, aux = 0;
        static PackedItem From(int packed) {
            constexpr int auxBits = 16, auxMask = (1 << auxBits) - 1;
            return {packed >> auxBits, packed & auxMask};
        }
    };

    class FormUi {
    public:
        FormUi();
        ~FormUi();
        void Reset();
        void Warm(const std::vector<std::string>& packDirs, int scale = 1);
        bool Ready() const {
            return state.load() == 2;
        }
        uint64_t Revision() const {
            return revision;
        }
        bool WaitReady(int timeoutMs);
        // True when the last Build found the evaluated layout and the edit fields unchanged since
        // the scene it last emitted: `doc` was left empty and the current overlay is still right.
        bool LastBuildUnchanged() const {
            return lastBuildUnchanged;
        }
        bool ScrollOnly(const FormModel& form, int guiW, int guiH, float scroll, SceneDoc& doc);
        bool Build(const FormModel& form, int guiW, int guiH, float scroll, SceneDoc& doc,
                   float& contentHeight, float& viewHeight, bool reuseUnchanged = false);
        const std::string& Problem() const {
            return problem;
        }

        bool Building() const {
            return state.load() == 1;
        }

        bool ServerStyled() const {
            return Ready() && library.RootCount() > 3 &&
                   library.DefinedBefore("server_form", library.RootCount() - 3);
        }

        bool Animating() const {
            return anim.animating;
        }
        bool SetWidgetInput(std::string path, bool pressed) {
            pressed = pressed && !path.empty();
            if (path == hoveredWidget && pressed == widgetPressed)
                return false;
            hoveredWidget = std::move(path);
            widgetPressed = pressed;
            widgetInput["#hovered"] = json::Value(!hoveredWidget.empty());
            widgetInput["#pressed"] = json::Value(pressed);
            return true;
        }
        bool HasAnimatedWidgets() const {
            return evalCache.Tree() && evalCache.Tree()->hasArtworkAnimation;
        }
        bool BeginExit() {
            if (anim.rootKey.empty() || !anim.observedEvents.contains("screen.exit_pop"))
                return false;
            anim.now = std::chrono::duration<double>(std::chrono::steady_clock::now() - animStart).count();
            anim.Fire("screen.exit_pop");
            return true;
        }
        bool ExitAnimating() const {
            return anim.TransitionActive("screen.exit_pop");
        }
        std::chrono::steady_clock::time_point ExitDeadline() const {
            const double duration = anim.now + anim.TransitionRemaining("screen.exit_pop");
            return animStart + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                   std::chrono::duration<double>(duration));
        }
        float ScrollSpeed() const {
            return emitter.ScrollSpeed();
        }
        const SceneEmitter::ScrollThumb& Thumb() const {
            return emitter.Thumb();
        }
        bool SelectTab(std::string_view command) {
            return SelectRadio(command, radioSelection);
        }
        // Flips a toggle of the pack or starts typing in one of its text boxes.
        bool PressWidget(std::string_view command);
        // Types into the pack's text box. False when none has the keyboard.
        bool Type(const InputManager::Typed& typed);
        bool Editing() const {
            return widgets.editing();
        }
        bool StopEditing() {
            return widgets.stopEditing();
        }
        // Turns the image and text cyclers that listen to a pack button's event.
        bool TurnPages(std::string_view command) {
            return evalCache.Tree() &&
                   TurnCyclerPages(*evalCache.Tree(), PackButtonEvent(command), cyclerPages);
        }
        // The command of the button bound to hotbar key `slot` (1 to 9), or an empty string.
        std::string HotbarShortcut(int slot) const {
            return evalCache.Tree() ? ShortcutCommand(*evalCache.Tree(), "button.slot" + std::to_string(slot))
                                    : std::string();
        }
        // A form that takes the place of another one is there at once, without its entrance animation.
        void BeginForm(bool replaces = false) {
            skipEntrance = replaces;
            radioSelection.clear();
            cyclerPages.clear();
            lastBuildDigest = 0;
            emitter.ClearScrollIndex();
            SetWidgetInput({}, false);
            ClearWidgets();
            // Plain forms can validate and reuse the previous tree. Never
            // reuse memo pointers into binding or animation state across opens.
            if (!anim.bindingRecs.empty() || !anim.recs.empty() || anim.animating || anim.replayNeeded ||
                !anim.activeWidgetArtwork.empty() || !anim.destroyed.empty()) {
                evalCache.Reset();
                anim = AnimHost{};
            } else {
                auto key = std::move(anim.rootKey);
                anim = AnimHost{};
                anim.rootKey = std::move(key);
                if (!anim.rootKey.empty())
                    anim.Fire("screen.entrance_push");
            }
            buttonValidation = {};
            textValidation = {};
            animStart = std::chrono::steady_clock::now();
        }

    private:
        void ShowWidgets();
        void ClearWidgets();

        UiLibrary library;
        std::unique_ptr<Node> tree, modalTree;
        EvaluationCache evalCache;
        uint64_t lastBuildDigest = 0, pendingDigest = 0;
        bool lastBuildUnchanged = false;
        SceneEmitter emitter;
        FormContentGate buttonValidation, textValidation;
        UiServices services;
        std::unordered_map<std::string, int> radioSelection;
        CyclerPages cyclerPages;
        PackWidgets widgets;
        const FormModel* shown = nullptr; // during Build and ScrollOnly
        std::string hoveredWidget;
        Vars widgetInput;
        bool widgetPressed = false, skipEntrance = false;
        AnimHost anim;
        std::unordered_map<std::string, json::Value> animCache;
        FactoryTemplates factoryTemplates;
        std::chrono::steady_clock::time_point animStart = std::chrono::steady_clock::now();
        std::string problem;
        std::thread worker;
        std::atomic<int> state{0};
        uint64_t revision = 0;
        std::string key;
    };

    bool FormImageReady(const std::string& url);
    bool LoadFormImage(const std::string& url, Texture& out);
    uint32_t FormImageVersion();
    bool FormDrag(FormModel& form, int index, float guiX);
    int FormSliderAt(const std::string& hoverId);
    bool ParseForm(uint32_t id, const std::string& json, FormModel& out);
    SceneDoc BuildFormScene(const FormModel& form, int guiW, int guiH, float scroll, float& contentHeight,
                            float& viewHeight);
    bool FormClick(FormModel& form, const std::string& id, std::string& response);
    void NameFormItems(FormModel& form, const std::function<std::string(int id)>& nameOf);

    bool FormDismissDropdown(FormModel& form, const std::string& hoverId);
    std::string FormCustomResponse(const FormModel& form);
    bool FormEdit(FormModel& form, const InputManager::Typed& t);
}

namespace perlin::screen {
    struct FormScreen : OverlayScreen {
        FormScreen(Id id, Traits traits, const Host& host) : OverlayScreen(id, traits), host(host) {}
        Claim Update(Frame& frame) override;
        void Leave(GameSession* live) override;

        ui::FormModel model;
        std::optional<ui::BookScreenModel> book;
        bool WantsKeyboard() const {
            return (book && book->WantsKeyboard()) || ui.Editing();
        }
        ui::FormUi ui;
        bool engine = false, engineFailed = false;
        uint64_t uiRevision = 0;
        struct FormStamp {
            uint32_t id;
            int focus, dropdown;
            uint64_t images, language, assets, font, ten;
            int width, height;
            bool engine;
            bool operator==(const FormStamp&) const = default;
        } lastFormStamp{};
        float presentedScroll = 0;
        float scroll = 0.0f, contentH = 0.0f, viewH = 0.0f;
        int dragSlider = -1;
        ui::JsonScrollDrag scrollDrag;
        float mouseX = 0.0f, mouseY = 0.0f; // in GUI units
        std::chrono::steady_clock::time_point lastWarm, lastAnim;
        std::chrono::milliseconds animDelay{33};
        bool previewOpened = false, closing = false;
        // A button often leads to another form. The answered one stays in view until then.
        std::optional<std::chrono::steady_clock::time_point> answeredUntil;

        std::optional<ui::DduiScreen> ddui;
        uint64_t dduiRevision = UINT64_MAX;

    private:
        // The command of the first hotbar key in `typed` that the form binds to a button.
        std::string TypedShortcut(const std::vector<InputManager::Typed>& typed) const;
        void Respond(GameSession* live, const std::string* response);
        void UpdateForm(ui::Hud& hud, GameSession* live, int fbW, int fbH);
        bool UpdateBook(ui::Hud& hud, GameSession* live, int fbW, int fbH);
        const Host& host;
    };
}
