#include <catch2/catch_test_macros.hpp>
#include <format>
#include <stdexcept>
#include <string>
#include <thread>

#include "mutt/kelpie/server.h"

using namespace mutt;
using namespace mutt::kelpie;
using collie::Value;

namespace {

Server makeServer() {
    std::vector<Tool> tools;
    tools.push_back({.name = "double",
                     .title = "Double",
                     .description = "Doubles a number",
                     .arguments = {{"value", Argument::Type::Integer, "The number", true, 0, 100},
                                   {"at", Argument::Type::Point, "Unused"}},
                     .run = [](const Arguments& arguments) -> Result<Reply> {
                         collie::Object data;
                         data.set("result", arguments.integer("value", 0) * 2);
                         return Reply{.data = std::move(data), .text = "done"};
                     }});
    tools.push_back({.name = "draw", .title = "Draw", .description = "A picture", .changes = true,
                     .run = [](const Arguments&) -> Result<Reply> {
                         return Reply{.picture = {std::byte{'M'}, std::byte{'u'}, std::byte{'t'}, std::byte{'t'}}};
                     }});
    tools.push_back({.name = "fail", .title = "Fail", .description = "Fails", .run = [](const Arguments&) -> Result<Reply> {
                         return Error(ErrorCode::NotFound, "it is gone");
                     }});
    tools.push_back({.name = "throw", .title = "Throw", .description = "Throws",
                     .run = [](const Arguments&) -> Result<Reply> { throw std::runtime_error("oh no"); }});
    return Server({"1.2.3", "Read this first"}, std::move(tools));
}

// A request of the latest version.
std::string request(const std::string& method, const std::string& parameters = {}) {
    return std::format(R"({{"jsonrpc": "2.0", "id": 7, "method": "{}", "params": {{{}{}"_meta":
        {{"io.modelcontextprotocol/protocolVersion": "2026-07-28"}}}}}})", method, parameters, parameters.empty() ? "" : ", ");
}
std::string callOf(const std::string& tool, const std::string& arguments = "{}") {
    return request("tools/call", std::format(R"("name": "{}", "arguments": {})", tool, arguments));
}

// Follows keys and positions, such as {"result", "tools", "0"}.
Value at(const Value& value, std::initializer_list<std::string_view> keys) {
    Value current = value;
    for (const std::string_view key : keys) {
        const Value* next = nullptr;
        if (const auto* object = current.asObject()) {
            next = object->find(key);
        } else if (const auto* array = current.asArray()) {
            const std::size_t index = std::stoul(std::string(key));
            next = index < array->size() ? &(*array)[index] : nullptr;
        }
        current = next ? Value(*next) : Value();
    }
    return current;
}

Value answered(Server& server, const std::string& message) {
    const auto line = server.answer(message);
    REQUIRE(line);
    CHECK(line->find('\n') == std::string::npos);
    const auto parsed = collie::parse(*line);
    REQUIRE(parsed.ok());
    CHECK(at(*parsed, {"jsonrpc"}) == Value("2.0"));
    return *parsed;
}

}  // namespace

TEST_CASE("a client of the latest version discovers the server and its tools") {
    Server server = makeServer();

    const Value found = answered(server, request("server/discover"));
    CHECK(at(found, {"id"}) == Value(7));
    CHECK(at(found, {"result", "resultType"}) == Value("complete"));
    CHECK(at(found, {"result", "supportedVersions", "0"}) == Value("2026-07-28"));
    CHECK(at(found, {"result", "capabilities", "tools"}) == Value(collie::Object()));
    CHECK(at(found, {"result", "instructions"}) == Value("Read this first"));
    CHECK(at(found, {"result", "_meta", "io.modelcontextprotocol/serverInfo", "version"}) == Value("1.2.3"));

    const Value tools = answered(server, request("tools/list"));
    CHECK(at(tools, {"result", "tools", "0", "name"}) == Value("double"));
    CHECK(at(tools, {"result", "tools", "0", "inputSchema", "properties", "value", "type"}) == Value("integer"));
    CHECK(at(tools, {"result", "tools", "0", "inputSchema", "required", "0"}) == Value("value"));
    CHECK(at(tools, {"result", "tools", "0", "inputSchema", "additionalProperties"}) == Value(false));
    CHECK(at(tools, {"result", "tools", "0", "annotations", "readOnlyHint"}) == Value(true));
    CHECK(at(tools, {"result", "tools", "1", "annotations", "readOnlyHint"}) == Value(false));
    CHECK(at(tools, {"result", "ttlMs"}).isNumber());
}

TEST_CASE("a client of the older version begins with a handshake") {
    Server server = makeServer();
    CHECK(at(answered(server, R"({"jsonrpc": "2.0", "id": "a", "method": "tools/list"})"), {"error", "code"}) ==
          Value(-32602));

    const Value welcome = answered(server, R"({"jsonrpc": "2.0", "id": "b", "method": "initialize", "params":
        {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}}})");
    CHECK(at(welcome, {"id"}) == Value("b"));
    CHECK(at(welcome, {"result", "protocolVersion"}) == Value("2025-11-25"));
    CHECK(at(welcome, {"result", "serverInfo", "name"}) == Value("mutt"));
    CHECK_FALSE(server.answer(R"({"jsonrpc": "2.0", "method": "notifications/initialized"})"));
    CHECK(at(answered(server, R"({"jsonrpc": "2.0", "id": 1, "method": "ping"})"), {"result"}) == Value(collie::Object()));

    const Value tools = answered(server, R"({"jsonrpc": "2.0", "id": 2, "method": "tools/list"})");
    CHECK(at(tools, {"result", "tools", "3", "name"}) == Value("throw"));
    CHECK(at(tools, {"result", "resultType"}).isNull());
    const Value result = answered(
        server, R"({"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {"name": "double", "arguments": {"value": 4}}})");
    CHECK(at(result, {"result", "structuredContent", "result"}) == Value(8));
}

TEST_CASE("a tool returns data twice, text, and pictures") {
    Server server = makeServer();

    const Value data = answered(server, callOf("double", R"({"value": 21, "at": [1, 2.5]})"));
    CHECK(at(data, {"result", "isError"}) == Value(false));
    CHECK(at(data, {"result", "structuredContent", "result"}) == Value(42));
    CHECK(at(data, {"result", "content", "0", "text"}) == Value(R"({"result": 42})"));
    CHECK(at(data, {"result", "content", "1", "text"}) == Value("done"));

    const Value picture = answered(server, callOf("draw"));
    CHECK(at(picture, {"result", "content", "0", "type"}) == Value("image"));
    CHECK(at(picture, {"result", "content", "0", "mimeType"}) == Value("image/png"));
    CHECK(at(picture, {"result", "content", "0", "data"}) == Value("TXV0dA=="));
}

TEST_CASE("wrong arguments and failures are results that say what is wrong") {
    Server server = makeServer();
    const auto textOf = [&](const std::string& message) {
        const Value result = answered(server, message);
        CHECK(at(result, {"result", "isError"}) == Value(true));
        const Value text = at(result, {"result", "content", "0", "text"});
        return text.asString() ? *text.asString() : std::string();
    };
    CHECK(textOf(callOf("double")).find("\"value\" is missing") != std::string::npos);
    CHECK(textOf(callOf("double", R"({"valeu": 1})")).find("no argument \"valeu\"") != std::string::npos);
    CHECK(textOf(callOf("double", R"({"valeu": 1})")).find("value (required), at") != std::string::npos);
    CHECK(textOf(callOf("double", R"({"value": 1.5})")).find("a whole number") != std::string::npos);
    CHECK(textOf(callOf("double", R"({"value": 101})")).find("from 0 to 100") != std::string::npos);
    CHECK(textOf(callOf("double", R"({"value": 1, "at": [1]})")).find("two numbers") != std::string::npos);
    CHECK(textOf(callOf("fail")) == "it is gone");
    CHECK(textOf(callOf("throw")).find("oh no") != std::string::npos);
}

TEST_CASE("broken messages are answered with an error, and the next one works") {
    Server server = makeServer();
    const auto codeOf = [&](const std::string& message) { return at(answered(server, message), {"error", "code"}); };
    CHECK(codeOf("{") == Value(-32700));
    CHECK(codeOf("[]") == Value(-32600));
    CHECK(codeOf(R"({"id": 1, "method": "ping"})") == Value(-32600));
    CHECK(codeOf(R"({"jsonrpc": "2.0", "id": null, "method": "ping"})") == Value(-32600));
    CHECK(codeOf(R"({"jsonrpc": "2.0", "id": 1, "method": "tools/list", "params": []})") == Value(-32602));
    CHECK(codeOf(request("resources/list")) == Value(-32601));
    CHECK(codeOf(callOf("missing")) == Value(-32602));
    CHECK(codeOf(callOf("double", "[]")) == Value(-32602));
    CHECK(collie::parse(Server::answerTooLong()).ok());
    CHECK_FALSE(server.answer(R"({"jsonrpc": "2.0", "id": 1, "result": {}})"));

    const Value version = answered(server, R"({"jsonrpc": "2.0", "id": 1, "method": "tools/list", "params": {"_meta":
        {"io.modelcontextprotocol/protocolVersion": "1999-01-01"}}})");
    CHECK(at(version, {"error", "code"}) == Value(-32022));
    CHECK(at(version, {"error", "data", "requested"}) == Value("1999-01-01"));
    CHECK(at(version, {"error", "data", "supported", "1"}) == Value("2025-11-25"));

    CHECK(at(answered(server, callOf("double", R"({"value": 1})")), {"result", "isError"}) == Value(false));
}

TEST_CASE("a cancelled request that has not started is dropped") {
    Inbox inbox;
    inbox.add(R"({"jsonrpc": "2.0", "id": 1, "method": "a"})");
    inbox.add(R"({"jsonrpc": "2.0", "id": "1", "method": "b"})");
    inbox.add(std::nullopt);
    inbox.add(R"({"jsonrpc": "2.0", "method": "notifications/cancelled", "params": {"requestId": 1}})");
    std::thread other([&] {
        inbox.add("last");
        inbox.close();
    });

    CHECK(inbox.next()->text->find("\"b\"") != std::string::npos);
    CHECK_FALSE(inbox.next()->text);
    CHECK(inbox.next()->text == "last");
    CHECK_FALSE(inbox.next());
    other.join();
}

TEST_CASE("data is written in one line without changing texts") {
    const Value value = collie::parse(R"({"a": [{"b": "x\n   y"}, [1, 2]], "c": {}})").value();
    const std::string line = writeLine(value).value();
    CHECK(line.find('\n') == std::string::npos);
    CHECK(collie::parse(line).value() == value);
    CHECK_FALSE(writeLine(Value("\xff")).ok());
}

TEST_CASE("bytes are written as Base64") {
    const auto encoded = [](std::string_view text) { return toBase64(std::as_bytes(std::span(text.data(), text.size()))); };
    CHECK(encoded("").empty());
    CHECK(encoded("f") == "Zg==");
    CHECK(encoded("fo") == "Zm8=");
    CHECK(encoded("foobar") == "Zm9vYmFy");
    CHECK(encoded("\xff\xfe\xfd") == "//79");
}
