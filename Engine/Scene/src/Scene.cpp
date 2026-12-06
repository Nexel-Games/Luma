#include "Luma/Scene/Scene.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <string>
#include <string_view>

namespace Luma {

namespace {
// True when `s` is non-empty and every character is a decimal digit.
bool IsAllDigits(std::string_view s) {
    return !s.empty() &&
           std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}
}  // namespace

Entity Scene::CreateEntity(const std::string& name) {
    Entity e = m_registry.create();
    m_registry.emplace<NameComponent>(e, name);
    m_registry.emplace<TransformComponent>(e);
    return e;
}

void Scene::DestroyEntity(Entity entity) {
    if (m_registry.valid(entity)) m_registry.destroy(entity);
}

Entity Scene::DuplicateEntity(Entity source) {
    if (!m_registry.valid(source)) return kNullEntity;
    Entity copy = m_registry.create();
    for (auto [id, pool] : m_registry.storage()) {
        if (pool.contains(source) && !pool.contains(copy)) {
            pool.push(copy, pool.value(source));
        }
    }
    return copy;
}

std::string Scene::UniqueEntityName(const std::string& base) const {
    auto view = m_registry.view<const NameComponent>();
    auto taken = [&view](const std::string& name) {
        for (Entity e : view) {
            if (view.get<const NameComponent>(e).name == name) return true;
        }
        return false;
    };
    if (!taken(base)) return base;

    // Find the duplication *family* by stripping a terminal " <digits>" suffix,
    // so duplicating "Cube 1" continues the "Cube" family (-> "Cube 2") instead
    // of chaining ("Cube 1 1 1 ..."). A trailing number that is part of the name
    // with no separating space (e.g. "Vehicle2026", "Character LOD0") is kept.
    std::string family = base;
    if (const auto sp = base.find_last_of(' ');
        sp != std::string::npos && IsAllDigits(std::string_view(base).substr(sp + 1))) {
        family = base.substr(0, sp);
    }
    if (family.empty()) family = base;

    // Allocate one greater than the highest existing "family N" (gaps are left
    // as-is, per the sequential-allocation policy: Cube, Cube 1, Cube 3 -> Cube 4).
    long long highest = 0;
    for (Entity e : view) {
        const std::string& name = view.get<const NameComponent>(e).name;
        if (name.size() <= family.size() + 1) continue;
        if (name.compare(0, family.size(), family) != 0 || name[family.size()] != ' ') continue;
        const std::string_view tail = std::string_view(name).substr(family.size() + 1);
        if (!IsAllDigits(tail)) continue;
        long long value = 0;
        auto [ptr, ec] = std::from_chars(tail.data(), tail.data() + tail.size(), value);
        if (ec == std::errc{}) highest = std::max(highest, value);
    }
    long long n = highest + 1;
    while (taken(family + " " + std::to_string(n))) ++n;  // guard against collisions
    return family + " " + std::to_string(n);
}

}  // namespace Luma
