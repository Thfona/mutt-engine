#include "mutt/shepherd/export_job.h"

#include <chrono>
#include <utility>

#include "mutt/newfoundland/thread.h"

namespace mutt::shepherd {

ExportJob::ExportJob(const newfoundland::FileSystem& files, bernard::ExportPlan plan, std::string folder,
                     std::string program)
    : plan_(std::move(plan)) {
    work_ = std::async(std::launch::async, [this, &files, folder = std::move(folder), program = std::move(program)] {
        const newfoundland::ThreadCleanup cleanup;
        return bernard::runExport(files, plan_,
                                  {.folder = folder, .program = program, .progress = [this](float done, std::string_view step) {
                                       progress_ = done;
                                       const std::scoped_lock lock(mutex_);
                                       step_ = step;
                                       return !cancelled_;
                                   }});
    });
}

ExportJob::~ExportJob() {
    cancel();
    if (work_.valid()) {
        work_.wait();
    }
}

std::string ExportJob::step() const {
    const std::scoped_lock lock(mutex_);
    return step_;
}

const std::optional<Result<bernard::ExportResult>>& ExportJob::result() {
    if (work_.valid() && work_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        result_ = work_.get();
    }
    return result_;
}

void ExportJob::wait() {
    if (work_.valid()) {
        work_.wait();
    }
}

}  // namespace mutt::shepherd
