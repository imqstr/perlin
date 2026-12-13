#pragma once
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/util/FnvHash.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace perlin::ui::engine_host {
    // Bindings reach a screen controller as 32-bit FNV-1a hashes of their JSON
    // spelling, including the leading '#' or '$'. Controllers also need the
    // spelling to consult their data provider, so a table of every name the
    // host publishes is kept alongside the values.
    class NameTable {
    public:
        void add(std::string_view name) {
            if (name.empty() || name.size() > MaxNameBytes) return;
            const auto hash = engine::fnv1a32Hash(name);
            if (mByHash.contains(hash)) return;
            if (mNames.size() >= MaxNames) return;
            mByHash.emplace(hash, std::string(name));
            mNames.emplace_back(name);
        }
        // Registers both the authored spelling and the bare field name.
        void addField(std::string_view name) {
            this->add(name);
            if (!name.empty() && (name.front() == '#' || name.front() == '$')) this->add(name.substr(1));
        }
        [[nodiscard]] std::string_view find(std::uint32_t hash) const {
            const auto it = mByHash.find(hash);
            return it == mByHash.end() ? std::string_view{} : std::string_view(it->second);
        }
        [[nodiscard]] const std::vector<std::string>& names() const {
            return mNames;
        }
        void clear() {
            mByHash.clear();
            mNames.clear();
        }
        static constexpr std::size_t MaxNames{ 8192 };
        static constexpr std::size_t MaxNameBytes{ 256 };

    private:
        std::unordered_map<std::uint32_t, std::string> mByHash{};
        std::vector<std::string> mNames{};
    };
} // namespace perlin::ui::engine_host
