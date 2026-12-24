#pragma once

#include <string>
#include <vector>
#include <utility>

namespace perlin::update {
    enum class State {
        Disabled,
        Checking,
        UpToDate,
        Downloading,
        Ready,
        Available,
        Failed,
    };

    struct Status {
        State state = State::Disabled;
        float progress = 0;
        std::string latest;
        std::string message;
        bool manual = false;
    };

    bool Supported();

    std::string BuildLabel();
    // Published builds count up. 0 for the others.
    int BuildNumber();

    bool RecoverySuggested();
    bool RecoverPrevious();
    void StartupComplete();

    void Start(bool enabled);
    Status Current();
    using UpdateChoices = std::vector<std::pair<int, std::string>>;
    UpdateChoices Choices();
    void Select(int choice);

    bool InstallPending();
    bool Act();

    void OnExit();
}
