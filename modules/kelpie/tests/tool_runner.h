#pragma once

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mutt/basenji/assert.h"
#include "mutt/collie/value.h"
#include "mutt/kelpie/server.h"
#include "mutt/kelpie/tools.h"
#include "mutt/kelpie/workspace.h"

namespace mutt::kelpie::test {

// Runs the tools as the program does, without the protocol.
struct Tools {
    Workspace workspace;
    std::vector<Tool> tools = makeTools(workspace);

    explicit Tools(const std::string& folder, WorkspaceOptions options = {}) : workspace(in(folder, std::move(options))) {
        basenji::setMainThread();
    }
    static WorkspaceOptions in(const std::string& folder, WorkspaceOptions options) {
        options.folder = folder;
        options.withoutGpu = true;
        return options;
    }

    Result<Reply> run(const std::string& name, const std::string& arguments = "{}") {
        const auto tool = std::ranges::find(tools, name, &Tool::name);
        REQUIRE(tool != tools.end());
        const collie::Value values = collie::parse(arguments).value();
        if (const auto checked = checkArguments(*tool, *values.asObject()); !checked) {
            return checked.error();
        }
        return tool->run(Arguments(*values.asObject()));
    }
    // The data as text without line breaks, or the text.
    std::string text(const std::string& name, const std::string& arguments = "{}") {
        const auto reply = run(name, arguments);
        REQUIRE(reply.ok());
        return reply->data.isNull() ? reply->text : writeLine(reply->data).value() + reply->text;
    }
    std::string error(const std::string& name, const std::string& arguments = "{}") {
        const auto reply = run(name, arguments);
        REQUIRE_FALSE(reply.ok());
        return reply.error().text();
    }
};

inline bool has(const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; }

}  // namespace mutt::kelpie::test
