#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/json/defs/DefMerger.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace perlin::ui::engine::json::detail {
    [[nodiscard]] std::string_view bareName(std::string_view key);
    class MergeBudget {
    public:
        [[nodiscard]] bool take(std::size_t amount) {
            if (this->mExceeded || amount > this->mRemaining) {
                this->mExceeded = true;
                return false;
            }
            this->mRemaining -= amount;
            return true;
        }
        [[nodiscard]] bool exceeded() const {
            return this->mExceeded;
        }

    private:
        std::size_t mRemaining{ 64U << 20 };
        bool mExceeded{};
    };
    struct ModContext {
        bool& mFailed;
        MergeBudget& mBudget;
        std::vector<DefError>& mErrors;
        std::string_view mPath;
        std::string_view mKey;
        std::uint32_t mPackIndex;
        void report(DefIssue issue) const;
    };
    void modify(DefValue::Object& fields, const DefValue::Array& entries, const ModContext& context);
} // namespace perlin::ui::engine::json::detail
