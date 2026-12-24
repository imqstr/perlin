#include "server/commands/Console.hpp"

#include "util/Log.hpp"
#include "util/Strings.hpp"

#include <utility>

namespace perlin::server {
    void Console::Say(const std::string& text) {
        const std::string plain = str::StripFormatting(text);
        if (collected)
            *collected += plain + '\n';
        else
            Log("perlite", "{}", plain);
    }

    std::string Console::Collect(const std::function<void()>& run) {
        std::string text;
        std::string* const outer = std::exchange(collected, &text);
        run();
        collected = outer;
        return text;
    }
}
