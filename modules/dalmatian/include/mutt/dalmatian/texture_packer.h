#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

#include "mutt/dalmatian/gpu_device.h"
#include "mutt/dalmatian/image.h"

// Puts small images into shared textures, so that they can share a draw call. See docs/specs/dalmatian.md §7.1.

namespace mutt::dalmatian {

// Where the pixels of an image are.
struct TexturePlace {
    TextureId texture = TextureId::None;
    // The size of the whole texture, which can hold other images too.
    PixelSize textureSize{};
    int x = 0;
    int y = 0;
    friend bool operator==(const TexturePlace&, const TexturePlace&) = default;
};

// Finds free places in an area, from the top down. Places are never given back.
class Skyline {
public:
    struct Position {
        int x = 0;
        int y = 0;
    };
    explicit Skyline(int side) : side_(side), steps_{{0, 0, side}} {}
    // Empty if there is no room.
    std::optional<Position> add(PixelSize size);

private:
    // The area below this line is free.
    struct Step {
        int x = 0;
        int y = 0;
        int width = 0;
    };
    int side_;
    std::vector<Step> steps_;
};

class TexturePacker;

// The space of one image in a page. It is given back when this is destroyed.
class PackedImage {
public:
    ~PackedImage();
    PackedImage(const PackedImage&) = delete;
    PackedImage& operator=(const PackedImage&) = delete;

    // Can change after a scene change, when pages are combined.
    const TexturePlace& place() const { return place_; }
    PixelSize size() const { return size_; }
    Filter filter() const { return filter_; }
    // The new image must have the same size.
    Result<void> replace(const Image& premultiplied);

private:
    friend class TexturePacker;
    PackedImage() = default;

    std::shared_ptr<TexturePacker> packer_;  // lives as long as any image
    TexturePlace place_;
    PixelSize size_;
    Filter filter_ = Filter::Nearest;
};

class TexturePacker : public std::enable_shared_from_this<TexturePacker> {
public:
    static constexpr int pageSize = 2048;
    static constexpr int largestImage = 512;
    // The edge of an image is repeated around it, so that its neighbours never show through.
    static constexpr int border = 2;

    static std::shared_ptr<TexturePacker> create(GpuDevice& gpu) {
        return std::shared_ptr<TexturePacker>(new TexturePacker(gpu));
    }

    static bool fits(PixelSize size) { return size.width <= largestImage && size.height <= largestImage; }
    Result<std::shared_ptr<PackedImage>> add(const Image& premultiplied, Filter filter);
    // Combines pages that are less than half full, if that saves a page. Not during a frame.
    Result<void> combinePages();

    std::size_t pageCount() const { return pages_.size(); }

private:
    friend class PackedImage;
    struct Page {
        TextureId texture = TextureId::None;
        Filter filter = Filter::Nearest;
        Skyline free{pageSize};
        std::vector<PackedImage*> images{};
    };

    explicit TexturePacker(GpuDevice& gpu) : gpu_(gpu) {}
    Result<Page> createPage(Filter filter);
    Result<void> combinePages(Filter filter);
    void remove(PackedImage& image);

    GpuDevice& gpu_;
    std::vector<Page> pages_;
};

}  // namespace mutt::dalmatian
