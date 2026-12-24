#include "mutt/corgi/events.h"

#include <algorithm>
#include <format>

#include "mutt/beagle/log.h"
#include "mutt/corgi/game_object.h"
#include "mutt/corgi/world.h"

namespace mutt::corgi {

Result<Subscription> EventChannel::subscribe(Component& owner, std::string_view event,
                                             std::function<void(const collie::VarStruct&)> handler) {
    const EventType* type = world_.eventDispatcher().find(event);
    if (!type) {
        return Error(ErrorCode::NotFound, std::format("there is no event called \"{}\"", event));
    }
    auto subscriber = std::make_shared<detail::Subscriber>();
    subscriber->owner = owner.handle();
    subscriber->dynamic = std::move(handler);
    return add(*type, std::move(subscriber));
}

Subscription EventChannel::addTyped(Component& owner, std::type_index event, std::function<void(const void*)> handler) {
    const EventType* type = world_.eventDispatcher().find(event);
    MUTT_ASSERT_MSG(type, "the event type is not registered");
    auto subscriber = std::make_shared<detail::Subscriber>();
    subscriber->owner = owner.handle();
    subscriber->typed = std::move(handler);
    return add(*type, std::move(subscriber));
}

Subscription EventChannel::add(const EventType& type, std::shared_ptr<detail::Subscriber> subscriber) {
    MUTT_ASSERT_MAIN_THREAD();
    EventDispatcher& dispatcher = world_.eventDispatcher();
    subscriber->serial = dispatcher.nextSerial_++;
    List& list = lists_[&type];
    // Subscribers whose component is gone are removed now and then, so that a channel that is never used does not grow.
    // The list must not change while it is being delivered to.
    if (list.subscribers.size() >= list.pruneAt && !dispatcher.dispatching_) {
        std::erase_if(list.subscribers, [&](const auto& s) { return s->cancelled || !world_.find(s->owner); });
        list.pruneAt = std::max<std::size_t>(16, list.subscribers.size() * 2);
    }
    list.subscribers.push_back(subscriber);
    return Subscription(subscriber);
}

void EventChannel::cancelAll(Handle<Component> owner) {
    for (auto& [type, list] : lists_) {
        for (const auto& subscriber : list.subscribers) {
            subscriber->cancelled = subscriber->cancelled || subscriber->owner == owner;
        }
    }
}

bool EventChannel::emitNow(std::type_index event, const void* object) {
    if (world_.eventDispatcher().dispatching_) {
        return false;
    }
    // Owns nothing, because everyone is done with the event when this returns.
    emitLater(event, std::shared_ptr<const void>(std::shared_ptr<const void>(), object));
    return true;
}

void EventChannel::emitLater(std::type_index event, std::shared_ptr<const void> object) {
    EventDispatcher& dispatcher = world_.eventDispatcher();
    const EventType* type = dispatcher.find(event);
    MUTT_ASSERT_MSG(type, "the event type is not registered");
    dispatcher.emit({object_, type, std::move(object), nullptr, 0});
}

Result<void> EventChannel::emit(std::string_view event, collie::VarStruct fields) {
    EventDispatcher& dispatcher = world_.eventDispatcher();
    const EventType* type = dispatcher.find(event);
    if (!type) {
        return Error(ErrorCode::NotFound, std::format("there is no event called \"{}\"", event));
    }
    if (type->info) {
        const std::shared_ptr<void> object = type->info->construct();
        MUTT_TRY(collie::structFromVar(*type->info, object.get(), std::move(fields)));
        dispatcher.emit({object_, type, object, nullptr, 0});
        return {};
    }
    for (const auto& [name, value] : fields.fields) {
        if (std::ranges::find(type->fields, name) == type->fields.end()) {
            return Error(ErrorCode::InvalidArgument, std::format("the event {} has no field \"{}\"", event, name));
        }
    }
    dispatcher.emit({object_, type, nullptr, std::make_shared<const collie::VarStruct>(std::move(fields)), 0});
    return {};
}

Result<void> EventDispatcher::define(std::string_view name, std::vector<std::string> fields) {
    if (name.empty()) {
        return Error(ErrorCode::InvalidArgument, "an event needs a name");
    }
    if (const EventType* existing = find(name)) {
        if (!existing->info && existing->fields == fields) {
            return {};
        }
        return Error(ErrorCode::AlreadyExists,
                     std::format("the event {} is already defined{}", name,
                                 existing->info ? " by the engine" : " with other fields"));
    }
    const StringId id(name);
    types_.emplace(id, std::make_unique<EventType>(EventType{id, nullptr, std::move(fields)}));
    return {};
}

void EventDispatcher::redefine(std::string_view name, std::vector<std::string> fields) {
    const auto it = types_.find(StringId(name));
    MUTT_ASSERT_MSG(it != types_.end() && !it->second->info, "only events of scripts can change");
    it->second->fields = std::move(fields);
}

const EventType* EventDispatcher::find(std::string_view name) {
    const StringId id(name);
    if (const auto it = types_.find(id); it != types_.end()) {
        return it->second.get();
    }
    const collie::TypeInfo* info = world_.registry().findEvent(name);
    if (!info) {
        return nullptr;
    }
    auto type = std::make_unique<EventType>(EventType{id, info, {}});
    return types_.emplace(id, std::move(type)).first->second.get();
}

const EventType* EventDispatcher::find(std::type_index type) {
    const collie::TypeInfo* info = world_.registry().find(type);
    return info ? find(info->name) : nullptr;
}

void EventDispatcher::emit(Emission emission) {
    MUTT_ASSERT_MAIN_THREAD();
    if (dispatching_) {
        emission.depth = currentDepth_ + 1;
        if (emission.depth > depthLimit_) {
            MUTT_LOG_ERROR("corgi", "the event {} was dropped, because {} events in a row were caused by one another",
                           emission.type->name.text(), depthLimit_);
            return;
        }
        queue_.push_back(std::move(emission));
        return;
    }
    struct Scope {
        EventDispatcher& dispatcher;
        explicit Scope(EventDispatcher& d) : dispatcher(d) { d.dispatching_ = true; }
        ~Scope() {
            dispatcher.dispatching_ = false;
            dispatcher.currentDepth_ = 0;
        }
    } scope(*this);
    deliver(emission);
    while (!queue_.empty()) {
        Emission next = std::move(queue_.front());
        queue_.pop_front();
        currentDepth_ = next.depth;
        deliver(next);
    }
}

void EventDispatcher::deliver(Emission& emission) {
    EventChannel* channel = &world_.events();
    if (emission.channel) {
        GameObject* object = world_.find(emission.channel);
        if (!object) {
            return;
        }
        channel = &object->events();
    }
    const auto it = channel->lists_.find(emission.type);
    if (it == channel->lists_.end()) {
        return;
    }
    // Subscribers added from here on first receive the next event. Handlers can add subscribers, which can move the
    // vector, so it is accessed by index and each subscriber is kept alive while it runs.
    auto& subscribers = it->second.subscribers;
    const std::uint64_t limit = nextSerial_;
    bool stale = false;
    for (std::size_t i = 0; i < subscribers.size(); ++i) {
        const std::shared_ptr<detail::Subscriber> subscriber = subscribers[i];
        const Component* owner = world_.find(subscriber->owner);
        if (!owner || subscriber->cancelled) {
            stale = true;
            continue;
        }
        if (subscriber->serial >= limit || !owner->isActive()) {
            continue;
        }
        if (subscriber->typed) {
            subscriber->typed(emission.object.get());
            continue;
        }
        if (!emission.fields) {
            emission.fields = std::make_shared<const collie::VarStruct>(
                collie::structToVar(*emission.type->info, emission.object.get()));
        }
        subscriber->dynamic(*emission.fields);
    }
    if (stale) {
        std::erase_if(subscribers, [&](const auto& s) { return s->cancelled || !world_.find(s->owner); });
    }
}

}  // namespace mutt::corgi
