#include <algorithm>
#include <format>

#include "mutt/engine/engine.h"
#include "mutt/labrador/asset_manager.h"
#include "panels.h"

namespace mutt::shepherd::ui {

std::string ExportWindow::folderOf(const Session& session) {
    return session.state.exportFolder.empty() ? session.engine().project().folder + "-export" : session.state.exportFolder;
}

void ExportWindow::folderChosen(Session& session, const newfoundland::FolderChosenEvent& event) {
    if (!std::exchange(choosing_, false)) {
        return;
    }
    if (!event.error.empty()) {
        session.notices().warn(event.error + ". Type the path of the folder instead.");
    } else if (event.path) {
        session.state.exportFolder = *event.path;
    }
}

void ExportWindow::start(Session& session, const EditorHost& host) {
    problem_.clear();
    job_.reset();
    const newfoundland::FileSystem& files = session.platform().files();
    const auto prepare = [&]() -> Result<void> {
        // Changes of other programs from the last second count as well.
        session.filesChanged(session.engine().assets().refresh());
        MUTT_TRY_ASSIGN(bernard::ExportPlan plan, bernard::planExport(session.engine().assets()));
        std::string program = host.program.path;
        if (program.empty()) {
            if (!session.engine().project().modules.empty()) {
                return Error(ErrorCode::Unavailable, "This game has C++ code. Export it from its own editor");
            }
            MUTT_TRY_ASSIGN(program, bernard::findProgram(files, files.programFolder()));
        } else {
            MUTT_TRY(bernard::checkProgram(files, host.program));
        }
        job_ = std::make_unique<ExportJob>(files, std::move(plan), folderOf(session), std::move(program));
        return {};
    };
    if (const auto prepared = prepare(); !prepared) {
        problem_ = prepared.error().text();
    }
}

bool ExportWindow::draw(Session& session) {
    if (!open) {
        return false;
    }
    bool wanted = false;
    const float unit = ImGui::GetFontSize();
    ImGui::SetNextWindowSize({unit * 38.0f, unit * 24.0f}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, {0.5f, 0.5f});
    if (!ImGui::Begin("Export", &open, ImGuiWindowFlags_NoDocking)) {
        ImGui::End();
        return false;
    }
    const bool running = job_ && !job_->result();
    ImGui::BeginDisabled(running);
    ImGui::TextUnformatted("Folder for the game. An earlier export in it is replaced");
    std::string folder = folderOf(session);
    const float button = unit * 7.0f;
    ImGui::SetNextItemWidth(-button - ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::InputText("##export folder", &folder)) {
        session.state.exportFolder = folder;
    }
    ImGui::SameLine();
    if (ImGui::Button("Choose...", {button, 0})) {
        choosing_ = true;
        session.platform().openFolderDialog(newfoundland::WindowId::None, folder);
    }
    const auto settings = bernard::readExportSettings(session.engine().project().section("export"));
    if (settings) {
        ImGui::TextDisabled("%s", std::format("{}, version {}, with {}", bernard::programFileName(session.engine().project().name),
                                              settings->version, settings->archive ? "one archive" : "loose files")
                                      .c_str());
    }
    if (ImGui::Button("Settings...")) {
        openSettings = true;
    }
    ImGui::SameLine();
    wanted = ImGui::Button("Export game");
    ImGui::EndDisabled();
    ImGui::Separator();

    if (running) {
        ImGui::ProgressBar(job_->progress(), {-FLT_MIN, 0});
        ImGui::TextUnformatted(job_->isCancelled() ? "Stopping" : job_->step().c_str());
        if (ImGui::Button("Cancel")) {
            job_->cancel();
        }
    } else if (job_ && job_->isCancelled() && !*job_->result()) {
        ImGui::TextUnformatted("The export was cancelled.");
    } else if (job_ && *job_->result()) {
        const bernard::ExportResult& made = **job_->result();
        ImGui::PushTextWrapPos();
        ImGui::TextUnformatted(
            std::format("The game is ready: {} ({:.1f} MB)", made.program, static_cast<double>(made.bytes) / 1e6).c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::Button("Open folder")) {
            session.notices().check(session.platform().openExternally(made.program.substr(0, made.program.rfind('/'))));
        }
        for (const std::string& warning : job_->plan().warnings) {
            ImGui::TextWrapped("%s.", warning.c_str());
        }
        const std::vector<std::string>& leftOut = job_->plan().leftOut;
        if (!leftOut.empty()) {
            ImGui::Spacing();
            ImGui::PushTextWrapPos();
            ImGui::Text("%d asset(s) are not used, so they were left out. If scripts load one of them by a name made of "
                        "several parts, add it in the settings.", static_cast<int>(leftOut.size()));
            ImGui::PopTextWrapPos();
            if (ImGui::BeginChild("Left out", {0, 0}, ImGuiChildFlags_Borders)) {
                for (const std::string& path : leftOut) {
                    if (ImGui::Selectable(path.c_str())) {
                        session.selectAssets({path});
                        session.revealing = path;
                    }
                }
            }
            ImGui::EndChild();
        }
    } else if (const std::string problem = job_ ? job_->result()->error().text() : problem_; !problem.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, Colors::error);
        ImGui::TextUnformatted("The game was not exported.");
        ImGui::PopStyleColor();
        ImGui::TextWrapped("%s", problem.c_str());
    }
    ImGui::End();
    return wanted;
}

}  // namespace mutt::shepherd::ui
