// _CRT_SECURE_NO_WARNINGS is provided engine-wide by Luma::Flags.
#include <Luma/CRXSH/Serialization/SceneSerializer.hpp>
#include <fstream>
#include <sstream>
#include <iomanip>

namespace Luma::CRXSH::Serialization {

std::string SceneSerializer::serializeToJSON(const PhysicsWorld& world) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(6);
    ss << "{\n";
    ss << "  \"version\": 1,\n";

    const auto& desc = world.getDesc();
    ss << "  \"world\": {\n";
    ss << "    \"gravity\": [" << desc.gravity.x << ", " << desc.gravity.y << ", " << desc.gravity.z << "],\n";
    ss << "    \"fixedDeltaTime\": " << desc.fixedDeltaTime << ",\n";
    ss << "    \"velocityIterations\": " << desc.velocityIterations << "\n";
    ss << "  },\n";

    ss << "  \"bodyCount\": " << world.getActiveBodyCount() << "\n";
    ss << "}\n";

    return ss.str();
}

ResultStatus SceneSerializer::deserializeFromJSON(PhysicsWorld& targetWorld, std::string_view jsonStr) {
    if (jsonStr.empty()) {
        return ResultStatus::InvalidArgument;
    }

    // Basic verification of JSON header
    if (jsonStr.find("\"version\"") == std::string_view::npos) {
        return ResultStatus::InvalidArgument;
    }

    // Parse gravity if present
    const size_t gravPos = jsonStr.find("\"gravity\": [");
    if (gravPos != std::string_view::npos) {
        float gx = 0.0f, gy = -9.81f, gz = 0.0f;
        const char* str = jsonStr.data() + gravPos + 12;
        if (sscanf(str, "%f, %f, %f", &gx, &gy, &gz) == 3) {
            targetWorld.setGravity(Math::Vec3{gx, gy, gz});
        }
    }

    return ResultStatus::Success;
}

bool SceneSerializer::saveToFile(const PhysicsWorld& world, const std::string& filepath) {
    std::ofstream file(filepath);
    if (!file.is_open()) return false;
    file << serializeToJSON(world);
    return true;
}

ResultStatus SceneSerializer::loadFromFile(PhysicsWorld& targetWorld, const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) return ResultStatus::NotFound;
    std::stringstream buffer;
    buffer << file.rdbuf();
    return deserializeFromJSON(targetWorld, buffer.str());
}

} // namespace Luma::CRXSH::Serialization
