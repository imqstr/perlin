#include "client/ui/engine/json/anim/AnimationSystem.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/draw/ScreenDraw.hpp"
#include "client/ui/engine/json/anim/AnimationProgram.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/DefMerger.hpp"
#include "client/ui/engine/json/defs/DefSet.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace perlin::ui::engine::json {
    namespace {
        constexpr std::size_t CompileBudget{ 1U << 20 };
        double deadline(double start, double interval) {
            const double sum = start + interval;
            const double large = std::max(start, interval);
            const double residual = std::min(start, interval) - (sum - large);
            if (residual >= 0) return sum;
            const double previous = std::nextafter(sum, 0.);
            // Choose the earlier timestamp at an exact half-ULP tie between two clock readings.
            return -2. * residual == sum - previous ? previous : sum;
        }
        bool validTime(double t) {
            return std::isfinite(t) && t >= 0 && t <= std::numeric_limits<float>::max();
        }
        bool layoutKind(UiAnimKind kind) {
            return kind == UiAnimKind::Size || kind == UiAnimKind::Clip;
        }
    } // namespace
    AnimationSystem::AnimationSystem(
        ControlTree& tree, const DefSet& definitions, LayoutEngine& layout, IScreenLogic& logic, IUiSoundSink& sounds,
        UiBehaviourSwitches switches
    )
        : mTree(tree), mDefinitions(definitions), mLayout(layout), mLogic(logic), mSounds(sounds), mSwitches(switches) {
    }
    draw::DrawAnimations AnimationSystem::drawAnimations() const {
        return { this->mSlots, this->mHeads };
    }
    std::optional<AnimationProgram> AnimationSystem::program(ControlIndex id, const DefValue& raw, std::string_view space) {
        const FlatDefinition* def{};
        if (raw.string()) {
            auto name = std::string_view(*raw.string());
            if (name.starts_with('@')) name.remove_prefix(1);
            if (name.size() > 4096) return {};
            const auto path = name.find('.') == name.npos ? std::string(space) + "." + std::string(name) : std::string(name);
            def = this->mDefinitions.find(path);
            if (!def) return {};
        }
        const auto cost = (def ? def->mFields : raw).cost() + 1;
        if (cost > this->mCompileBudget) return {};
        this->mCompileBudget -= cost;
        const auto fields = def ? this->mTree.animationDefinition(id, *def) : raw;
        if (!fields.get("anim_type").string() && fields.object() && fields.object()->contains("anim_type"))
            this->mTree.diagnostic(DefIssue::InvalidDocument, this->mTree.node(id).mName, "anim_type", fields.get("anim_type"));
        auto compiled = compileAnimation(fields, def ? def->mNamespace : std::string(space), this->mSwitches);
        if (compiled && compiled->mSlot.mKind == UiAnimKind::Wait
            && fields.get("property_bag").get("wait_duration_scaler").isNull() && fields.get("wait_duration_scaler").isNull()) {
            const auto& bag = this->mTree.node(id).mBag;
            auto it = bag.find("wait_duration_scaler");
            if (it != bag.end()) {
                const auto duration = animationSeconds(fields.get("duration"), 1.) * animationSeconds(it->second, 1.);
                compiled->mDuration = std::clamp(duration, .01, static_cast<double>(std::numeric_limits<float>::max()));
                compiled->mSlot.mDuration = static_cast<float>(compiled->mDuration);
            }
        }
        if (compiled && !compiled->mFrames.empty()) {
            std::size_t records = 2 * compiled->mFrames.size();
            for (const auto& [key, owner] : this->mOwners) {
                (void)key;
                for (const auto& t : owner.mTracks)
                    records += t.mInitial.mFrames.size() + t.mCurrent.mFrames.size();
            }
            if (records > 65535) return {};
        }
        return compiled;
    }
    void AnimationSystem::sync() {
        if (this->mGeneration == this->mTree.generation() && this->mRevision == this->mTree.animationRevision()) return;
        this->mCompileBudget = CompileBudget;
        this->mNames.clear();
        this->mRevision = this->mTree.animationRevision();
        this->mGeneration = this->mTree.generation();
        this->mOutputsDirty = true;
        std::erase_if(this->mOwners, [this](const auto& pair) {
            return !this->mTree.alive(pair.first) || this->mTree.node(pair.first).mIdentity != pair.second.mIdentity;
        });
        std::size_t total = 0;
        for (const auto& item : this->mOwners)
            total += item.second.mTracks.size();
        constexpr std::size_t MaxTracks{ 1024 }, MaxPerControl{ 32 };
        for (ControlIndex id = 0; id < this->mTree.capacity(); ++id) {
            if (!this->mTree.alive(id)) continue;
            const auto& node = this->mTree.node(id);
            auto value = this->mTree.property(id, "anims");
            auto existing = this->mOwners.find(id);
            if (existing != this->mOwners.end()) {
                if (existing->second.mInput == value) continue;
                total -= existing->second.mTracks.size();
                existing->second.mTracks.clear();
            } else if (value.isNull() && !this->mTree.component<SoundComponent>(id))
                continue;

            auto& owner = this->mOwners[id];
            owner.mIdentity = node.mIdentity;
            owner.mInput = value;
            std::size_t inspected{};
            auto add = [&](const DefValue& item) {
                if (total >= MaxTracks || owner.mTracks.size() >= MaxPerControl) return;
                auto compiled = this->program(id, item, node.mNamespace);
                if (!compiled) return;
                Track track{};
                track.mInitial = *compiled;
                track.mCurrent = std::move(*compiled);
                track.mPhase = track.mInitial.mPlay ? Phase::Armed : Phase::Pending;
                track.mStart = -1;
                owner.mTracks.push_back(std::move(track));
                ++total;
            };
            if (auto array = value.array()) {
                for (const auto& item : *array) {
                    if (++inspected > 256 || total >= MaxTracks || owner.mTracks.size() >= MaxPerControl) break;
                    add(item);
                }
            } else if (value.object() && value.get("anim_type").isNull()) {
                for (const auto& [key, v] : *value.object()) {
                    (void)key;
                    if (++inspected > 256 || total >= MaxTracks || owner.mTracks.size() >= MaxPerControl) break;
                    add(v);
                }
            } else if (!value.isNull())
                add(value);
        }
    }
    void AnimationSystem::markRendered(double now, const draw::ScreenDraw& draw) {
        if (!validTime(now)) return;
        for (auto& [id, owner] : this->mOwners) {
            const auto revision = draw.spriteNotification(id, owner.mIdentity);
            if (!revision) continue;
            for (auto& track : owner.mTracks)
                if (!track.mPresentedAt) track.mPresentedAt = now;
        }
    }
    bool AnimationSystem::beginExit(double now, bool popping) {
        this->trigger(fnv1a32Hash("screen_animation_reset"), now);
        constexpr auto end = fnv1a32Hash("screen.exit_end");
        bool eligible{};
        for (auto& [id, owner] : this->mOwners) {
            bool visible = true;
            for (auto i = id; this->mTree.alive(i); i = this->mTree.node(i).mParent)
                visible &= this->mTree.node(i).mVisible;
            for (auto& track : owner.mTracks) {
                eligible |= visible && track.mCurrent.mEnd == end;
            }
        }
        if (eligible) this->trigger(popping ? fnv1a32Hash("screen.exit_pop") : fnv1a32Hash("screen.exit_push"), now);
        this->mExiting = eligible;
        return eligible;
    }
    bool AnimationSystem::exiting() const {
        return this->mExiting;
    }
    void AnimationSystem::trigger(std::uint32_t event, double now) {
        if (!event || !validTime(now)) return;
        this->sync();
        for (auto& [id, owner] : this->mOwners) {
            (void)id;
            for (auto& track : owner.mTracks) {
                const auto& current = track.mCurrent;
                const bool reset = current.mResettable && (event == current.mReset || event == current.mResetName);
                if (reset || event == track.mInitial.mPlay) {
                    track.mCurrent = track.mInitial;
                    track.mHeld.clear();
                    track.mStart = now;
                    track.mPhase = reset && track.mInitial.mPlay ? Phase::Armed : Phase::Pending;
                    if (track.mPhase == Phase::Armed) {
                        auto initial = track.mInitial;
                        if (initial.mFromAxes)
                            if (auto pos = this->mLayout.animationPair(id, *initial.mFromAxes)) {
                                initial.mSlot.mFrom.x = pos->x;
                                initial.mSlot.mFrom.y = pos->y;
                            }
                        if (initial.mSlot.mKind == UiAnimKind::FlipBook || initial.mSlot.mKind == UiAnimKind::AsepriteFlipBook)
                            initial.mSlot.mFps = 0;
                        else
                            initial.mSlot.mTo = initial.mSlot.mFrom;
                        initial.mSlot.mDuration = 0;
                        track.mHeld.push_back(std::move(initial));
                    }
                    this->mOutputsDirty = true;
                } else if (event == current.mPlay && track.mPhase == Phase::Armed) {
                    track.mStart = now;
                    track.mPhase = Phase::Pending;
                    this->mOutputsDirty = true;
                }
            }
        }
    }
    void AnimationSystem::notice(ControlIndex id, std::uint32_t event, double time, std::string_view destroy) {
        if ((!event && destroy.empty()) || this->mNotices.size() >= 65536) return;
        ControlIndex target = NoControl;
        if (!destroy.empty()) {
            if (this->mTree.node(id).mName == destroy)
                target = id;
            else {
                if (this->mNames.empty())
                    for (ControlIndex i = 0; i < this->mTree.capacity(); ++i)
                        if (this->mTree.alive(i)) this->mNames.try_emplace(this->mTree.node(i).mName, i);
                if (auto it = this->mNames.find(destroy); it != this->mNames.end()) target = it->second;
            }
        }
        this->mNotices.push_back(
            { id,
              this->mTree.node(id).mIdentity,
              event,
              time,
              target,
              this->mTree.alive(target) ? this->mTree.node(target).mIdentity : 0 }
        );
    }
    void AnimationSystem::retain(Track& track, double end) {
        auto final = track.mCurrent;
        auto& slot = final.mSlot;
        if (slot.mKind == UiAnimKind::Wait) return;
        if (slot.mKind == UiAnimKind::FlipBook || slot.mKind == UiAnimKind::AsepriteFlipBook) {
            UiQuad q{};
            UiClip c{};
            if (!final.mFrames.empty()) slot.mFlags |= 1u << FrameTableShift;
            if (!applyUiAnimation(q, c, slot, static_cast<float>(end), std::as_bytes(std::span(final.mFrames)))) return;
            if (final.mFrames.empty()) {
                slot.mFrom = q.mUvRect;
                slot.mTo = {};
                slot.mFlags = 0;
            } else {
                UiAnimationSlot frame{};
                frame.mKind = UiAnimKind::SheetFrame;
                frame.mFrom = q.mUvRect;
                final.mFrames.assign(1, frame);
                slot.mFlags = 0;
            }
            slot.mFrames = 1;
            slot.mFps = 0;
        } else
            slot.mFrom = slot.mTo;
        slot.mStart = 0;
        slot.mDuration = 0;
        const auto existing =
            std::find_if(track.mHeld.begin(), track.mHeld.end(), [&](const auto& v) { return v.mSlot.mKind == slot.mKind; });
        if (existing == track.mHeld.end())
            track.mHeld.push_back(std::move(final));
        else
            *existing = std::move(final);
    }
    void AnimationSystem::advance(ControlIndex id, Track& track, double now, const UiFrameInputs* frame) {
        constexpr unsigned MaxTransitions{ 64 };
        for (unsigned transitions = 0; transitions < MaxTransitions; ++transitions) {
            if (track.mPhase == Phase::Armed || track.mPhase == Phase::Done) return;
            auto& current = track.mCurrent;
            if (track.mPhase == Phase::Pending) {
                if (current.mWaitVisible || current.mPlay) {
                    if (!track.mPresentedAt) return;
                    track.mStart = std::max(track.mStart, *track.mPresentedAt);
                } else if (track.mStart < 0)
                    track.mStart = now;
                if (current.mFromAxes || current.mToAxes) {
                    if (frame && !this->mPreparedLayout) {
                        this->mLayout.layout(*frame);
                        this->mPreparedLayout = true;
                    }
                    if (!this->mLayout.result(id)) return;
                    auto resolve = [&](const auto& pair, glm::vec4& dst) {
                        if (pair)
                            if (auto pos = this->mLayout.animationPair(id, *pair)) {
                                dst.x = pos->x;
                                dst.y = pos->y;
                            }
                    };
                    resolve(current.mFromAxes, current.mSlot.mFrom);
                    resolve(current.mToAxes, current.mSlot.mTo);
                }
                current.mSlot.mStart = static_cast<float>(track.mStart);
                track.mPhase = Phase::Playing;
                this->mOutputsDirty = true;
                this->notice(id, current.mStart, track.mStart);
                std::erase_if(track.mHeld, [&](const auto& v) { return v.mSlot.mKind == current.mSlot.mKind; });
            }
            const double end = deadline(track.mStart, current.mDuration);
            if (current.mLoopForever || now < end) return;
            this->notice(id, current.mEnd, end, current.mDestroy);
            this->retain(track, end);
            this->mOutputsDirty = true;
            auto next = current.mNext.isNull() ? std::nullopt : this->program(id, current.mNext, current.mSpace);
            if (!next || current.mDestroy == this->mTree.node(id).mName) {
                track.mPhase = Phase::Done;
                return;
            }
            track.mStart = current.mNoFastForward ? now : end;
            track.mCurrent = std::move(*next);
            track.mPhase = track.mCurrent.mPlay ? Phase::Armed : Phase::Pending;
        }
        track.mPhase = Phase::Done;
    }
    void AnimationSystem::layout(ControlIndex id, Owner& owner, double now) {
        std::optional<glm::vec2> size{};
        std::optional<glm::vec4> clip{};
        auto apply = [&](const AnimationProgram& current) {
            auto& s = current.mSlot;
            if (!layoutKind(s.mKind)) return;
            const float t = s.mDuration > 0 ? std::clamp((static_cast<float>(now) - s.mStart) / s.mDuration, 0.f, 1.f) : 1.f;
            const auto fraction = evaluateUiCurve(s.mCurve, t);
            if (!fraction) return;
            const auto v = s.mFrom + *fraction * (s.mTo - s.mFrom);
            if (s.mKind == UiAnimKind::Size)
                size = glm::vec2(v);
            else
                clip = v;
        };
        for (const auto& track : owner.mTracks) {
            for (const auto& held : track.mHeld)
                apply(held);
            if (track.mPhase == Phase::Playing) apply(track.mCurrent);
        }
        if (size || owner.mSizeApplied) this->mLayout.setAnimatedSize(id, size);
        if (clip)
            this->mLayout.setClipRect(
                id,
                UiRect{
                    { clip->x,           clip->y           },
                    { clip->z - clip->x, clip->w - clip->y }
            }
            );
        else if (owner.mClipApplied)
            this->mLayout.setClipRect(id, std::nullopt);
        owner.mSizeApplied = size.has_value();
        owner.mClipApplied = clip.has_value();
    }
    void AnimationSystem::publish() {
        this->mHeads.assign(this->mTree.capacity(), 0);
        this->mSlots.clear();
        for (const auto& [id, owner] : this->mOwners) {
            std::size_t tail{}, count{};
            auto append = [&](const AnimationProgram& program) {
                auto slot = program.mSlot;
                if (layoutKind(slot.mKind) || slot.mKind == UiAnimKind::Wait || count >= 32) return;
                constexpr std::size_t MaxSlots{ 65535 };
                if (this->mSlots.size() + program.mFrames.size() + 1 > MaxSlots) return;
                const auto index = this->mSlots.size();
                if (!this->mHeads[id])
                    this->mHeads[id] = static_cast<std::uint16_t>(index + 1);
                else
                    this->mSlots[tail].mNext = static_cast<unsigned>(index + 1);
                if (!program.mFrames.empty()) slot.mFlags |= static_cast<unsigned>(index + 2) << FrameTableShift;
                this->mSlots.push_back(slot);
                this->mSlots.insert(this->mSlots.end(), program.mFrames.begin(), program.mFrames.end());
                tail = index;
                ++count;
            };
            for (const auto& t : owner.mTracks) {
                for (const auto& held : t.mHeld)
                    append(held);
                if (t.mPhase == Phase::Playing) append(t.mCurrent);
            }
        }
        this->mOutputsDirty = false;
    }
    ViewRequestBits AnimationSystem::update(const UiFrameInputs& frame, bool) {
        return this->step(frame.mTimeSeconds, &frame);
    }
    ViewRequestBits AnimationSystem::update(double now, bool) {
        return this->step(now, nullptr);
    }
    ViewRequestBits AnimationSystem::step(double now, const UiFrameInputs* frame) {
        if (!validTime(now)) return 0;
        this->mPreparedLayout = false;
        this->mCompileBudget = CompileBudget;
        this->sync();
        for (auto& [id, owner] : this->mOwners) {
            if (owner.mTracks.empty() && !owner.mSizeApplied && !owner.mClipApplied) continue;
            for (auto& track : owner.mTracks)
                this->advance(id, track, now, frame);
            this->layout(id, owner, now);
        }
        auto notices = std::move(this->mNotices);
        this->mNotices.clear();
        std::stable_sort(notices.begin(), notices.end(), [](const Notice& a, const Notice& b) { return a.mTime < b.mTime; });
        ViewRequestBits result{};
        for (const auto& n : notices) {
            auto valid = [&] { return this->mTree.alive(n.mIndex) && this->mTree.node(n.mIndex).mIdentity == n.mIdentity; };
            if (!valid()) continue;
            if (n.mEvent == fnv1a32Hash("screen.exit_end")) this->mExiting = false;
            if (n.mEvent && this->mLogic.alive()) {
                ScreenEventData event{};
                event.mKind = ScreenEventKind::Animation;
                event.mId = n.mEvent;
                event.mBag = this->mTree.scalarBag(n.mIndex);
                result |= this->mLogic.sendEvent(event);
            }
            if (valid() && this->mTree.alive(n.mDestroy) && this->mTree.node(n.mDestroy).mIdentity == n.mDestroyIdentity)
                this->mTree.remove(n.mDestroy);
        }
        this->sync();
        if (this->mOutputsDirty) this->publish();
        return result;
    }
    void AnimationSystem::sound(ControlIndex id, std::string_view eventType, std::uint32_t button, double now, InputMode mode) {
        const auto indexMode = static_cast<std::size_t>(mode);
        if (indexMode >= this->mSwitches.mSoundOnRelease.size()) return;
        const bool release = this->mSwitches.mSoundOnRelease[indexMode];
        if (eventType != (release ? "release" : "press") || !validTime(now) || !this->mTree.alive(id)) return;
        this->sync();
        auto owner = this->mOwners.find(id);
        if (owner == this->mOwners.end()) return;
        auto play = [&](std::size_t index,
                        const DefValue& name,
                        const DefValue& volume,
                        const DefValue& pitch,
                        const DefValue& debounce) {
            if (!name.string() || name.string()->empty()) return;
            auto& times = owner->second.mLastSounds;
            auto last = times.find(index);
            if (last != times.end() && now < deadline(last->second, std::max(0., animationSeconds(debounce, 0)))) return;
            times[index] = now;
            this->mSounds.play(
                *name.string(), std::max(0.f, animationNumber(volume, 1)), std::max(0.f, animationNumber(pitch, 1))
            );
        };
        auto primary = NoControl;
        for (auto candidate = id; this->mTree.alive(candidate); candidate = this->mTree.node(candidate).mParent) {
            if (!this->mTree.component<SoundComponent>(candidate)) continue;
            const auto name = this->mTree.property(candidate, "sound_name");
            if (!name.string() || name.string()->empty()) continue;
            primary = candidate;
            if (this->mSwitches.mPrimarySoundNearestOwner) break;
        }
        if (primary != NoControl)
            play(
                0,
                this->mTree.property(primary, "sound_name"),
                this->mTree.property(primary, "sound_volume"),
                this->mTree.property(primary, "sound_pitch"),
                DefValue{}
            );
        auto rules = this->mTree.property(id, "sounds");
        if (!rules.array()) return;
        std::size_t index = 0;
        for (const auto& e : *rules.array()) {
            if (++index > 256) break;
            auto key = e.get("button_name");
            if (key.string() && !key.string()->empty() && fnv1a32Hash(*key.string()) != button) continue;
            play(index, e.get("sound_name"), e.get("sound_volume"), e.get("sound_pitch"), e.get("min_seconds_between_plays"));
        }
    }
} // namespace perlin::ui::engine::json
