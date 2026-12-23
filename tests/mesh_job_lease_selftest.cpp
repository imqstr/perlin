#include "client/systems/renderer/chunk/MeshJobLease.hpp"
#include <functional>

int main() {
    auto count = std::make_shared<std::atomic<int>>(0);
    std::function<void()> queued = [lease = perlin::MeshJobLease(count)] {};
    if (*count != 1)
        return 1;
    {
        auto copy = queued;
        auto worker = std::move(queued);
        if (*count != 2)
            return 2;
        copy = {};
        worker();
        if (*count != 1)
            return 3;
    }
    return *count != 0;
}
