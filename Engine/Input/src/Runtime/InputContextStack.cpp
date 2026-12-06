#include "Luma/Input/Runtime/InputContextStack.h"

#include <algorithm>

#include "Luma/Input/Runtime/InputInstance.h"

namespace Luma::Input {

void InputContextStack::Push(InputContext context) {
    m_stack.push_back(std::move(context));
}

bool InputContextStack::Pop() {
    if (m_stack.empty()) return false;
    m_stack.pop_back();
    return true;
}

void InputContextStack::Replace(InputContext context) {
    if (m_stack.empty()) m_stack.push_back(std::move(context));
    else m_stack.back() = std::move(context);
}

void InputContextStack::Clear() { m_stack.clear(); }

const InputContext* InputContextStack::Top() const {
    return m_stack.empty() ? nullptr : &m_stack.back();
}

std::vector<std::string> InputContextStack::EffectiveMaps() const {
    std::vector<std::string> maps;
    auto addUnique = [&](const std::string& m) {
        if (std::find(maps.begin(), maps.end(), m) == maps.end()) maps.push_back(m);
    };
    // Top (back) downwards; stop after including the first exclusive context.
    for (auto it = m_stack.rbegin(); it != m_stack.rend(); ++it) {
        for (const std::string& m : it->maps) addUnique(m);
        if (it->exclusive) break;
    }
    return maps;
}

void InputContextStack::Apply(InputInstance& instance) const {
    instance.DisableAllMaps();
    for (const std::string& m : EffectiveMaps()) instance.EnableMap(m);
}

}  // namespace Luma::Input
