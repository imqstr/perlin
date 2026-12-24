#include "client/features/replay/Studio.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace perlin::replay {
    void Studio::RestoreVisibility() {
        replayUi.hideHud = timeline.scene.hideHud;
        replayUi.showPlayers = timeline.scene.showPlayers;
        replayUi.showEntities = timeline.scene.showEntities;
        replayUi.showNametags = timeline.scene.showNametags;
    }

    void Studio::CaptureEditorSettings(Timeline& state) const {
        state.scene.hideHud = replayUi.hideHud;
        state.scene.showPlayers = replayUi.showPlayers;
        state.scene.showEntities = replayUi.showEntities;
        state.scene.showNametags = replayUi.showNametags;
        state.inMs = replayUi.inMs;
        state.outMs = replayUi.outMs;
    }

    void Studio::LoadTimeline() {
        timeline = replay::Timeline{};
        timelineDirty = false;
        const std::string text = replayCtl.ReadArchiveFile("editor.json");
        if (!text.empty() && !replay::Timeline::FromJson(text, timeline))
            Log("replay", "editor.json could not be read; starting with an empty timeline");
        RestoreVisibility();
        const double duration = replayCtl.DurationMs();
        replayUi.inMs = std::clamp(timeline.inMs, -1.0, duration);
        replayUi.outMs = std::clamp(timeline.outMs, -1.0, duration);
        if (replayUi.inMs >= 0 && replayUi.outMs >= 0 && replayUi.inMs >= replayUi.outMs)
            replayUi.outMs = -1;
    }

    void Studio::SaveTimeline() {
        if (!timelineDirty)
            return;
        CaptureEditorSettings(timeline);
        std::string error;
        const std::string json = timeline.Empty() ? std::string() : timeline.ToJson();
        if (!replayCtl.SaveArchiveFile("editor.json", json, error)) {
            Log("replay", "could not save the timeline: {}", error);
            SetStatus("Could not save project: " + error);
            return;
        }
        timelineDirty = false;
    }

    Timeline Studio::EditorState() const {
        Timeline state = timeline;
        CaptureEditorSettings(state);
        return state;
    }

    void Studio::EditorRecord(Timeline before) {
        if (editorUi.history.Record(std::move(before), EditorState()))
            timelineDirty = true;
    }

    void Studio::EditorRestore(Timeline state) {
        timeline = std::move(state);
        RestoreVisibility();
        replayUi.inMs = timeline.inMs;
        replayUi.outMs = timeline.outMs;
        editorUi.sel = {};
        editorUi.mediaSelection = -1;
        editorUi.sideScroll = 0;
        if (timeline.camera.empty() && replayCtl.cameraMode == CameraMode::Keyframes)
            replayCtl.cameraMode = CameraMode::Free;
        timelineDirty = true;
    }

    void Studio::EditorUndo(bool redo) {
        EditorFinishDrag();
        auto state = redo ? editorUi.history.Redo(EditorState()) : editorUi.history.Undo(EditorState());
        if (state) {
            EditorRestore(std::move(*state));
            SetStatus(redo ? "Redone" : "Undone");
        }
    }

    bool Studio::SaveEditorProject() {
        EditorFinishDrag();
        SaveTimeline();
        if (timelineDirty)
            return false;
        if (replayUi.dirty) {
            std::string error;
            if (!replayCtl.SaveMarkers(error)) {
                SetStatus("Could not save markers: " + error);
                return false;
            }
            replayUi.dirty = false;
        }
        SetStatus("Project saved");
        return true;
    }
}
