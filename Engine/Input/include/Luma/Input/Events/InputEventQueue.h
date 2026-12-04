#pragma once

#include <vector>

#include "Luma/Input/Events/InputEvent.h"

// Bounded, timestamped input event queue (spec §28). A fixed-capacity ring
// buffer: pushes never allocate after construction and never grow unbounded.
// On overflow the queue drops the oldest event and increments a diagnostic
// counter (spec §28: "bounded buffers with explicit overflow diagnostics" and
// §55 queue statistics) rather than silently losing a release and leaving an
// action stuck — the OverflowCount surfaces the condition to the debugger.
//
// Single-producer / single-consumer by contract: the platform bridge pushes;
// the runtime update drains. Thread ownership is enforced by the caller
// (spec §59), not by locking, to keep the hot path allocation- and lock-free.

namespace Luma::Input {

class InputEventQueue {
public:
    static constexpr usize kDefaultCapacity = 1024;

    explicit InputEventQueue(usize capacity = kDefaultCapacity);

    // Appends an event, assigning it the next sequence number. Returns false if
    // the queue was full and the oldest event had to be dropped to make room.
    bool Push(InputEvent event);

    // Removes and returns the oldest event; false when empty.
    bool Pop(InputEvent& out);

    // Copies all pending events in order without consuming them (debugger view).
    std::vector<InputEvent> Peek() const;

    void Clear() noexcept;

    bool Empty() const noexcept { return m_size == 0; }
    usize Size() const noexcept { return m_size; }
    usize Capacity() const noexcept { return m_capacity; }

    // Diagnostics (spec §28, §55).
    u64 TotalPushed() const noexcept { return m_totalPushed; }
    u64 OverflowCount() const noexcept { return m_overflow; }
    // High-water mark of simultaneous pending events.
    usize PeakSize() const noexcept { return m_peak; }

private:
    std::vector<InputEvent> m_buffer;
    usize m_capacity;
    usize m_head = 0;  // index of oldest element
    usize m_size = 0;
    u64 m_sequence = 0;
    u64 m_totalPushed = 0;
    u64 m_overflow = 0;
    usize m_peak = 0;
};

}  // namespace Luma::Input
