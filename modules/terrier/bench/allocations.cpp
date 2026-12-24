#include "allocations.h"

#include <SDL3/SDL_stdinc.h>
#include <box2d/base.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <new>

#ifdef _WIN32
#include <malloc.h>
#endif

namespace {

std::atomic<std::uint64_t> count = 0;

void noteAllocation() { count.fetch_add(1, std::memory_order_relaxed); }

void* allocateAligned(std::size_t size, std::size_t alignment) {
    noteAllocation();
#ifdef _WIN32
    return _aligned_malloc(std::max<std::size_t>(size, 1), alignment);
#else
    // The size must be a multiple of the alignment.
    return std::aligned_alloc(alignment, (std::max<std::size_t>(size, 1) + alignment - 1) / alignment * alignment);
#endif
}

void freeAligned(void* memory) {
#ifdef _WIN32
    _aligned_free(memory);
#else
    std::free(memory);
#endif
}

SDL_malloc_func sdlMalloc = nullptr;
SDL_calloc_func sdlCalloc = nullptr;
SDL_realloc_func sdlRealloc = nullptr;
SDL_free_func sdlFree = nullptr;

}  // namespace

// The other forms of new and delete call these.
void* operator new(std::size_t size) {
    noteAllocation();
    if (void* memory = std::malloc(std::max<std::size_t>(size, 1))) {
        return memory;
    }
    throw std::bad_alloc();
}
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }
void* operator new(std::size_t size, std::align_val_t alignment) {
    if (void* memory = allocateAligned(size, static_cast<std::size_t>(alignment))) {
        return memory;
    }
    throw std::bad_alloc();
}
void operator delete(void* memory, std::align_val_t) noexcept { freeAligned(memory); }
void operator delete(void* memory, std::size_t, std::align_val_t) noexcept { freeAligned(memory); }

namespace mutt::bench {

bool watchAllocations() {
    b2SetAllocator([](std::size_t size, int alignment) { return allocateAligned(size, static_cast<std::size_t>(alignment)); },
                   [](void* memory, std::size_t) { freeAligned(memory); });
    SDL_GetOriginalMemoryFunctions(&sdlMalloc, &sdlCalloc, &sdlRealloc, &sdlFree);
    return SDL_SetMemoryFunctions(
        [](std::size_t size) {
            noteAllocation();
            return sdlMalloc(size);
        },
        [](std::size_t number, std::size_t size) {
            noteAllocation();
            return sdlCalloc(number, size);
        },
        [](void* memory, std::size_t size) {
            noteAllocation();
            return sdlRealloc(memory, size);
        },
        sdlFree);
}

std::uint64_t allocationCount() { return count.load(std::memory_order_relaxed); }

}  // namespace mutt::bench
