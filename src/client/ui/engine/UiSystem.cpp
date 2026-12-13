#include "client/ui/engine/UiSystem.hpp"
#include "client/ui/engine/UiTextEnvironment.hpp"
#include "client/ui/engine/draw/GeometryContext.hpp"
#include "client/ui/engine/draw/ScreenDraw.hpp"
#include "client/ui/engine/json/anim/AnimationSystem.hpp"
#include "client/ui/engine/json/bindings/BindingSystem.hpp"
#include "client/ui/engine/json/bindings/FactoryBindings.hpp"
#include "client/ui/engine/json/custom/HudRenderers.hpp"
#include "client/ui/engine/json/custom/InventoryRenderers.hpp"
#include "client/ui/engine/json/custom/MenuRenderers.hpp"
#include "client/ui/engine/json/defs/DefRepository.hpp"
#include "client/ui/engine/json/input/EditBuffer.hpp"
#include "client/ui/engine/json/input/InputHistory.hpp"
#include "client/ui/engine/json/screens/ScreenInput.hpp"
#include "client/ui/engine/json/screens/ScreenPresentation.hpp"
#include "client/ui/engine/json/screens/ScreenStack.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
namespace perlin::ui::engine {
    namespace {
        struct Visual {
            std::shared_ptr<const json::DefSet> mDefinitions;
            std::shared_ptr<const UiGlobalVariables> mGlobals;
            json::ControlTree mTree;
            json::FactoryBindings mFactories{};
            json::LayoutEngine mLayout;
            Visual(
                std::shared_ptr<const json::DefSet> defs, std::shared_ptr<const UiGlobalVariables> globals,
                const UiBehaviourSwitches& switches
            )
                : mDefinitions{ defs }, mGlobals{ std::move(globals) }, mTree{ std::move(defs), switches },
                  mLayout{ this->mTree, switches } {
            }
        };
        struct Runtime {
            std::shared_ptr<Visual> mVisual;
            json::ControlTree& mTree;
            json::BindingSystem mBindings;
            json::LayoutEngine& mLayout;
            json::AnimationSystem mAnimations;
            draw::ScreenDraw mDraw;
            draw::TransientDraw mTransient;
            json::ScreenPresentation mPresentation;
            Runtime(
                std::shared_ptr<Visual> visual, const json::DefSet& defs, json::IScreenLogic& logic, UiServices& services,
                text::FontSystem& fonts, json::CustomRendererRegistry& registry, const UiBehaviourSwitches& switches
            )
                : mVisual{ std::move(visual) }, mTree{ this->mVisual->mTree }, mBindings{ this->mTree, switches },
                  mLayout{ this->mVisual->mLayout },
                  mAnimations{ this->mTree, defs, this->mLayout, logic, services.mSounds, switches },
                  mDraw{ services, fonts, switches }, mTransient{ services, fonts, switches },
                  mPresentation{ this->mTree, this->mLayout, services, registry, switches } {
            }
        };
        struct Screen final : json::IScreenLogic {
            explicit Screen(UiBehaviourSwitches switches) : mInput(switches) {
            }
            UiScreenId mId{};
            std::string mName{};
            json::ScreenInput mInput{};
            json::ViewCommands mCommands{};
            std::shared_ptr<json::IScreenLogic> mOwner{};
            UiVariableScope mVariables{};
            std::unique_ptr<Runtime> mRuntime{};
            json::ScreenPolicy mPolicy{};
            bool mEntering{ true };
            bool mExiting{};
            mutable bool mDead{};
            bool mBuilt{};
            bool mPresented{};
            bool mCacheRequested{}, mExitRequested{};
            bool alive() const override {
                if (!this->mDead && (!this->mOwner || !this->mOwner->alive())) this->mDead = true;
                return !this->mDead;
            }
            void tick() override {
                if (this->alive()) this->mOwner->tick();
            }
            void readBinding(const json::BindingKey& k, json::PropertyBag& out) override {
                if (this->alive()) this->mOwner->readBinding(k, out);
            }
            json::ViewRequestBits sendEvent(const json::ScreenEventData& e) override {
                return this->alive() ? this->mOwner->sendEvent(e) : 0;
            }
            void setViewCommands(json::ViewCommands& commands) override {
                if (this->alive()) this->mOwner->setViewCommands(commands);
            }
            void screenVariables(UiVariableScope& out) const override {
                if (this->alive()) this->mOwner->screenVariables(out);
            }
            json::InputContext inputContext(const UiFrameInputs& frame) {
                auto& rt = *this->mRuntime;
                return { rt.mTree, rt.mLayout, rt.mAnimations, *this, this->mPolicy, frame };
            }
            json::ViewRequestBits requests(json::ViewRequestBits bits, const UiFrameInputs& frame) {
                if (!this->mRuntime || this->mDead) return bits;
                bits = this->mInput.apply(this->inputContext(frame), bits);
                if (bits & json::Refresh) {
                    this->mRuntime->mBindings.invalidate();
                    auto& tree = this->mRuntime->mTree;
                    for (json::ControlIndex i{}; i < tree.capacity(); ++i)
                        if (tree.alive(i)) {
                            tree.node(i).mLayoutDirty = true;
                            tree.node(i).mDrawDirty = true;
                        }
                }
                return bits;
            }
        };
        struct CachedScreen {
            std::string mName{};
            UiVariableScope mVariables{};
            std::shared_ptr<const UiGlobalVariables> mGlobals{};
            std::shared_ptr<Visual> mVisual{};
            json::ControlIndex mFocus{ json::NoControl };
        };
        bool sameGlobals(const std::shared_ptr<const UiGlobalVariables>& a, const std::shared_ptr<const UiGlobalVariables>& b) {
            if (a == b) return true;
            const UiGlobalVariables empty;
            return (a ? *a : empty) == (b ? *b : empty);
        }
    } // namespace
    struct UiSystem::State {
        UiServices& mServices;
        UiBehaviourSwitches mSwitches{};
        text::FontSystem mFonts;
        json::DefRepository mRepository;
        json::CustomRendererRegistry mRegistry{};
        std::vector<std::shared_ptr<Screen>> mScreens{};
        std::vector<std::shared_ptr<Screen>> mRetired{};
        std::vector<UiInputEvent> mInput{};
        std::size_t mInputTextBytes{};
        json::InputHistory mHistory{};
        std::vector<CachedScreen> mCache{};
        std::shared_ptr<const UiGlobalVariables> mGlobals{};
        UiContentSet mPending{};
        UiContentSet mContent{};
        std::uint32_t mNextId{};
        std::optional<std::uint64_t> mLastHurt{};
        bool mUpdating{};
        State(UiServices& services, UiBehaviourSwitches switches)
            : mServices{ services }, mSwitches{ switches }, mFonts{ services.mAssets, services.mJobs, services.mBackend },
              mRepository{ services.mJobs } {
            text::FontAccess::switches(this->mFonts, switches);
            json::registerHudRenderers(this->mRegistry, { services, this->mFonts, this->mSwitches, &this->mHistory });
            json::registerInventoryRenderers(this->mRegistry, services);
            json::registerMenuRenderers(this->mRegistry, { services, this->mFonts, this->mSwitches });
        }
        auto cached(const Screen& s, const std::shared_ptr<const UiGlobalVariables>& globals) {
            return std::ranges::find_if(this->mCache, [&](const auto& t) {
                return t.mName == s.mName && t.mVariables == s.mVariables && sameGlobals(t.mGlobals, globals);
            });
        }
        void cache(Screen& s) {
            if (!std::exchange(s.mCacheRequested, false) || !s.mRuntime || !s.mPolicy.mCache) return;
            auto& visual = s.mRuntime->mVisual;
            if (visual->mDefinitions != this->mRepository.current()) return;
            auto existing = this->cached(s, visual->mGlobals);
            if (existing != this->mCache.end()) this->mCache.erase(existing);

            const auto& tree = s.mRuntime->mTree;
            if (!tree.alive(tree.root())) return;
            if (this->mCache.size() >= 8) this->mCache.erase(this->mCache.begin());
            this->mCache.push_back({ s.mName, s.mVariables, visual->mGlobals, visual, s.mInput.focusedControl(tree) });
        }
        void build(Screen& s) {
            s.mInput.treeChanged(static_cast<bool>(s.mRuntime));
            s.mRuntime.reset();
            s.mBuilt = true;
            auto defs = this->mRepository.current();
            if (!defs) return;
            auto it = this->cached(s, this->mGlobals);
            std::shared_ptr<Visual> visual;
            if (it != this->mCache.end()) {
                visual = std::move(it->mVisual);
                s.mInput.restoreFocus(visual->mTree, it->mFocus);
                this->mCache.erase(it);
            } else {
                visual = std::make_shared<Visual>(defs, this->mGlobals, this->mSwitches);
                const UiGlobalVariables empty;
                if (!visual->mTree.build(s.mName, this->mGlobals ? *this->mGlobals : empty, s.mVariables)) return;
                visual->mLayout.useResources(this->mServices.mAssets, this->mFonts);
            }
            s.mPolicy = json::ScreenPolicy::read(visual->mTree);
            s.mRuntime = std::make_unique<Runtime>(
                std::move(visual), *defs, s, this->mServices, this->mFonts, this->mRegistry, this->mSwitches
            );
        }
        void advanceExit(Screen& s, const UiFrameInputs& frame, bool tickExisting = false) {
            const bool requested = std::exchange(s.mExitRequested, false);
            if (!requested && !(tickExisting && s.mExiting)) return;
            if (s.mDead) s.mOwner.reset();
            auto enabled = [&](const char* key) {
                if (!frame.mGlobals) return false;
                auto it = frame.mGlobals->mValues.find(key);
                return it != frame.mGlobals->mValues.end() && it->second == UiValue{ true };
            };
            s.mExiting = s.mRuntime && enabled("$feature_toggle_2") && enabled("$screen_animations")
                         && (!requested || (!s.mExiting && s.mRuntime->mAnimations.beginExit(frame.mTimeSeconds, s.mDead)));
            if (s.mExiting) {
                s.mRuntime->mAnimations.update(frame, true);
                s.mExiting = s.mRuntime->mAnimations.exiting();
            }
        }
        void frame(const UiFrameInputs& frame) {
            this->mRetired.clear();
            auto inputs = std::move(this->mInput);
            this->mInput.clear();
            this->mInputTextBytes = 0;
            const auto active = this->mScreens;
            for (auto& s : active) {
                this->advanceExit(*s, frame, true);
                if (!s->mExiting) this->cache(*s);
            }
            bool publish = this->mRepository.publish();
            if (publish) {
                this->mContent = std::move(this->mPending);
                this->mFonts.onFontsChanged(this->mContent.mFonts);
            }
            auto environment = frame.mGlobals ? frame.mGlobals->mText : nullptr;
            auto previous = this->mGlobals ? this->mGlobals->mText : nullptr;
            if (publish || environment != previous)
                text::FontAccess::language(
                    this->mFonts,
                    environment ? std::string_view(environment->mLocale) : std::string_view{},
                    this->mContent.mStrings
                );
            if (environment != previous) {
                text::TextMatchFilter matcher{};
                if (environment && environment->mMarkProfanity)
                    matcher = [environment](std::string_view raw, std::span<std::uint8_t> marks) {
                        environment->mMarkProfanity(raw, marks);
                    };
                text::FontAccess::filter(
                    this->mFonts,
                    environment && environment->mPlayerFiltering,
                    environment && environment->mLocalFiltering,
                    environment && environment->mTextContext,
                    std::move(matcher)
                );
            }
            text::FontAccess::update(this->mFonts, frame.mTimeSeconds, frame.mGuiScale);
            bool rebuild = publish || !sameGlobals(this->mGlobals, frame.mGlobals);
            this->mGlobals = frame.mGlobals;
            if (publish) this->mCache.clear();
            bool hurt = frame.mHud && this->mLastHurt && frame.mHud->mLastHurtTick > *this->mLastHurt;
            if (frame.mHud)
                this->mLastHurt = frame.mHud->mLastHurtTick;
            else
                this->mLastHurt.reset();
            bool stop = false;
            for (auto& s : active) {
                if (!s->alive()) continue;
                if (rebuild || !s->mBuilt) this->build(*s);
                if (hurt && s->mPolicy.mCloseOnHurt) {
                    s->mDead = true;
                    continue;
                }
                s->tick();
                stop |= (s->requests(0, frame) & json::ConsumeQueue) != 0;
            }
            std::vector<std::shared_ptr<Screen>> scenes;
            std::vector<json::StackEntry> entries;
            for (auto& s : active) {
                this->advanceExit(*s, frame);
                if (s->mExiting && s->mRuntime) {
                    entries.push_back({ s->mPolicy, true, false });
                    scenes.push_back(s);
                    continue;
                }
                if (!s->alive() || !s->mRuntime) continue;
                auto& rt = *s->mRuntime;
                (void)rt.mBindings.update(*s);
                const auto last = rt.mTree.lastIdentity();
                rt.mVisual->mFactories.update(rt.mTree, *s);
                if (rt.mTree.hasAutomaticFitGrid()) rt.mLayout.layout(frame);
                if (rt.mTree.lastIdentity() > last && s->alive()) (void)rt.mBindings.update(*s, last);
                stop |= (s->requests(0, frame) & json::ConsumeQueue) != 0;
                if (rt.mTree.node(rt.mTree.root()).mDrawDirty) s->mPolicy = json::ScreenPolicy::read(rt.mTree);
                if (s->alive()) {
                    const bool previousExitsForPush = !scenes.empty() && scenes.back()->mExiting && !scenes.back()->mDead;
                    entries.push_back({ s->mPolicy, s->mExiting, s->mEntering || previousExitsForPush });
                    scenes.push_back(s);
                }
            }
            auto order = json::ScreenStack::order(entries, this->mSwitches);
            std::vector<bool> accepts(scenes.size());
            for (auto i : order.mInput)
                accepts[i] = true;
            for (std::size_t i = 0; i < scenes.size(); ++i) {
                auto& s = *scenes[i];
                if (!s.alive()) continue;
                auto context = s.inputContext(frame);
                if (accepts[i])
                    stop |= (s.requests(s.mInput.beginFrame(context), frame) & json::ConsumeQueue) != 0;
                else
                    stop |= (s.requests(s.mInput.deactivate(context), frame) & json::ConsumeQueue) != 0;
            }
            for (const auto& input : inputs) {
                const auto observed = this->mHistory.observe(input);
                const bool menu = this->mSwitches.mUnverifiedInputUsesMenuRouting
                                  || !(
                                      std::holds_alternative<TextInput>(input) || std::holds_alternative<TextComposition>(input)
                                      || std::holds_alternative<PointerWheel>(input)
                                  );
                const auto& route = menu ? order.mInput : order.mOtherInput;
                for (auto index : route) {
                    if (stop && !menu) break;
                    auto& s = *scenes[index];
                    if (!s.alive() || !s.mRuntime) continue;
                    auto bits = s.mInput.dispatch(input, s.inputContext(frame), observed.mPrevious);
                    bits = s.requests(bits, frame);
                    if (menu) {
                        stop |= (bits & json::ConsumeQueue) != 0;
                        continue;
                    }
                    if (bits & json::ConsumeQueue) {
                        stop = true;
                        break;
                    }
                    if (bits & json::ConsumeDispatch) break;
                }
                if (observed.mReleased) {
                    for (auto index : order.mInput) {
                        auto& s = *scenes[index];
                        if (s.alive() && s.mRuntime) s.mInput.releasePending(s.inputContext(frame), *observed.mReleased);
                    }
                }
            }
            for (auto i : order.mInput) {
                auto& s = *scenes[i];
                if (!s.alive()) continue;
                const auto bits = s.mInput.finishFrame(s.inputContext(frame));
                s.requests(bits, frame);
            }
            std::vector<bool> visible(scenes.size());
            for (auto i : order.mDraw)
                visible[i] = true;
            for (std::size_t i{}; i < scenes.size(); ++i) {
                auto& s = *scenes[i];
                if (!s.mExiting && s.alive()) {
                    auto bits = s.mRuntime->mAnimations.update(frame, visible[i]);
                    s.requests(bits, frame);
                }
            }
            for (std::size_t i{}; i < scenes.size(); ++i) {
                auto& s = *scenes[i];
                if (!s.alive()) continue;
                auto& rt = *s.mRuntime;
                rt.mPresentation.prepare({ s.mId, s.mName }, frame, visible[i]);
                if (visible[i]) {
                    rt.mLayout.layout(frame);
                    rt.mPresentation.relayout({ s.mId, s.mName }, frame);
                } else
                    rt.mPresentation.controls({ s.mId, s.mName }, frame, nullptr);
            }
            std::vector<UiLayerDraw> layers;
            std::vector<Screen*> drawn;
            for (std::size_t n{}; n <= order.mDraw.size(); ++n) {
                if (n == order.mFlarialSlot) layers.push_back({ UiLayerKind::FlarialSlot, {}, {} });
                if (n == order.mDraw.size()) break;
                auto& s = *scenes[order.mDraw[n]];
                this->advanceExit(s, frame);
                if (s.mExiting && s.mRuntime) {
                    auto& rt = *s.mRuntime;
                    rt.mLayout.layout(frame);
                    rt.mDraw.update(rt.mTree, rt.mLayout, frame, rt.mAnimations.drawAnimations(), &rt.mPresentation);
                    layers.push_back({ UiLayerKind::Screen, s.mId, rt.mDraw.draw() });
                    drawn.push_back(&s);
                    continue;
                }
                if (!s.alive()) continue;
                auto& rt = *s.mRuntime;
                ScreenInfo info{ s.mId, s.mName };
                auto& transient = rt.mTransient.begin(frame.mDeltaSeconds);
                rt.mPresentation.controls(info, frame, &transient);
                for (auto id : rt.mPresentation.takeEvents()) {
                    s.requests(s.sendEvent({ .mKind = json::ScreenEventKind::Custom, .mId = id }), frame);
                }
                rt.mDraw.update(rt.mTree, rt.mLayout, frame, rt.mAnimations.drawAnimations(), &rt.mPresentation);
                rt.mPresentation.finish(info, transient);
                this->advanceExit(s, frame);
                if (!s.alive() && !s.mExiting) continue;
                layers.push_back({ UiLayerKind::Screen, s.mId, rt.mDraw.draw() });
                if (!transient.mPieces.empty() || !transient.mPasses.empty())
                    layers.push_back({ UiLayerKind::Transient, s.mId, rt.mTransient.finish() });
                drawn.push_back(&s);
            }
            for (const auto& screen : active)
                if (screen->mDead && !screen->mExiting && !screen->mExitRequested) {
                    this->cache(*screen);
                    if (screen->mExiting || std::ranges::find(drawn, screen.get()) != drawn.end())
                        this->mRetired.push_back(screen);
                    else
                        screen->mRuntime.reset();
                }
            this->mServices.mBackend.submit({ frame.mExtent, frame.mGuiScale, frame.mTimeSeconds, layers });
            for (auto* s : drawn) {
                s->mPresented = true;
                s->mRuntime->mAnimations.markRendered(frame.mTimeSeconds, s->mRuntime->mDraw);
            }
            for (auto& s : active)
                s->mEntering = false;
            std::erase_if(this->mScreens, [](const auto& s) { return s->mDead && !s->mExiting && !s->mExitRequested; });
        }
    };
    UiSystem::UiSystem(UiServices& services, UiBehaviourSwitches switches)
        : mState{ std::make_unique<State>(services, switches) } {
    }
    UiSystem::~UiSystem() = default;
    void UiSystem::setContent(UiContentSet content) {
        this->mState->mRepository.request(content.mDocuments, this->mState->mSwitches);
        this->mState->mPending = std::move(content);
    }
    UiScreenId UiSystem::pushScreen(std::string_view name, std::unique_ptr<json::IScreenLogic> logic) {
        if (!logic || !logic->alive()) return {};
        auto s = std::make_shared<Screen>(this->mState->mSwitches);
        s->mId = static_cast<UiScreenId>(++this->mState->mNextId);
        s->mName = name;
        s->mOwner = std::move(logic);
        s->mInput.connect(s->mCommands);
        for (auto it = this->mState->mScreens.rbegin(); it != this->mState->mScreens.rend(); ++it) {
            if ((*it)->mDead) continue;
            if ((*it)->mPresented) (*it)->mExitRequested = true;
            break;
        }
        this->mState->mScreens.push_back(s);
        auto callbackOwner = s->mOwner;
        s->screenVariables(s->mVariables);
        s->setViewCommands(s->mCommands);
        return s->mId;
    }
    bool UiSystem::contentPublished() const {
        return static_cast<bool>(this->mState->mRepository.current());
    }
    bool UiSystem::hasScreen(std::string_view name) const {
        const auto defs = this->mState->mRepository.current();
        return defs && defs->find(name) != nullptr;
    }
    void UiSystem::popScreen(UiScreenId id) {
        for (auto& s : this->mState->mScreens)
            if (s->mId == id && !s->mDead) {
                s->mCacheRequested = true;
                s->mExitRequested = true;
                s->mDead = true;
                if (!this->mState->mUpdating) s->mOwner.reset();
                break;
            }
    }
    void UiSystem::input(std::span<const UiInputEvent> events) {
        constexpr std::size_t MaxPendingInputs{ 8192 };
        constexpr std::size_t MaxQueuedTextBytes{ 1U << 20 };
        for (const auto& event : events.first(std::min(events.size(), MaxPendingInputs - this->mState->mInput.size()))) {
            std::size_t length{};
            if (const auto* commit = std::get_if<TextInput>(&event)) length = commit->mText.size();
            if (const auto* preedit = std::get_if<TextComposition>(&event)) length = preedit->mText.size();
            if (length > json::EditBuffer::MaxBytes || length > MaxQueuedTextBytes - this->mState->mInputTextBytes) continue;
            this->mState->mInputTextBytes += length;
            this->mState->mInput.push_back(event);
        }
    }
    void UiSystem::update(const UiFrameInputs& inputs) {
        if (this->mState->mUpdating) return;
        this->mState->mUpdating = true;
        this->mState->frame(inputs);
        this->mState->mUpdating = false;
    }
} // namespace perlin::ui::engine
