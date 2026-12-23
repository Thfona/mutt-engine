#include "mutt/dalmatian/texture_packer.h"

#include <algorithm>
#include <cstring>
#include <cstdint>
#include <functional>
#include <iterator>
#include <utility>

#include "mutt/basenji/assert.h"

namespace mutt::dalmatian {
namespace {

constexpr std::size_t bytesPerPixel = 4;
constexpr int border = TexturePacker::border;

PixelSize withBorder(PixelSize size) { return {size.width + 2 * border, size.height + 2 * border}; }

std::vector<std::byte> pixelsWithBorder(const Image& image) {
    const auto [width, height] = image.size;
    const PixelSize outer = withBorder(image.size);
    std::vector<std::byte> pixels(static_cast<std::size_t>(outer.width) * static_cast<std::size_t>(outer.height) *
                                  bytesPerPixel);
    std::byte* target = pixels.data();
    for (int y = 0; y < outer.height; ++y) {
        const int row = std::clamp(y - border, 0, height - 1);
        for (int x = 0; x < outer.width; ++x, target += bytesPerPixel) {
            const int column = std::clamp(x - border, 0, width - 1);
            const auto source = static_cast<std::size_t>(row) * static_cast<std::size_t>(width) +
                                static_cast<std::size_t>(column);
            std::memcpy(target, image.pixels.data() + source * bytesPerPixel, bytesPerPixel);
        }
    }
    return pixels;
}

// An image and its border, from the pixels of its page.
std::vector<std::byte> cutOut(const std::vector<std::byte>& page, const TexturePlace& place, PixelSize size) {
    const PixelSize outer = withBorder(size);
    const std::size_t row = static_cast<std::size_t>(outer.width) * bytesPerPixel;
    std::vector<std::byte> pixels(row * static_cast<std::size_t>(outer.height));
    for (int y = 0; y < outer.height; ++y) {
        const std::size_t start = static_cast<std::size_t>(place.y - border + y) * TexturePacker::pageSize +
                                  static_cast<std::size_t>(place.x - border);
        std::memcpy(pixels.data() + static_cast<std::size_t>(y) * row, page.data() + start * bytesPerPixel, row);
    }
    return pixels;
}

}  // namespace

std::optional<Skyline::Position> Skyline::add(PixelSize size) {
    std::optional<Position> best;
    std::size_t bestStep = 0;
    for (std::size_t first = 0; first < steps_.size(); ++first) {
        const int x = steps_[first].x;
        if (x + size.width > side_) {
            break;
        }
        int y = 0;
        for (std::size_t i = first; i < steps_.size() && steps_[i].x < x + size.width; ++i) {
            y = std::max(y, steps_[i].y);
        }
        if (y + size.height <= side_ && (!best || y < best->y)) {
            best = Position{x, y};
            bestStep = first;
        }
    }
    if (!best) {
        return best;
    }
    const int end = best->x + size.width;
    auto next = steps_.insert(steps_.begin() + static_cast<std::ptrdiff_t>(bestStep),
                              {best->x, best->y + size.height, size.width}) + 1;
    while (next != steps_.end() && next->x < end) {
        const int covered = std::min(end - next->x, next->width);
        if (covered == next->width) {
            next = steps_.erase(next);
        } else {
            next->x += covered;
            next->width -= covered;
        }
    }
    return best;
}

PackedImage::~PackedImage() {
    if (packer_) {
        packer_->remove(*this);
    }
}

Result<void> PackedImage::replace(const Image& premultiplied) {
    MUTT_ASSERT(premultiplied.size == size_);
    return packer_->gpu_.updateTexture(place_.texture, place_.x - border, place_.y - border, withBorder(size_),
                                       pixelsWithBorder(premultiplied));
}

Result<TexturePacker::Page> TexturePacker::createPage(Filter filter) {
    MUTT_TRY_ASSIGN(const TextureId texture, gpu_.createTexture({.size = {pageSize, pageSize}}));
    return Page{.texture = texture, .filter = filter};
}

Result<std::shared_ptr<PackedImage>> TexturePacker::add(const Image& premultiplied, Filter filter) {
    MUTT_ASSERT(fits(premultiplied.size));
    const PixelSize outer = withBorder(premultiplied.size);
    Page* page = nullptr;
    std::optional<Skyline::Position> position;
    for (Page& candidate : pages_) {
        if (candidate.filter == filter && (position = candidate.free.add(outer))) {
            page = &candidate;
            break;
        }
    }
    if (!page) {
        MUTT_TRY_ASSIGN(Page created, createPage(filter));
        page = &pages_.emplace_back(std::move(created));
        position = page->free.add(outer);
    }
    std::shared_ptr<PackedImage> image(new PackedImage());
    image->place_ = {page->texture, {pageSize, pageSize}, position->x + border, position->y + border};
    image->size_ = premultiplied.size;
    image->filter_ = filter;
    // From here on, the page is freed with its last image.
    page->images.push_back(image.get());
    image->packer_ = shared_from_this();
    MUTT_TRY(image->replace(premultiplied));
    return image;
}

void TexturePacker::remove(PackedImage& image) {
    const auto page = std::ranges::find(pages_, image.place_.texture, &Page::texture);
    MUTT_ASSERT(page != pages_.end());
    std::erase(page->images, &image);
    if (page->images.empty()) {
        gpu_.destroyTexture(page->texture);
        pages_.erase(page);
    }
}

Result<void> TexturePacker::combinePages() {
    MUTT_TRY(combinePages(Filter::Nearest));
    return combinePages(Filter::Linear);
}

Result<void> TexturePacker::combinePages(Filter filter) {
    const auto isSparse = [&](const Page& page) {
        std::int64_t used = 0;
        for (const PackedImage* image : page.images) {
            const PixelSize outer = withBorder(image->size_);
            used += std::int64_t{outer.width} * outer.height;
        }
        return page.filter == filter && used * 2 < std::int64_t{pageSize} * pageSize;
    };
    std::vector<TextureId> old;
    std::vector<PackedImage*> images;
    for (const Page& page : pages_) {
        if (isSparse(page)) {
            old.push_back(page.texture);
            images.insert(images.end(), page.images.begin(), page.images.end());
        }
    }
    if (old.size() < 2) {
        return {};
    }
    // Tall images first leaves the fewest gaps.
    std::ranges::stable_sort(images, std::greater(), [](const PackedImage* image) { return image->size_.height; });
    struct Move {
        std::size_t page;
        Skyline::Position to;
    };
    std::vector<Move> moves;
    std::vector<Page> pages;
    for (const PackedImage* image : images) {
        std::optional<Skyline::Position> to;
        std::size_t index = 0;
        while (index < pages.size() && !(to = pages[index].free.add(withBorder(image->size_)))) {
            ++index;
        }
        if (!to) {
            pages.push_back({.filter = filter});
            to = pages.back().free.add(withBorder(image->size_));
        }
        moves.push_back({index, *to});
    }
    if (pages.size() >= old.size()) {
        return {};
    }

    const auto copy = [&]() -> Result<void> {
        for (Page& page : pages) {
            MUTT_TRY_ASSIGN(page.texture, gpu_.createTexture({.size = {pageSize, pageSize}}));
        }
        // One page at a time, because each takes 16 MB.
        for (const TextureId texture : old) {
            MUTT_TRY_ASSIGN(const std::vector<std::byte> pixels, gpu_.readTexture(texture));
            for (std::size_t i = 0; i < images.size(); ++i) {
                if (images[i]->place_.texture == texture) {
                    MUTT_TRY(gpu_.updateTexture(pages[moves[i].page].texture, moves[i].to.x, moves[i].to.y,
                                                withBorder(images[i]->size_),
                                                cutOut(pixels, images[i]->place_, images[i]->size_)));
                }
            }
        }
        return {};
    };
    if (auto copied = copy(); !copied) {
        for (const Page& page : pages) {
            if (page.texture != TextureId::None) {
                gpu_.destroyTexture(page.texture);
            }
        }
        return copied;
    }
    for (std::size_t i = 0; i < images.size(); ++i) {
        Page& page = pages[moves[i].page];
        page.images.push_back(images[i]);
        images[i]->place_ = {page.texture, {pageSize, pageSize}, moves[i].to.x + border, moves[i].to.y + border};
    }
    for (const TextureId texture : old) {
        gpu_.destroyTexture(texture);
    }
    std::erase_if(pages_, [&](const Page& page) { return std::ranges::find(old, page.texture) != old.end(); });
    std::ranges::move(pages, std::back_inserter(pages_));
    return {};
}

}  // namespace mutt::dalmatian
