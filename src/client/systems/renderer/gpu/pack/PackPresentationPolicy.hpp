#pragma once

namespace perlin::gpu {
    enum class PackPresentation { Fresh, Retain, Fallback, Fatal };

    constexpr PackPresentation ChoosePackPresentation(bool recorded, bool haveCompleteImage, bool failed) {
        if (recorded)
            return PackPresentation::Fresh;
        if (failed)
            return PackPresentation::Fatal;
        return haveCompleteImage ? PackPresentation::Retain : PackPresentation::Fallback;
    }
}
