#include "util/Resources.hpp"
#include "util/FileIo.hpp"
#include "util/Paths.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <optional>

namespace perlin::resources {
    namespace {
        // Installed at startup before resource readers run on other threads.
        Provider gProvider = nullptr;

        bool ReadDisk(const std::string& path, std::string& out) {
            std::ifstream input(path, std::ios::binary);
            if (!input)
                return false;
            file::ReadRest(input, out);
            return true;
        }

        std::optional<std::string_view> Embedded(const std::string& name) {
            const uint8_t* data = nullptr;
            size_t size = 0;
            if (!gProvider || !gProvider(name.c_str(), &data, &size))
                return std::nullopt;
            return std::string_view(reinterpret_cast<const char*>(data), size);
        }

        bool ReadReplacement(const std::string& name, std::string& out) {
            if (const char* dir = std::getenv("PERLIN_RESOURCES");
                dir && *dir && ReadDisk(std::string(dir) + "/" + name, out))
                return true;
            return ReadDisk(paths::DataDir() + "/assets/" + name, out);
        }

        bool ReadInstalled(const std::string& name, std::string& out) {
            return ReadDisk(paths::ExeDir() + "/resources/" + name, out) ||
                   ReadDisk("resources/" + name, out);
        }
    }

    void SetProvider(Provider provider) {
        gProvider = provider;
    }

    bool Read(const std::string& name, std::string& out) {
        if (ReadReplacement(name, out))
            return true;
        if (const auto embedded = Embedded(name)) {
            out = *embedded;
            return true;
        }
        return ReadInstalled(name, out);
    }

    bool Use(const std::string& name, const std::function<void(std::string_view)>& use) {
        std::string text;
        const bool replaced = ReadReplacement(name, text);
        if (const auto embedded = replaced ? std::nullopt : Embedded(name)) {
            use(*embedded);
            return true;
        }
        if (!replaced && !ReadInstalled(name, text))
            return false;
        use(text);
        return true;
    }

    std::string ReadText(const std::string& name) {
        std::string out;
        Read(name, out);
        return out;
    }

    std::string ReadRequiredText(const std::string& name) {
        std::string out;
        if (!Read(name, out) || out.empty())
            std::fprintf(stderr, "[resources] required resource missing: %s\n", name.c_str());
        return out;
    }
}
