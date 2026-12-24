#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "mutt/basenji/string_id.h"
#include "mutt/collie/registry.h"
#include "mutt/corgi/component.h"

// Typed events. See docs/specs/corgi.md §4.

namespace mutt::corgi {

// An event registered in C++, or one defined by a script.
struct EventType {
    StringId name;
    const collie::TypeInfo* info = nullptr;  // nullptr for events defined by scripts
    std::vector<std::string> fields;
};

namespace detail {

struct Subscriber {
    Handle<Component> owner;
    std::uint64_t serial = 0;
    bool cancelled = false;
    // Exactly one of these is set.
    std::function<void(const void*)> typed;
    std::function<void(const collie::VarStruct&)> dynamic;
};

}  // namespace detail

// Ends together with the subscribing component. Keeping this object is only needed to cancel earlier.
class Subscription {
public:
    Subscription() = default;
    void cancel() {
        if (const auto subscriber = subscriber_.lock()) {
            subscriber->cancelled = true;
        }
    }

private:
    friend class EventChannel;
    explicit Subscription(std::weak_ptr<detail::Subscriber> subscriber) : subscriber_(std::move(subscriber)) {}
    std::weak_ptr<detail::Subscriber> subscriber_;
};

class EventDispatcher;

// There is one channel per world and one per GameObject.
class EventChannel {
public:
    // The handler is a member function of the owner.
    template <class Event, class Owner>
    Subscription subscribe(Owner& owner, void (Owner::*handler)(const Event&)) {
        return addTyped(owner, typeid(Event),
                        [&owner, handler](const void* event) { (owner.*handler)(*static_cast<const Event*>(event)); });
    }
    template <class Event>
    Subscription subscribe(Component& owner, std::function<void(const Event&)> handler) {
        return addTyped(owner, typeid(Event), [handler = std::move(handler)](const void* event) {
            handler(*static_cast<const Event*>(event));
        });
    }
    // For scripts, which know events by name.
    Result<Subscription> subscribe(Component& owner, std::string_view event,
                                   std::function<void(const collie::VarStruct&)> handler);

    // Outside a dispatch, delivers the event before returning. During one, adds it to a queue.
    template <class Event>
    void emit(Event event) {
        if (!emitNow(typeid(Event), &event)) {
            emitLater(typeid(Event), std::make_shared<const Event>(std::move(event)));
        }
    }
    Result<void> emit(std::string_view event, collie::VarStruct fields);

private:
    friend class EventDispatcher;
    friend class GameObject;
    friend class World;

    struct List {
        std::vector<std::shared_ptr<detail::Subscriber>> subscribers;
        std::size_t pruneAt = 16;
    };

    EventChannel(World& world, Handle<GameObject> object) : world_(world), object_(object) {}
    void cancelAll(Handle<Component> owner);
    Subscription addTyped(Component& owner, std::type_index event, std::function<void(const void*)> handler);
    Subscription add(const EventType& type, std::shared_ptr<detail::Subscriber> subscriber);
    // Returns false during a dispatch. The event then has to live longer.
    bool emitNow(std::type_index event, const void* object);
    void emitLater(std::type_index event, std::shared_ptr<const void> object);

    World& world_;
    Handle<GameObject> object_;  // empty for the world channel
    std::unordered_map<const EventType*, List> lists_;
};

// Delivers the events of every channel in one world, so that emission order holds between channels.
class EventDispatcher {
public:
    explicit EventDispatcher(World& world) : world_(world) {}

    // Defining an event again with the same fields does nothing. Different fields are an error.
    Result<void> define(std::string_view name, std::vector<std::string> fields);
    // Changes the fields of an event that a script defined, after the script was changed.
    void redefine(std::string_view name, std::vector<std::string> fields);
    const EventType* find(std::string_view name);
    const EventType* find(std::type_index type);

    // An event caused by another is one level deeper. Beyond the limit it is dropped, with an error.
    void setDepthLimit(int limit) { depthLimit_ = limit; }

private:
    friend class EventChannel;

    struct Emission {
        Handle<GameObject> channel;  // empty for the world channel
        const EventType* type = nullptr;
        std::shared_ptr<const void> object;
        std::shared_ptr<const collie::VarStruct> fields;  // made when first needed
        int depth = 0;
    };

    void emit(Emission emission);
    void deliver(Emission& emission);

    World& world_;
    std::unordered_map<StringId, std::unique_ptr<EventType>> types_;
    std::deque<Emission> queue_;
    std::uint64_t nextSerial_ = 1;
    int depthLimit_ = 32;
    int currentDepth_ = 0;
    bool dispatching_ = false;
};

}  // namespace mutt::corgi
