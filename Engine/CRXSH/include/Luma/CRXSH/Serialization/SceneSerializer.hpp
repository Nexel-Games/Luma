#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Result.hpp>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <string>
#include <string_view>

namespace Luma::CRXSH::Serialization {

class LUMA_API SceneSerializer {
public:
    static std::string serializeToJSON(const PhysicsWorld& world);
    static ResultStatus deserializeFromJSON(PhysicsWorld& targetWorld, std::string_view jsonStr);

    static bool saveToFile(const PhysicsWorld& world, const std::string& filepath);
    static ResultStatus loadFromFile(PhysicsWorld& targetWorld, const std::string& filepath);
};

} // namespace Luma::CRXSH::Serialization
