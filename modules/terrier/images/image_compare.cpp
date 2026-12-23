#include "image_compare.h"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <stdexcept>

#include "mutt/dalmatian/camera.h"
#include "mutt/dalmatian/rendering_service.h"

namespace mutt::terrier {
namespace {

using namespace dalmatian;

template <class T>
T orThrow(Result<T> result) {
    if (!result) {
        throw std::runtime_error(result.error().text());
    }
    if constexpr (!std::is_void_v<T>) {
        return std::move(result).value();
    }
}

void save(const newfoundland::FileSystem& files, const std::string& path, const Image& image) {
    const auto bytes = orThrow(encodePng(image));
    orThrow(files.createFolder(path.substr(0, path.rfind('/'))));
    orThrow(files.writeAtomic(path, std::span<const std::byte>(bytes)));
}

bool updating() {
#ifdef _MSC_VER
#pragma warning(suppress : 4996)
#endif
    const char* value = std::getenv("MUTT_UPDATE_IMAGES");
    return value && *value;
}

}  // namespace

Image drawImage(HeadlessEngine& engine, GpuDevice& gpu, PixelSize size) {
    const Camera* camera = Camera::find(engine.world());
    if (!camera) {
        throw std::logic_error("the scene has no camera");
    }
    const TextureId texture = orThrow(gpu.createTexture({.size = size, .target = true}));
    orThrow(gpu.beginFrame());
    RenderingService& rendering = *engine.world().service<RenderingService>();
    orThrow(rendering.draw(camera->view(1.0f, rendering.layoutFor(size)), {texture, size, TextureFormat::Rgba8},
                           camera->background(), 1.0f));
    orThrow(gpu.endFrame());
    Image image{size, orThrow(gpu.readTexture(texture))};
    gpu.destroyTexture(texture);
    return image;
}

Image drawFrame(HeadlessEngine& engine, GpuDevice& gpu, PixelSize size) {
    const TextureId texture = orThrow(gpu.createTexture({.size = size, .target = true}));
    orThrow(gpu.beginFrame());
    RenderingService& rendering = *engine.world().service<RenderingService>();
    rendering.setTarget(RenderTarget{texture, size, TextureFormat::Rgba8});
    engine.run(1);
    rendering.setTarget(std::nullopt);
    orThrow(gpu.endFrame());
    Image image{size, orThrow(gpu.readTexture(texture))};
    gpu.destroyTexture(texture);
    return image;
}

std::string compareWithReference(const Image& actual, const std::string& name) {
    const newfoundland::FileSystem files;
    const std::string referencePath = std::string(MUTT_REFERENCE_FOLDER) + "/" + name + ".png";
    if (updating()) {
        save(files, referencePath, actual);
        return {};
    }

    const std::string output = std::string(MUTT_OUTPUT_FOLDER) + "/" + name;
    const auto bytes = files.read(referencePath);
    if (!bytes) {
        save(files, output + "-actual.png", actual);
        return bytes.error().text();
    }
    const Image expected = orThrow(decodePng(*bytes));
    if (expected.size != actual.size) {
        save(files, output + "-actual.png", actual);
        return "the picture has another size than " + referencePath;
    }
    Image difference{actual.size, std::vector<std::byte>(actual.pixels.size())};
    std::size_t different = 0;
    for (std::size_t pixel = 0; pixel < actual.pixels.size(); pixel += 4) {
        int largest = 0;
        for (std::size_t channel = pixel; channel < pixel + 4; ++channel) {
            largest = std::max(largest, std::abs(std::to_integer<int>(actual.pixels[channel]) -
                                                 std::to_integer<int>(expected.pixels[channel])));
        }
        different += largest > 2 ? 1 : 0;
        // Small differences would be hard to see.
        const auto shown = static_cast<std::byte>(largest > 2 ? std::max(largest, 96) : 0);
        std::fill_n(difference.pixels.begin() + static_cast<std::ptrdiff_t>(pixel), 3, shown);
        difference.pixels[pixel + 3] = std::byte{255};
    }
    const std::size_t pixels = actual.pixels.size() / 4;
    if (different * 1000 <= pixels) {
        return {};
    }
    save(files, output + "-actual.png", actual);
    save(files, output + "-difference.png", difference);
    return std::format("{} of {} pixels differ from {}. See {}-actual.png and {}-difference.png", different, pixels,
                       referencePath, output, output);
}

}  // namespace mutt::terrier
