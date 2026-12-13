#pragma once
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/defs/DefSet.hpp"
#include <memory>

namespace perlin::ui::engine::json {
    class DefRepository {
    public:
        explicit DefRepository(IUiJobs& jobs);
        void request(std::shared_ptr<const content::UiDocumentSet> documents, UiBehaviourSwitches switches);
        bool publish();
        [[nodiscard]] const auto& current() const {
            return this->mCurrent;
        }

    private:
        struct Result {
            std::shared_ptr<const DefSet> mSet{};
        };
        IUiJobs& mJobs;
        std::shared_ptr<Result> mPending{};
        UiJobHandle mJob{};
        std::shared_ptr<const DefSet> mCurrent{};
    };
} // namespace perlin::ui::engine::json
