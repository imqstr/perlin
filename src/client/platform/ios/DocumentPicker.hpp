#pragma once
#include <functional>
#include <string>

namespace perlin::ios {

    using DocumentSelected = std::function<void(const char*)>;
    void ExportSkin(const std::string& name, const std::string& png, std::function<void(int)> done);
    bool PickDocument(const std::string& kind, DocumentSelected done);
}
