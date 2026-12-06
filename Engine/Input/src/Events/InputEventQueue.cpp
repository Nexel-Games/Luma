#include "Luma/Input/Events/InputEventQueue.h"

#include "Luma/Input/Events/InputEvent.h"

namespace Luma::Input {

const char* ToString(InputEventType type) noexcept {
    switch (type) {
        case InputEventType::ButtonPressed: return "ButtonPressed";
        case InputEventType::ButtonReleased: return "ButtonReleased";
        case InputEventType::AxisChanged: return "AxisChanged";
        case InputEventType::PointerMoved: return "PointerMoved";
        case InputEventType::PointerDelta: return "PointerDelta";
        case InputEventType::Scroll: return "Scroll";
        case InputEventType::DeviceConnected: return "DeviceConnected";
        case InputEventType::DeviceDisconnected: return "DeviceDisconnected";
        case InputEventType::FocusGained: return "FocusGained";
        case InputEventType::FocusLost: return "FocusLost";
        case InputEventType::Count: break;
    }
    return "Unknown";
}

InputEventQueue::InputEventQueue(usize capacity)
    : m_capacity(capacity == 0 ? 1 : capacity) {
    m_buffer.resize(m_capacity);
}

bool InputEventQueue::Push(InputEvent event) {
    event.sequence = m_sequence++;
    ++m_totalPushed;

    bool dropped = false;
    if (m_size == m_capacity) {
        // Full: drop the oldest to make room (bounded guarantee) and record it.
        m_head = (m_head + 1) % m_capacity;
        --m_size;
        ++m_overflow;
        dropped = true;
    }

    const usize tail = (m_head + m_size) % m_capacity;
    m_buffer[tail] = event;
    ++m_size;
    if (m_size > m_peak) m_peak = m_size;
    return !dropped;
}

bool InputEventQueue::Pop(InputEvent& out) {
    if (m_size == 0) return false;
    out = m_buffer[m_head];
    m_head = (m_head + 1) % m_capacity;
    --m_size;
    return true;
}

std::vector<InputEvent> InputEventQueue::Peek() const {
    std::vector<InputEvent> out;
    out.reserve(m_size);
    for (usize i = 0; i < m_size; ++i)
        out.push_back(m_buffer[(m_head + i) % m_capacity]);
    return out;
}

void InputEventQueue::Clear() noexcept {
    m_head = 0;
    m_size = 0;
}

}  // namespace Luma::Input
