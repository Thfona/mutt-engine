#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

// Safe references to objects that may be destroyed. See docs/specs/basenji.md §2.

namespace mutt::basenji {

// Generation 0 is never issued, so a default handle is always invalid.
template <class T>
struct Handle {
    std::uint32_t index = 0;
    std::uint32_t generation = 0;

    // Whether the handle was ever set. The object may still be gone.
    explicit operator bool() const { return generation != 0; }
    friend bool operator==(Handle, Handle) = default;
};

// Stores values of type Value and hands out Handle<Tag>. The tag differs from the value when the map stores
// something that owns the object, such as a unique_ptr.
template <class Value, class Tag = Value, std::uint32_t MaxGeneration = std::numeric_limits<std::uint32_t>::max()>
class SlotMap {
public:
    using HandleType = Handle<Tag>;

    HandleType insert(Value value) {
        std::uint32_t index = 0;
        if (free_.empty()) {
            index = static_cast<std::uint32_t>(slots_.size());
            slots_.emplace_back();
        } else {
            index = free_.back();
            free_.pop_back();
        }
        slots_[index].value.emplace(std::move(value));
        ++size_;
        return {index, slots_[index].generation};
    }

    // Returns nullptr if the object is gone. The pointer is temporary and must not be stored across frames.
    Value* get(HandleType handle) {
        Slot* slot = find(handle);
        return slot ? &*slot->value : nullptr;
    }
    const Value* get(HandleType handle) const { return const_cast<SlotMap*>(this)->get(handle); }

    bool erase(HandleType handle) { return take(handle).has_value(); }

    // Removes a value and returns it, so that its destructor runs after the slot is free.
    std::optional<Value> take(HandleType handle) {
        Slot* slot = find(handle);
        if (!slot) {
            return std::nullopt;
        }
        std::optional<Value> value = std::move(slot->value);
        slot->value.reset();
        --size_;
        // A slot at its last generation is retired, so that a handle can never refer to a newer object.
        if (slot->generation < MaxGeneration) {
            ++slot->generation;
            free_.push_back(handle.index);
        }
        return value;
    }

    std::size_t size() const { return size_; }
    std::size_t slotCount() const { return slots_.size(); }

    template <class Function>
    void forEach(Function&& function) {
        for (std::size_t i = 0; i < slots_.size(); ++i) {
            if (slots_[i].value) {
                function(HandleType{static_cast<std::uint32_t>(i), slots_[i].generation}, *slots_[i].value);
            }
        }
    }

    template <class Function>
    void forEach(Function&& function) const {
        for (std::size_t i = 0; i < slots_.size(); ++i) {
            if (slots_[i].value) {
                function(HandleType{static_cast<std::uint32_t>(i), slots_[i].generation}, *slots_[i].value);
            }
        }
    }

private:
    struct Slot {
        std::uint32_t generation = 1;
        std::optional<Value> value;
    };

    Slot* find(HandleType handle) {
        if (handle.generation == 0 || handle.index >= slots_.size()) {
            return nullptr;
        }
        Slot& slot = slots_[handle.index];
        return slot.generation == handle.generation && slot.value ? &slot : nullptr;
    }

    std::vector<Slot> slots_;
    std::vector<std::uint32_t> free_;
    std::size_t size_ = 0;
};

}  // namespace mutt::basenji

template <class T>
struct std::hash<mutt::basenji::Handle<T>> {
    std::size_t operator()(mutt::basenji::Handle<T> handle) const noexcept {
        return std::hash<std::uint64_t>{}((std::uint64_t{handle.generation} << 32) | handle.index);
    }
};

namespace mutt {
using namespace basenji;
}
