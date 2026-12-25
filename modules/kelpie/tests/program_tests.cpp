#include <SDL3/SDL.h>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <format>
#include <optional>
#include <string>
#include <vector>

#include "mutt/collie/value.h"
#include "mutt/kelpie/runner.h"
#include "project_copy.h"

using namespace mutt;
using namespace mutt::kelpie;
using namespace mutt::kelpie::test;
using collie::Value;

namespace {

bool has(const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; }

// An AI program that has started the real server. It uses no graphics driver, because sanitizers would report the mistakes
// of the driver. The image tests cover pictures.
class Client {
public:
    explicit Client(std::vector<std::string> options, const std::string& program = MUTT_MCP) {
        options.insert(options.begin(), program);
        std::vector<const char*> arguments;
        for (const std::string& option : options) {
            arguments.push_back(option.c_str());
        }
        arguments.push_back(nullptr);
        const SDL_PropertiesID properties = SDL_CreateProperties();
        SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, arguments.data());
        SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_INHERITED);
        process_ = SDL_CreateProcessWithProperties(properties);
        SDL_DestroyProperties(properties);
        REQUIRE(process_);
    }
    ~Client() {
        SDL_KillProcess(process_, true);
        SDL_DestroyProcess(process_);
    }
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    void send(const std::string& text) const {
        SDL_IOStream* input = SDL_GetProcessInput(process_);
        std::size_t sent = 0;
        for (int wait = 0; sent < text.size() && wait < patience; ++wait) {
            sent += SDL_WriteIO(input, text.data() + sent, text.size() - sent);
            if (sent < text.size()) {
                SDL_Delay(1);
            }
        }
        REQUIRE(sent == text.size());
        SDL_FlushIO(input);
    }
    void call(const std::string& tool, const std::string& arguments = "{}") {
        send(std::format(R"({{"jsonrpc": "2.0", "id": {}, "method": "tools/call", "params": {{"name": "{}", "arguments": {}, )"
                         R"("_meta": {{"io.modelcontextprotocol/protocolVersion": "2026-07-28"}}}}}})", ++id_, tool, arguments) +
             "\n");
    }
    // Everything on standard output must be a message.
    std::string receive() {
        for (int wait = 0; wait < patience; ++wait) {
            if (const auto end = received_.find('\n'); end != std::string::npos) {
                std::string line = received_.substr(0, end);
                received_.erase(0, end + 1);
                REQUIRE(collie::parse(line).ok());
                return line;
            }
            std::array<char, 4096> buffer{};
            const std::size_t count = SDL_ReadIO(SDL_GetProcessOutput(process_), buffer.data(), buffer.size());
            received_.append(buffer.data(), count);
            if (count == 0) {
                SDL_Delay(1);
            }
        }
        FAIL("the server does not answer");
        return {};
    }
    std::string ask(const std::string& tool, const std::string& arguments = "{}") {
        call(tool, arguments);
        return receive();
    }
    // Closes its input, and returns the exit code.
    int finish() const {
        SDL_CloseIO(SDL_GetProcessInput(process_));
        int code = -1;
        for (int wait = 0; wait < patience; ++wait) {
            if (SDL_WaitProcess(process_, false, &code)) {
                return code;
            }
            SDL_Delay(1);
        }
        return -1;
    }

private:
    static constexpr int patience = 60'000;  // about a minute
    SDL_Process* process_ = nullptr;
    std::string received_;
    int id_ = 0;
};

}  // namespace

TEST_CASE("the program answers both versions of the protocol until its input is closed") {
    const ProjectCopy project("platformer");
    Client client({"--gpu", "none", "--project", project.folder});
    client.send(R"({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-11-25"}})"
                "\r\n\n"
                R"({"jsonrpc": "2.0", "method": "notifications/initialized"})"
                "\nnonsense\n"
                R"({"jsonrpc": "2.0", "id": 2, "method": "tools/list"})"
                "\n");
    CHECK(has(client.receive(), "2025-11-25"));
    CHECK(has(client.receive(), "-32700"));
    CHECK(has(client.receive(), "read_scene"));
    const std::string info = client.ask("project_info");
    CHECK(has(info, R"("isError": false)"));
    CHECK(has(info, R"("resultType": "complete")"));
    CHECK(client.finish() == 0);
}

TEST_CASE("the program edits a scene and undoes it, but not if it may only read") {
    const ProjectCopy project("platformer");
    const std::string change = R"({"path": "res://scenes/level1.scene", "name": "Add a sign",
        "changes": [{"do": "add_object", "name": "Sign", "components": ["SpriteRenderer"]}]})";
    std::string line = change;
    std::erase(line, '\n');
    Client client({"--gpu", "none", "--project", project.folder});
    REQUIRE(has(client.ask("project_info"), R"("isError": false)"));
    const Files before = project.content();

    CHECK(has(client.ask("edit_scene", line), R"("isError": false)"));
    CHECK(has(project.content().at("scenes/level1.scene"), "Sign"));
    CHECK(has(client.ask("undo"), "Add a sign"));
    CHECK(project.content() == before);
    CHECK(client.finish() == 0);

    Client reader({"--gpu", "none", "--project", project.folder, "--read-only"});
    CHECK(has(reader.ask("edit_scene", line), "error"));
    CHECK(project.content() == before);
    CHECK(reader.finish() == 0);
}

TEST_CASE("the program of a game with C++ code knows the components of its modules") {
    const ProjectCopy project("cpp_module/game");
    Client client({"--gpu", "none", "--project", project.folder}, CPP_MODULE_MCP);
    CHECK(has(client.ask("project_info"), R"("problems": [])"));
    CHECK(has(client.ask("describe_component", R"({"name": "Spinner"})"), "Turns its object at a constant speed"));

    CHECK(has(client.ask("edit_scene", R"({"path": "res://main.scene", "name": "Slower", "changes": )"
                                       R"([{"do": "set", "object": "Wheel", "values": {"Spinner.speed": 360}}]})"),
              R"("isError": false)"));
    CHECK(has(project.content().at("main.scene"), ": 360"));
    CHECK(has(client.ask("start_game"), R"("isError": false)"));
    CHECK(has(client.ask("play_game", R"({"game": "game1", "steps": [{"frames": 130}]})"), R"("isError": false)"));
    CHECK(has(client.ask("read_object", R"({"game": "game1", "object": "Wheel"})"), R"("turns": 2)"));
    CHECK(client.finish() == 0);

    // The ordinary program says what is missing.
    Client ordinary({"--gpu", "none", "--project", project.folder});
    CHECK(has(ordinary.ask("project_info"), "spinner"));
}

TEST_CASE("a message that is too long is skipped") {
    const ProjectCopy project(Files{});
    Client client({"--gpu", "none", "--project", project.folder});
    client.send(std::string((std::size_t{16} << 20) + 10, ' ') + "\n");
    CHECK(has(client.receive(), "at most"));
    CHECK(has(client.ask("project_info"), R"("isError": false)"));
}

TEST_CASE("the program does not start with wrong arguments, and says why a project does not open") {
    CHECK(Client({"--cat"}).finish() == 1);
    CHECK(Client({}).finish() == 1);
    Client client({"--project", "does/not/exist"});
    CHECK(has(client.ask("project_info"), "could not be opened"));
    CHECK(client.finish() == 0);
}

TEST_CASE("arguments are read") {
    const auto all = parseArguments({"--project", "game/", "--read-only", "--gpu", "vulkan", "--log-level", "warning"});
    REQUIRE(all.ok());
    CHECK(all->project == "game");
    CHECK(all->readOnly);
    CHECK(all->gpu == "vulkan");
    CHECK(all->logLevel == beagle::Severity::Warning);
    CHECK_FALSE(parseArguments({"--project"}).ok());
    CHECK(parseArguments({"--project", "a", "--gpu", "none"}).ok());
    CHECK_FALSE(parseArguments({"--project", "a", "--gpu", "metal"}).ok());
    CHECK_FALSE(parseArguments({"--read-only"}).ok());
}

TEST_CASE("two programs can open and import the same project at once") {
    for (int round = 0; round < 3; ++round) {
        const ProjectCopy project("night_watch");
        // Without these, both programs have to make them.
        for (const auto& file : project.content()) {
            if (file.first.ends_with(".lua.meta")) {
                REQUIRE(project.files.remove(project.folder + "/" + file.first).ok());
            }
        }
        const std::vector<std::string> options{"--gpu", "none", "--project", project.folder};
        std::array<Client, 2> clients{Client(options), Client(options)};
        const std::array scenes{"farm", "forest", "house", "menu", "ending"};
        for (Client& client : clients) {
            client.call("project_info");
            for (const char* scene : scenes) {
                client.call("read_scene", std::format(R"({{"path": "res://scenes/{}.scene"}})", scene));
            }
            client.call("list_assets", R"({"type": "Script"})");
        }
        for (Client& client : clients) {
            const std::string info = client.receive();
            INFO(info);
            CHECK(has(info, R"("problems": [])"));
            for (const char* scene : scenes) {
                const std::string text = client.receive();
                INFO(scene << "\n" << text);
                CHECK(has(text, R"("isError": false)"));
                CHECK_FALSE(has(text, "Logged meanwhile"));
            }
            CHECK(has(client.receive(), "res://scripts/dog.lua"));
        }
        // Nobody has left a half-written file.
        for (const auto& file : project.content()) {
            CHECK_FALSE(file.first.ends_with(".tmp"));
            if (file.first.ends_with(".meta")) {
                CHECK(collie::parse(file.second).ok());
            }
        }
        for (Client& client : clients) {
            CHECK(client.finish() == 0);
        }
    }
}
