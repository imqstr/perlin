#pragma once

#include "client/systems/replay/ReplayFormat.hpp"

#include <span>
#include <vector>

namespace perlin::test {
    template <class Cache> std::vector<replay::Record> snapshotRecords(const Cache& cache) {
        std::vector<replay::Record> records;
        cache.Snapshot([&](uint32_t id, std::span<const uint8_t> body) {
            records.push_back({.id = id, .body = {body.begin(), body.end()}});
        });
        return records;
    }
}
