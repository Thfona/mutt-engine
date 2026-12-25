#include "mutt/kelpie/server.h"

#include <algorithm>
#include <exception>
#include <format>
#include <utility>

namespace mutt::kelpie {
namespace {

using collie::Array;
using collie::Object;
using collie::Value;

// Of JSON-RPC, and one of the protocol.
constexpr int parseError = -32700;
constexpr int invalidRequest = -32600;
constexpr int methodNotFound = -32601;
constexpr int invalidParameters = -32602;
constexpr int unsupportedVersion = -32022;

constexpr const char* versionKey = "io.modelcontextprotocol/protocolVersion";
constexpr const char* serverKey = "io.modelcontextprotocol/serverInfo";
// How long a client may keep a list, in milliseconds. It only changes with the program.
constexpr int lifetime = 3'600'000;
// Of a reply, so that it does not fill the memory of an assistant.
constexpr std::size_t maximumReply = 100'000;

const Value* entry(const Value& value, std::string_view key) {
    const Object* object = value.asObject();
    return object ? object->find(key) : nullptr;
}

std::string textOf(const Value* value) {
    const std::string* text = value ? value->asString() : nullptr;
    return text ? *text : std::string();
}

Array supportedVersions() { return {Value(Server::latestVersion), Value(Server::olderVersion)}; }

Object textContent(std::string text) {
    Object content;
    content.set("type", "text");
    content.set("text", std::move(text));
    return content;
}

std::string response(const Value& id, const char* key, Object content) {
    Object message;
    message.set("jsonrpc", "2.0");
    message.set("id", id);
    message.set(key, std::move(content));
    if (auto line = writeLine(message)) {
        return std::move(line).value();
    }
    // Only text that is not UTF-8 gets here.
    return R"({"jsonrpc":"2.0","id":null,"error":{"code":-32603,"message":"the answer could not be written"}})";
}

std::string failure(const Value& id, int code, std::string text, Value data = {}) {
    Object error;
    error.set("code", code);
    error.set("message", std::move(text));
    if (!data.isNull()) {
        error.set("data", std::move(data));
    }
    return response(id, "error", std::move(error));
}

Object toolFailure(std::string text) {
    Object result;
    result.set("content", Array{textContent(std::move(text))});
    result.set("isError", true);
    return result;
}

}  // namespace

Server::Server(ServerInfo info, std::vector<Tool> tools) : info_(std::move(info)), tools_(std::move(tools)) {}

std::string Server::answerTooLong() {
    return failure({}, invalidRequest, std::format("a message can have at most {} bytes", maximumLength));
}

Object Server::identity() const {
    Object info;
    info.set("name", "mutt");
    info.set("title", "Mutt Engine");
    info.set("version", info_.version);
    return info;
}

Object Server::discover() const {
    Object capabilities;
    capabilities.set("tools", Object());
    Object result;
    result.set("supportedVersions", supportedVersions());
    result.set("capabilities", std::move(capabilities));
    result.set("instructions", info_.instructions);
    result.set("ttlMs", lifetime);
    result.set("cacheScope", "private");
    return result;
}

Object Server::list(bool isLatest) const {
    Array list;
    for (const Tool& tool : tools_) {
        Object hints;
        hints.set("readOnlyHint", !tool.changes);
        hints.set("openWorldHint", false);
        Object item;
        item.set("name", tool.name);
        item.set("title", tool.title);
        item.set("description", tool.description);
        item.set("inputSchema", schemaOf(tool));
        item.set("annotations", std::move(hints));
        list.emplace_back(std::move(item));
    }
    Object result;
    result.set("tools", std::move(list));
    if (isLatest) {
        result.set("ttlMs", lifetime);
        result.set("cacheScope", "private");
    }
    return result;
}

Object Server::call(const Tool& tool, const Object& values) const {
    if (const auto checked = checkArguments(tool, values); !checked) {
        return toolFailure(checked.error().text());
    }
    Result<Reply> reply = Error(ErrorCode::Unsupported, "nothing happened");
    try {
        reply = tool.run(Arguments(values));
    } catch (const std::exception& error) {
        return toolFailure(std::format("{} stopped: {}", tool.name, error.what()));
    }
    if (!reply) {
        return toolFailure(reply.error().text());
    }
    Array content;
    if (!reply->picture.empty()) {
        Object picture;
        picture.set("type", "image");
        picture.set("data", toBase64(reply->picture));
        picture.set("mimeType", "image/png");
        content.emplace_back(std::move(picture));
    }
    Object result;
    if (!reply->data.isNull()) {
        const auto text = writeLine(reply->data);
        if (!text) {
            return toolFailure(text.error().text());
        }
        if (text->size() > maximumReply) {
            return toolFailure(std::format("The result has {} characters, which is too much at once. Ask for a part of it",
                                           text->size()));
        }
        content.emplace_back(textContent(*text));
        result.set("structuredContent", std::move(reply->data));
    }
    if (!reply->text.empty()) {
        content.emplace_back(textContent(std::move(reply->text)));
    }
    result.set("content", std::move(content));
    result.set("isError", false);
    return result;
}

std::optional<std::string> Server::answer(std::string_view message) {
    const auto parsed = collie::parse(message);
    if (!parsed) {
        return failure({}, parseError, parsed.error().text());
    }
    const Value* method = entry(*parsed, "method");
    const Value* id = entry(*parsed, "id");
    if (textOf(entry(*parsed, "jsonrpc")) != "2.0" || !method || !method->asString()) {
        // An answer to something that was never asked needs none.
        if (!method && id && (entry(*parsed, "result") || entry(*parsed, "error"))) {
            return std::nullopt;
        }
        return failure({}, invalidRequest, "this is not a request of JSON-RPC 2.0");
    }
    if (!id) {
        return std::nullopt;  // a notification
    }
    if (!id->asString() && !id->isNumber()) {
        return failure({}, invalidRequest, "the id of a request must be text or a number");
    }
    const std::string& name = *method->asString();
    const Value* parameters = entry(*parsed, "params");
    if (parameters && !parameters->asObject()) {
        return failure(*id, invalidParameters, "the parameters must be an object");
    }

    const Value* meta = parameters ? entry(*parameters, "_meta") : nullptr;
    const std::string version = textOf(meta ? entry(*meta, versionKey) : nullptr);
    if (!version.empty() && version != latestVersion) {
        Object data;
        data.set("supported", supportedVersions());
        data.set("requested", version);
        return failure(*id, unsupportedVersion, "Unsupported protocol version", std::move(data));
    }
    const bool isLatest = !version.empty();
    const auto finish = [&](Object result) {
        if (isLatest) {
            result.set("resultType", "complete");
            Object about;
            about.set(serverKey, identity());
            result.set("_meta", std::move(about));
        }
        return response(*id, "result", std::move(result));
    };

    if (!isLatest && name == "initialize") {
        // The client decides whether it can use this version.
        greeted_ = true;
        Object capabilities;
        capabilities.set("tools", Object());
        Object result;
        result.set("protocolVersion", olderVersion);
        result.set("capabilities", std::move(capabilities));
        result.set("serverInfo", identity());
        result.set("instructions", info_.instructions);
        return finish(std::move(result));
    }
    if (!isLatest && name == "ping") {
        return finish({});
    }
    if (!isLatest && !greeted_) {
        return failure(*id, invalidParameters,
                       std::format("the request must name its protocol version ({}), or come after initialize ({})",
                                   latestVersion, olderVersion));
    }
    if (isLatest && name == "server/discover") {
        return finish(discover());
    }
    if (name == "tools/list") {
        return finish(list(isLatest));
    }
    if (name == "tools/call") {
        const std::string toolName = textOf(parameters ? entry(*parameters, "name") : nullptr);
        const auto tool = std::ranges::find(tools_, toolName, &Tool::name);
        if (tool == tools_.end()) {
            return failure(*id, invalidParameters, "Unknown tool: " + toolName);
        }
        const Value* values = entry(*parameters, "arguments");
        if (values && !values->asObject()) {
            return failure(*id, invalidParameters, "the arguments must be an object");
        }
        return finish(call(*tool, values ? *values->asObject() : Object()));
    }
    return failure(*id, methodNotFound, "Method not found: " + name);
}

void Inbox::add(std::optional<std::string> message) {
    // Looking for the name first avoids reading each message twice.
    if (message && message->find("notifications/cancelled") != std::string::npos) {
        const auto parsed = collie::parse(*message);
        if (parsed && textOf(entry(*parsed, "method")) == "notifications/cancelled") {
            const Value* parameters = entry(*parsed, "params");
            const Value* cancelled = parameters ? entry(*parameters, "requestId") : nullptr;
            const std::scoped_lock lock(mutex_);
            std::erase_if(waiting_, [&](const Message& waiting) {
                const auto other = waiting.text ? collie::parse(*waiting.text) : Result<Value>(Value());
                const Value* id = other ? entry(*other, "id") : nullptr;
                return cancelled && id && *id == *cancelled;
            });
            return;
        }
    }
    {
        const std::scoped_lock lock(mutex_);
        waiting_.push_back({std::move(message)});
    }
    changed_.notify_one();
}

void Inbox::close() {
    {
        const std::scoped_lock lock(mutex_);
        closed_ = true;
    }
    changed_.notify_one();
}

std::optional<Inbox::Message> Inbox::next() {
    std::unique_lock lock(mutex_);
    changed_.wait(lock, [this] { return closed_ || !waiting_.empty(); });
    if (waiting_.empty()) {
        return std::nullopt;
    }
    Message message = std::move(waiting_.front());
    waiting_.pop_front();
    return message;
}

Result<std::string> writeLine(const Value& value) {
    MUTT_TRY_ASSIGN(const std::string text, collie::write(value));
    // Line breaks inside of texts are escaped, so all others are only there for people.
    std::string line;
    line.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\n') {
            line += text[i];
            continue;
        }
        while (i + 1 < text.size() && text[i + 1] == ' ') {
            ++i;
        }
    }
    return line;
}

std::string toBase64(std::span<const std::byte> bytes) {
    constexpr const char* letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string text;
    text.reserve((bytes.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const std::size_t count = std::min<std::size_t>(bytes.size() - i, 3);
        unsigned bits = 0;
        for (std::size_t j = 0; j < 3; ++j) {
            bits = bits << 8 | (j < count ? std::to_integer<unsigned>(bytes[i + j]) : 0u);
        }
        for (std::size_t j = 0; j < 4; ++j) {
            text += j <= count ? letters[bits >> (18 - 6 * j) & 63] : '=';
        }
    }
    return text;
}

}  // namespace mutt::kelpie
