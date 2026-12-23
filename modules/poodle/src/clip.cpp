#include "mutt/poodle/clip.h"

#include <algorithm>
#include <cmath>
#include <format>

#include "mutt/beagle/log.h"
#include "mutt/collie/value.h"

namespace mutt::poodle {
namespace {

constexpr int version = 1;

Error invalid(std::string text) { return Error(ErrorCode::InvalidData, std::move(text)); }

Result<Clip::Frame> readFrame(const collie::Value& value, double start) {
    const collie::Object* object = value.asObject();
    if (!object) {
        return invalid(std::format("expected an object, not {}", value.typeName()));
    }
    Clip::Frame frame;
    const collie::Value* region = object->find("region");
    const collie::Array* numbers = region ? region->asArray() : nullptr;
    if (!numbers || numbers->size() != 4 || !std::ranges::all_of(*numbers, &collie::Value::isNumber)) {
        return invalid("region must be four numbers");
    }
    const auto number = [&](std::size_t i) { return static_cast<float>((*numbers)[i].number()); };
    frame.region = {number(0), number(1), number(2), number(3)};
    // Written so that NaN is refused too.
    if (!(frame.region.x >= 0 && frame.region.y >= 0 && frame.region.width > 0 && frame.region.height > 0)) {
        return invalid("region must be an area of the image");
    }
    const collie::Value* duration = object->find("duration");
    if (!duration || !duration->isNumber() || !(duration->number() > 0) || !std::isfinite(duration->number())) {
        return invalid("duration must be a number of seconds greater than zero");
    }
    frame.end = start + duration->number();
    if (const collie::Value* event = object->find("event")) {
        if (!event->asString() || event->asString()->empty()) {
            return invalid("event must be the name of an event");
        }
        frame.event = *event->asString();
    }
    return frame;
}

}  // namespace

const Clip::Frame& Clip::frameAt(double time) const {
    const auto it = std::ranges::upper_bound(data_.frames, time, {}, &Frame::end);
    return it == data_.frames.end() ? data_.frames.back() : *it;
}

Result<Clip::Decoded> ClipLoader::decode(std::span<const std::byte> bytes, const collie::Value&) {
    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    MUTT_TRY_ASSIGN(const collie::Object file, collie::parseFile(text, "mutt.anim", version));
    Clip::Decoded data;

    const collie::Value* texture = file.find("texture");
    if (!texture) {
        return invalid("the clip has no \"texture\"");
    }
    MUTT_TRY_ASSIGN(data.texture, collie::readAssetReference(*texture));
    if (const collie::Value* loop = file.find("loop")) {
        if (!loop->asBool()) {
            return invalid("loop must be true or false");
        }
        data.loop = *loop->asBool();
    }
    const collie::Value* frames = file.find("frames");
    const collie::Array* list = frames ? frames->asArray() : nullptr;
    if (!list || list->empty()) {
        return invalid("a clip needs at least one frame");
    }
    for (std::size_t i = 0; i < list->size(); ++i) {
        auto frame = readFrame((*list)[i], data.frames.empty() ? 0.0 : data.frames.back().end);
        if (!frame) {
            return std::move(frame).error().withContext(std::format("frame {}", i + 1));
        }
        data.frames.push_back(std::move(frame).value());
    }
    return data;
}

Result<std::unique_ptr<Clip>> ClipLoader::finalize(Clip::Decoded decoded, labrador::LoadContext& context) {
    auto texture = context.load<dalmatian::Texture>(decoded.texture);
    if (texture.slot() && texture.slot()->isLoaded()) {
        const auto [width, height] = texture->size();
        for (std::size_t i = 0; i < decoded.frames.size(); ++i) {
            const Vec2 last = decoded.frames[i].region.max();
            if (last.x > static_cast<float>(width) || last.y > static_cast<float>(height)) {
                MUTT_LOG_WARN("poodle", "frame {} of {} reaches outside its image", i + 1, context.path());
            }
        }
    }
    return std::make_unique<Clip>(std::move(decoded), std::move(texture));
}

}  // namespace mutt::poodle
