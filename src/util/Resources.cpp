#include "util/Resources.hpp"
#include "util/FileIo.hpp"
#include "util/Paths.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>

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

        bool ReadEmbedded(const std::string& name, std::string& out) {
            const uint8_t* data = nullptr;
            size_t size = 0;
            if (!gProvider || !gProvider(name.c_str(), &data, &size))
                return false;
            out.assign(reinterpret_cast<const char*>(data), size);
            return true;
        }
    }

    void SetProvider(Provider provider) {
        gProvider = provider;
    }

    bool Read(const std::string& name, std::string& out) {
        if (const char* dir = std::getenv("PERLIN_RESOURCES");
            dir && *dir && ReadDisk(std::string(dir) + "/" + name, out))
            return true;
        if (ReadDisk(paths::DataDir() + "/assets/" + name, out))
            return true;
        if (ReadEmbedded(name, out))
            return true;
        return ReadDisk(paths::ExeDir() + "/resources/" + name, out) || ReadDisk("resources/" + name, out);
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
