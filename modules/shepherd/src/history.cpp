#include "mutt/shepherd/history.h"

#include "mutt/basenji/assert.h"

namespace mutt::shepherd {
namespace {

std::size_t sizeOf(const collie::Object& object);

std::size_t sizeOf(const collie::Value& value) {
    std::size_t size = sizeof(collie::Value);
    if (const auto* text = value.asString()) {
        size += text->size();
    } else if (const auto* list = value.asArray()) {
        for (const collie::Value& item : *list) {
            size += sizeOf(item);
        }
    } else if (const auto* object = value.asObject()) {
        size += sizeOf(*object);
    }
    return size;
}

std::size_t sizeOf(const collie::Object& object) {
    std::size_t size = 0;
    for (const auto& [name, value] : object) {
        size += sizeof(std::string) + name.size() + sizeOf(value);
    }
    return size;
}

}  // namespace

std::size_t Command::size() const {
    std::size_t size = sizeof(Command) + name.size();
    for (const ObjectPatch& patch : objects) {
        size += sizeof(ObjectPatch) + (patch.before ? sizeOf(patch.before->data) : 0) +
                (patch.after ? sizeOf(patch.after->data) : 0);
    }
    for (const TilePatch& patch : tiles) {
        size += sizeof(TilePatch) + (patch.before.size() + patch.after.size()) * sizeof(dachshund::CellTile);
    }
    for (const FileMove& move : moves) {
        size += sizeof(FileMove) + move.from.size() + move.to.size();
    }
    for (const TextPatch& text : texts) {
        size += sizeof(TextPatch) + text.path.size() + text.before.size() + text.after.size();
    }
    return size;
}

std::uint64_t History::current(int page) const {
    for (std::size_t i = position_; i > 0; --i) {
        if (entries_[i - 1].changesScene && entries_[i - 1].command.page == page) {
            return entries_[i - 1].serial;
        }
    }
    const auto base = base_.find(page);
    return base != base_.end() ? base->second : start_;
}

bool History::isChanged(int page) const {
    const auto saved = saved_.find(page);
    return (saved != saved_.end() ? saved->second : start_) != current(page);
}

void History::forget(int page) {
    for (std::size_t i = entries_.size(); i-- > 0;) {
        if (entries_[i].command.page == page) {
            position_ -= i < position_ ? 1 : 0;
            drop(i);
        }
    }
    base_[page] = saved_[page] = ++lastSerial_;
}

void History::drop(std::size_t index) {
    bytes_ -= entries_[index].size;
    entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(index));
}

void History::dropUndo() {
    MUTT_ASSERT_MSG(position_ > 0, "there is nothing to undo");
    drop(--position_);
}

void History::dropRedo() {
    MUTT_ASSERT_MSG(position_ < entries_.size(), "there is nothing to redo");
    drop(position_);
}

void History::add(Command command) {
    while (entries_.size() > position_) {
        bytes_ -= entries_.back().size;
        entries_.pop_back();
    }
    const std::size_t size = command.size();
    const bool changesScene = command.changesScene();
    entries_.push_back({std::move(command), size, ++lastSerial_, changesScene});
    bytes_ += size;
    ++position_;
    while (entries_.size() > 1 && (entries_.size() > limits_.commands || bytes_ > limits_.bytes)) {
        if (entries_.front().changesScene) {
            base_[entries_.front().command.page] = entries_.front().serial;
        }
        bytes_ -= entries_.front().size;
        entries_.pop_front();
        --position_;
    }
}

void History::stepBack() {
    MUTT_ASSERT_MSG(position_ > 0, "there is nothing to undo");
    --position_;
}

void History::stepForward() {
    MUTT_ASSERT_MSG(position_ < entries_.size(), "there is nothing to redo");
    ++position_;
}

void History::clear() {
    entries_.clear();
    position_ = 0;
    bytes_ = 0;
    base_.clear();
    saved_.clear();
    start_ = ++lastSerial_;
}

}  // namespace mutt::shepherd
