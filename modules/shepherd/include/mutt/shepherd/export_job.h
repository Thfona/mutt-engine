#pragma once

#include <atomic>
#include <future>
#include <mutex>
#include <optional>
#include <string>

#include "mutt/bernard/export.h"

namespace mutt::shepherd {

// Exports a game while the editor goes on. See docs/specs/bernard.md §2.
class ExportJob {
public:
    ExportJob(const newfoundland::FileSystem& files, bernard::ExportPlan plan, std::string folder, std::string program);
    // Cancels the export, and waits until it has stopped.
    ~ExportJob();
    ExportJob(const ExportJob&) = delete;
    ExportJob& operator=(const ExportJob&) = delete;

    const bernard::ExportPlan& plan() const { return plan_; }
    float progress() const { return progress_; }
    std::string step() const;
    void cancel() { cancelled_ = true; }
    bool isCancelled() const { return cancelled_; }
    // Empty until the export is over.
    const std::optional<Result<bernard::ExportResult>>& result();
    void wait();

private:
    const bernard::ExportPlan plan_;
    std::atomic<float> progress_ = 0.0f;
    std::atomic<bool> cancelled_ = false;
    mutable std::mutex mutex_;
    std::string step_;
    std::optional<Result<bernard::ExportResult>> result_;
    // The last member, because the work uses the others.
    std::future<Result<bernard::ExportResult>> work_;
};

}  // namespace mutt::shepherd
