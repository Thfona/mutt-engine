#include "mutt/kelpie/tools.h"

#include <utility>

#include "tool_lists.h"

namespace mutt::kelpie {
namespace {

std::string joined(const std::vector<std::string>& lines) {
    std::string text;
    for (const std::string& line : lines) {
        text += (text.empty() ? "" : "\n") + line;
    }
    return text;
}

}  // namespace

std::vector<Tool> makeTools(Workspace& workspace) {
    std::vector<Tool> tools;
    for (auto& list : {learningTools(workspace), lookingTools(workspace), changingTools(workspace), runningTools(workspace)}) {
        for (const Tool& tool : list) {
            if (!tool.changes || !workspace.options().readOnly) {
                tools.push_back(tool);
            }
        }
    }
    for (Tool& tool : tools) {
        tool.run = [&workspace, run = std::move(tool.run)](const Arguments& arguments) -> Result<Reply> {
            MUTT_TRY(workspace.update());
            const LogWatch log;
            auto reply = run(arguments);
            const std::string logged = joined(log.lines());
            if (logged.empty()) {
                return reply;
            }
            if (!reply) {
                return Error(reply.error().code(), reply.error().text() + "\nLogged meanwhile:\n" + logged);
            }
            reply->text += (reply->text.empty() ? "" : "\n") + ("Logged meanwhile:\n" + logged);
            return reply;
        };
    }
    return tools;
}

}  // namespace mutt::kelpie
