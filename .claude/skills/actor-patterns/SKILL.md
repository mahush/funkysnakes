---
name: actor-patterns
description: "Actor model of the classic snake, built on the funkyactors library: topics, publishers, subscriptions, actor creation with strands and pull-based message processing. Load before writing, changing or reviewing actors or messages in include/snake and src/."
---

# Actor Patterns

The classic snake runs as typed actors on the funkyactors library (standalone Asio).

## Actor-Based Message Passing System

This project implements a **typed actor model** using standalone Asio for thread-safe, message-based concurrency. The core architecture consists of:

1. **Topic-Based Pub/Sub**
   - Topics are typed message channels (`Topic<TMessage>`)
   - Publishers send messages via `Publisher<TMessage>::publish()`
   - Actors subscribe with `Subscription<TMessage>` and pull messages via `tryTakeMessage()`
   - Thread-safe: multiple actors can publish/subscribe concurrently
   - Uses weak_ptr for automatic cleanup of dead subscribers

2. **Actor Base Class**
   - CRTP-based `Actor<Derived>` provides factory pattern and subscription lifecycle
   - Each actor has an Asio strand for serialized execution (no explicit locking needed)
   - Factory method: `Actor<T>::create(io, ...)` ensures proper shared_ptr initialization
   - Subscriptions are deferred until after construction (enables `shared_from_this()`)
   - Helper methods: `create_sub()` and `create_pub()` for subscription/publisher creation

3. **Message Processing Flow**
   - Topics notify actors via `asio::post(strand, processInputs())`
   - Actors implement `processInputs()` to pull and process queued messages
   - Only notifies when queue transitions from empty→non-empty (avoids spam)
   - Pull-based model: actors control when to process messages

## Implementation Notes

### Actor Creation
Always use the factory pattern for actors:
```cpp
// CORRECT
auto actor = MyActor::create(io, topic1, topic2);

// WRONG - constructor is protected
auto actor = std::make_shared<MyActor>(io, topic1, topic2);
```

### Message Processing Pattern
Actors process messages by pulling from subscriptions:
```cpp
void MyActor::processInputs() {
  while (auto msg = my_sub_->tryTakeMessage()) {
    handleMessage(*msg);
  }
}
```

### Topic Lifecycle
- Topics should be created first and shared among actors
- Use `TopicPtr<Msg>` (shared_ptr) to pass topics around
- Topics are thread-safe - safe to publish from any thread

### Subscription vs Publisher
- **Subscription**: Owned by actor (value or shared_ptr), used to pull messages
- **Publisher**: Lightweight wrapper, used to send messages to topic
- Create with `create_sub()` and `create_pub()` helpers in Actor base class
