#include "client/ui/engine/json/input/EditBoxInput.hpp"
#include "client/ui/engine/json/controls/EditProjection.hpp"
#include "client/ui/engine/json/input/ButtonMappings.hpp"
#include "client/ui/engine/json/input/InputScene.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <utility>
namespace perlin::ui::engine::json {
    namespace {
        EditRules rulesFor(const ControlTree& tree, ControlIndex target) {
            EditRules rules{};
            const auto type = tree.property(target, "text_type");
            if (type.string()) rules.mType = *type.string();
            const auto max = tree.property(target, "max_length");
            if (const auto* n = std::get_if<std::int64_t>(max.scalar()); n && *n >= 0)
                rules.mLength = std::min<std::size_t>(EditBuffer::MaxBytes, static_cast<std::size_t>(*n));
            rules.mNewline = inputFlag(tree, target, "enabled_newline");
            return rules;
        }
        ViewRequestBits editEvent(
            const ControlTree& tree, ControlIndex target, IScreenLogic& logic, ScreenEventKind kind, UiValue value, InputMode mode
        ) {
            if (!logic.alive()) return 0;
            const auto name = tree.property(target, "text_box_name");
            const auto& field = name.string() && !name.string()->empty() ? *name.string() : tree.node(target).mName;
            ScreenEventData event{ .mKind = kind,
                                   .mId = fnv1a32Hash(field),
                                   .mInputMode = mode,
                                   .mValue = std::move(value),
                                   .mBag = inputBag(tree, target) };
            event.mBag.mValues[fnv1a32Hash("#text_box_name")] = field;
            const auto keyboard = tree.property(target, "virtual_keyboard_buffer_control");
            if (keyboard.string()) event.mBag.mValues[fnv1a32Hash("#virtual_keyboard_buffer_control")] = *keyboard.string();
            return logic.sendEvent(event);
        }
    } // namespace
    void EditBoxInput::prune(const ControlTree& tree) {
        if (this->mGeneration == tree.generation()) return;
        this->mGeneration = tree.generation();
        std::erase_if(this->mSessions, [&](const auto& entry) {
            return !tree.alive(entry.first) || tree.node(entry.first).mIdentity != entry.second.mIdentity;
        });
        if (!this->mSessions.contains(this->mSelected)) this->mSelected = NoControl;
        if (!this->mSessions.contains(this->mComposing)) this->mComposing = NoControl;
    }
    EditBoxInput::Session& EditBoxInput::session(ControlTree& tree, ControlIndex target, const EditRules& rules) {
        this->prune(tree);
        auto [it, added] = this->mSessions.try_emplace(target);
        if (added) {
            it->second.mIdentity = tree.node(target).mIdentity;
            const auto children = editChildren(tree, target);
            auto initial = tree.property(target, "text");
            if (!initial.string() && tree.alive(children.mText)) initial = tree.property(children.mText, "text");
            const auto& bag = tree.node(target).mBag;
            if (auto seed = bag.find("#edit_text"); seed != bag.end() && seed->second.string()) initial = seed->second;
            if (initial.string()) it->second.mBuffer.insert(*initial.string(), rules, this->mSwitches);
        }
        return it->second;
    }
    void EditBoxInput::project(ControlTree& tree, ControlIndex target, Session& session) {
        bool changed = tree.setBagValue(target, "#edit_text", DefValue(UiValue(session.mBuffer.text())));
        changed |= tree.setBagValue(target, "#edit_display_text", DefValue(UiValue(session.mBuffer.display())));
        changed |= tree.setBagValue(target, "#edit_caret", DefValue(UiValue(static_cast<std::int64_t>(session.mBuffer.caret()))));
        changed |=
            tree.setBagValue(target, "#edit_anchor", DefValue(UiValue(static_cast<std::int64_t>(session.mBuffer.anchor()))));
        changed |= tree.setBagValue(target, "#edit_selected", DefValue(UiValue(target == this->mSelected)));
        session.mBagVersion = tree.node(target).mBagVersion;
        const auto children = editChildren(tree, target);
        if (changed || children.mText != session.mTextChild || children.mPlaceholder != session.mPlaceholder) {
            for (auto id : { target, children.mText, children.mPlaceholder, session.mTextChild, session.mPlaceholder })
                if (tree.alive(id)) {
                    tree.node(id).mDrawDirty = true;
                    tree.node(id).mLayoutDirty = true;
                }
            session.mTextChild = children.mText;
            session.mPlaceholder = children.mPlaceholder;
        }
    }
    void EditBoxInput::sync(ControlTree& tree) {
        this->prune(tree);
        if (this->mProjectedGeneration != tree.generation()) {
            this->mProjectedGeneration = tree.generation();
            for (ControlIndex id{}; id < tree.capacity(); ++id) {
                if (!tree.alive(id) || tree.node(id).mType != ControlType::EditBox) continue;
                auto& state = this->session(tree, id, rulesFor(tree, id));
                this->project(tree, id, state);
            }
        } else {
            for (auto& [id, state] : this->mSessions)
                if (tree.node(id).mDrawDirty || tree.node(id).mBagVersion != state.mBagVersion) this->project(tree, id, state);
        }
    }
    void EditBoxInput::cancelPending(ControlTree& tree) {
        this->prune(tree);
        if (auto it = this->mSessions.find(this->mComposing); it != this->mSessions.end()) {
            it->second.mBuffer.cancel();
            this->project(tree, it->first, it->second);
        }
        this->mComposing = NoControl;
    }
    ViewRequestBits EditBoxInput::focus(ControlTree& tree, ControlIndex target, IScreenLogic& logic, InputMode mode) {
        this->prune(tree);
        if (!tree.alive(target) || tree.node(target).mType != ControlType::EditBox) target = NoControl;
        const auto old = this->mSelected;
        if (old == target) {
            if (auto it = this->mSessions.find(target);
                it != this->mSessions.end() && it->second.mBagVersion != tree.node(target).mBagVersion)
                this->project(tree, target, it->second);
            return 0;
        }
        this->cancelPending(tree);
        this->mSelected = target;
        ViewRequestBits bits{};
        if (auto it = this->mSessions.find(old); it != this->mSessions.end()) {
            auto& state = it->second;
            tree.setBagValue(old, "#keyboard_requested", DefValue(UiValue(false)));
            this->project(tree, old, state);
            if (this->mSwitches.mEditFinishOnBlur && !state.mFinished)
                bits |= editEvent(tree, old, logic, ScreenEventKind::EditFinished, state.mBuffer.text(), mode);
            if (!(bits & (ConsumeDispatch | ConsumeQueue)))
                bits |= editEvent(tree, old, logic, ScreenEventKind::EditSelected, false, mode);
        }
        if (target != NoControl) {
            auto& state = this->session(tree, target, rulesFor(tree, target));
            state.mFinished = false;
            this->project(tree, target, state);
            if (!(bits & (ConsumeDispatch | ConsumeQueue)))
                bits |= editEvent(tree, target, logic, ScreenEventKind::EditSelected, true, mode);
        }
        return bits;
    }
    ViewRequestBits EditBoxInput::text(ControlTree& tree, ControlIndex target, const UiInputEvent& input, IScreenLogic& logic) {
        if (!tree.alive(target) || tree.node(target).mType != ControlType::EditBox) return 0;
        if (this->mComposing != target) this->cancelPending(tree);
        const auto rules = rulesFor(tree, target);
        auto& state = this->session(tree, target, rules);
        bool changed{};
        if (const auto* commit = std::get_if<TextInput>(&input)) {
            changed = state.mBuffer.insert(commit->mText, rules, this->mSwitches);
            this->mComposing = NoControl;
        } else {
            const auto& composition = std::get<TextComposition>(input);
            state.mBuffer.compose(
                composition.mText, composition.mSelectionStart, composition.mSelectionLength, rules, this->mSwitches
            );
            this->mComposing = composition.mText.empty() ? NoControl : target;
        }
        this->project(tree, target, state);
        if (!changed) return 0;
        state.mFinished = false;
        return editEvent(tree, target, logic, ScreenEventKind::EditChanged, state.mBuffer.text(), InputMode::Keyboard);
    }
    ViewRequestBits
    EditBoxInput::key(ControlTree& tree, ControlIndex target, EditCommand command, IScreenLogic& logic, InputMode mode) {
        const auto rules = rulesFor(tree, target);
        auto& state = this->session(tree, target, rules);
        this->cancelPending(tree);
        const bool changed = state.mBuffer.command(command, rules, this->mSwitches);
        this->project(tree, target, state);
        if (changed) {
            state.mFinished = false;
            return editEvent(tree, target, logic, ScreenEventKind::EditChanged, state.mBuffer.text(), mode);
        }
        if (command.mAction == EditAction::Submit || (command.mAction == EditAction::Enter && !rules.mNewline)) {
            if (state.mFinished) return 0;
            state.mFinished = true;
            return editEvent(tree, target, logic, ScreenEventKind::EditFinished, state.mBuffer.text(), mode);
        }
        return 0;
    }
} // namespace perlin::ui::engine::json
