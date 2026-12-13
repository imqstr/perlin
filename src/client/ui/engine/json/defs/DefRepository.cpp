#include "client/ui/engine/json/defs/DefRepository.hpp"
#include <memory>
#include <utility>

namespace perlin::ui::engine::json {
    DefRepository::DefRepository(IUiJobs& jobs) : mJobs{ jobs } {
    }
    void DefRepository::request(std::shared_ptr<const content::UiDocumentSet> documents, UiBehaviourSwitches switches) {
        auto result = std::make_shared<Result>();
        const auto job = this->mJobs.submit([documents = std::move(documents), result, switches] {
            if (documents) result->mSet = DefSet::build(*documents, switches);
        });
        this->mJob = job;
        this->mPending = std::move(result);
    }
    bool DefRepository::publish() {
        if (!this->mPending || !this->mJobs.done(this->mJob)) return false;
        this->mCurrent = std::move(this->mPending->mSet);
        this->mPending.reset();
        return true;
    }
} // namespace perlin::ui::engine::json
