#pragma once
#include <atomic>
#include <memory>
#include <utility>

namespace perlin {
    // Custom block rebuilds must wait until every queued closure releases the live block library.
    class MeshJobLease {
    public:
        explicit MeshJobLease(std::shared_ptr<std::atomic<int>> counter) noexcept
            : outstanding(std::move(counter)) {
            if (outstanding)
                outstanding->fetch_add(1, std::memory_order_relaxed);
        }

        MeshJobLease(const MeshJobLease& other) noexcept : MeshJobLease(other.outstanding) {}
        MeshJobLease(MeshJobLease&&) noexcept = default;
        MeshJobLease& operator=(const MeshJobLease&) = delete;
        MeshJobLease& operator=(MeshJobLease&&) = delete;

        ~MeshJobLease() {
            if (outstanding && outstanding->fetch_sub(1, std::memory_order_acq_rel) == 1)
                outstanding->notify_all();
        }

    private:
        std::shared_ptr<std::atomic<int>> outstanding;
    };
}
