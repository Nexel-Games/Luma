#include "Luma/LumeX/Assets/LumeXAssets.h"

namespace Luma::LumeX {

namespace {
SerialValue Vec2ToSerial(const Math::Vec2& v) {
    SerialValue a = SerialValue::MakeArray();
    a.PushBack(static_cast<f64>(v.x));
    a.PushBack(static_cast<f64>(v.y));
    return a;
}
SerialValue Vec3ToSerial(const Math::Vec3& v) {
    SerialValue a = SerialValue::MakeArray();
    a.PushBack(static_cast<f64>(v.x));
    a.PushBack(static_cast<f64>(v.y));
    a.PushBack(static_cast<f64>(v.z));
    return a;
}
SerialValue Vec4ToSerial(const Math::Vec4& v) {
    SerialValue a = SerialValue::MakeArray();
    a.PushBack(static_cast<f64>(v.x));
    a.PushBack(static_cast<f64>(v.y));
    a.PushBack(static_cast<f64>(v.z));
    a.PushBack(static_cast<f64>(v.w));
    return a;
}

Math::Vec2 SerialToVec2(const SerialValue& s, Math::Vec2 def) {
    if (!s.IsArray() || s.Size() < 2) return def;
    return {static_cast<f32>(s.At(0).AsFloat(def.x)), static_cast<f32>(s.At(1).AsFloat(def.y))};
}
Math::Vec3 SerialToVec3(const SerialValue& s, Math::Vec3 def) {
    if (!s.IsArray() || s.Size() < 3) return def;
    return {static_cast<f32>(s.At(0).AsFloat(def.x)),
            static_cast<f32>(s.At(1).AsFloat(def.y)),
            static_cast<f32>(s.At(2).AsFloat(def.z))};
}
Math::Vec4 SerialToVec4(const SerialValue& s, Math::Vec4 def) {
    if (!s.IsArray() || s.Size() < 4) return def;
    return {static_cast<f32>(s.At(0).AsFloat(def.x)),
            static_cast<f32>(s.At(1).AsFloat(def.y)),
            static_cast<f32>(s.At(2).AsFloat(def.z)),
            static_cast<f32>(s.At(3).AsFloat(def.w))};
}
const SerialValue& GetField(const SerialValue& obj, std::string_view key) {
    static const SerialValue kNull;
    if (const auto* v = obj.Find(key)) return *v;
    return kNull;
}
}  // namespace

SerialValue LumeXSystemAsset::Serialize() const {
    SerialValue root = SerialValue::MakeObject();
    root["version"] = static_cast<i64>(version);
    root["name"] = name;
    root["warmupTime"] = static_cast<f64>(warmupTime);
    root["fixedTimestep"] = static_cast<f64>(fixedTimestep);
    root["maxSubsteps"] = static_cast<i64>(maxSubsteps);
    root["deterministic"] = deterministic;
    root["randomSeed"] = static_cast<i64>(randomSeed);

    SerialValue ems = SerialValue::MakeArray();
    for (const auto& e : emitters) {
        SerialValue eo = SerialValue::MakeObject();
        eo["version"] = static_cast<i64>(e.version);
        eo["id"] = e.id;
        eo["name"] = e.name;
        eo["enabled"] = e.enabled;
        eo["simTarget"] = static_cast<i64>(e.simTarget);
        eo["simSpace"] = static_cast<i64>(e.simSpace);
        eo["maxParticles"] = static_cast<i64>(e.maxParticles);
        eo["duration"] = static_cast<f64>(e.duration);
        eo["looping"] = e.looping;
        eo["startDelay"] = static_cast<f64>(e.startDelay);
        eo["spawnRate"] = static_cast<f64>(e.spawnRate);
        eo["spawnProbability"] = static_cast<f64>(e.spawnProbability);
        eo["shape"] = static_cast<i64>(e.shape);
        eo["shapeExtents"] = Vec3ToSerial(e.shapeExtents);
        eo["shapeRadius"] = static_cast<f64>(e.shapeRadius);
        eo["coneAngleDeg"] = static_cast<f64>(e.coneAngleDeg);
        eo["surfaceOnly"] = e.surfaceOnly;
        eo["lifetimeMin"] = static_cast<f64>(e.lifetimeMin);
        eo["lifetimeMax"] = static_cast<f64>(e.lifetimeMax);
        eo["velocityMin"] = Vec3ToSerial(e.velocityMin);
        eo["velocityMax"] = Vec3ToSerial(e.velocityMax);
        eo["colorStart"] = Vec4ToSerial(e.colorStart);
        eo["colorEnd"] = Vec4ToSerial(e.colorEnd);
        eo["spriteSizeMin"] = Vec2ToSerial(e.spriteSizeMin);
        eo["spriteSizeMax"] = Vec2ToSerial(e.spriteSizeMax);
        eo["gravity"] = Vec3ToSerial(e.gravity);
        eo["wind"] = Vec3ToSerial(e.wind);
        eo["drag"] = static_cast<f64>(e.drag);
        eo["curlNoiseAmplitude"] = static_cast<f64>(e.curlNoiseAmplitude);
        eo["curlNoiseFrequency"] = static_cast<f64>(e.curlNoiseFrequency);
        eo["vortexStrength"] = static_cast<f64>(e.vortexStrength);
        eo["enablePlaneCollision"] = e.enablePlaneCollision;
        eo["collisionPlaneY"] = static_cast<f64>(e.collisionPlaneY);
        eo["collisionRestitution"] = static_cast<f64>(e.collisionRestitution);
        eo["killOnCollision"] = e.killOnCollision;
        eo["renderer"] = static_cast<i64>(e.renderer);
        eo["materialPath"] = e.materialPath;
        eo["meshPath"] = e.meshPath;
        ems.PushBack(std::move(eo));
    }
    root["emitters"] = std::move(ems);
    return root;
}

bool LumeXSystemAsset::Deserialize(const SerialValue& root, LumeXSystemAsset& out) {
    if (!root.IsObject()) return false;
    out = LumeXSystemAsset{};
    out.version = static_cast<u32>(GetField(root, "version").AsInt(1));
    out.name = GetField(root, "name").AsString("LumeXSystem");
    out.warmupTime = static_cast<f32>(GetField(root, "warmupTime").AsFloat(0.0));
    out.fixedTimestep = static_cast<f32>(GetField(root, "fixedTimestep").AsFloat(1.0 / 60.0));
    out.maxSubsteps = static_cast<u32>(GetField(root, "maxSubsteps").AsInt(4));
    out.deterministic = GetField(root, "deterministic").AsBool(false);
    out.randomSeed = static_cast<u32>(GetField(root, "randomSeed").AsInt(1337));

    const auto& ems = GetField(root, "emitters");
    if (ems.IsArray()) {
        for (const auto& eo : ems.Elements()) {
            if (!eo.IsObject()) continue;
            LumeXEmitterAsset e;
            e.version = static_cast<u32>(GetField(eo, "version").AsInt(1));
            e.id = GetField(eo, "id").AsString("Emitter_0");
            e.name = GetField(eo, "name").AsString("MainEmitter");
            e.enabled = GetField(eo, "enabled").AsBool(true);
            e.simTarget = static_cast<SimulationTarget>(GetField(eo, "simTarget").AsInt(0));
            e.simSpace = static_cast<SimulationSpace>(GetField(eo, "simSpace").AsInt(1));
            e.maxParticles = static_cast<u32>(GetField(eo, "maxParticles").AsInt(4096));
            e.duration = static_cast<f32>(GetField(eo, "duration").AsFloat(5.0));
            e.looping = GetField(eo, "looping").AsBool(true);
            e.startDelay = static_cast<f32>(GetField(eo, "startDelay").AsFloat(0.0));
            e.spawnRate = static_cast<f32>(GetField(eo, "spawnRate").AsFloat(25.0));
            e.spawnProbability = static_cast<f32>(GetField(eo, "spawnProbability").AsFloat(1.0));
            e.shape = static_cast<EmitterShape>(GetField(eo, "shape").AsInt(0));
            e.shapeExtents = SerialToVec3(GetField(eo, "shapeExtents"), e.shapeExtents);
            e.shapeRadius = static_cast<f32>(GetField(eo, "shapeRadius").AsFloat(0.5));
            e.coneAngleDeg = static_cast<f32>(GetField(eo, "coneAngleDeg").AsFloat(25.0));
            e.surfaceOnly = GetField(eo, "surfaceOnly").AsBool(false);
            e.lifetimeMin = static_cast<f32>(GetField(eo, "lifetimeMin").AsFloat(1.0));
            e.lifetimeMax = static_cast<f32>(GetField(eo, "lifetimeMax").AsFloat(2.0));
            e.velocityMin = SerialToVec3(GetField(eo, "velocityMin"), e.velocityMin);
            e.velocityMax = SerialToVec3(GetField(eo, "velocityMax"), e.velocityMax);
            e.colorStart = SerialToVec4(GetField(eo, "colorStart"), e.colorStart);
            e.colorEnd = SerialToVec4(GetField(eo, "colorEnd"), e.colorEnd);
            e.spriteSizeMin = SerialToVec2(GetField(eo, "spriteSizeMin"), e.spriteSizeMin);
            e.spriteSizeMax = SerialToVec2(GetField(eo, "spriteSizeMax"), e.spriteSizeMax);
            e.gravity = SerialToVec3(GetField(eo, "gravity"), e.gravity);
            e.wind = SerialToVec3(GetField(eo, "wind"), e.wind);
            e.drag = static_cast<f32>(GetField(eo, "drag").AsFloat(0.1));
            e.curlNoiseAmplitude = static_cast<f32>(GetField(eo, "curlNoiseAmplitude").AsFloat(0.0));
            e.curlNoiseFrequency = static_cast<f32>(GetField(eo, "curlNoiseFrequency").AsFloat(1.0));
            e.vortexStrength = static_cast<f32>(GetField(eo, "vortexStrength").AsFloat(0.0));
            e.enablePlaneCollision = GetField(eo, "enablePlaneCollision").AsBool(false);
            e.collisionPlaneY = static_cast<f32>(GetField(eo, "collisionPlaneY").AsFloat(0.0));
            e.collisionRestitution = static_cast<f32>(GetField(eo, "collisionRestitution").AsFloat(0.4));
            e.killOnCollision = GetField(eo, "killOnCollision").AsBool(false);
            e.renderer = static_cast<RendererKind>(GetField(eo, "renderer").AsInt(0));
            e.materialPath = GetField(eo, "materialPath").AsString("");
            e.meshPath = GetField(eo, "meshPath").AsString("");
            out.emitters.push_back(std::move(e));
        }
    }
    return true;
}

LumeXSystemAsset LumeXSystemAsset::MakeTemplate(std::string_view templateName) {
    LumeXSystemAsset sys;
    sys.name = std::string(templateName);
    LumeXEmitterAsset em;
    em.name = std::string(templateName) + "_Emitter";

    if (templateName == "FX_Fire") {
        em.shape = EmitterShape::Cone;
        em.shapeRadius = 0.4f;
        em.spawnRate = 60.0f;
        em.lifetimeMin = 0.6f;
        em.lifetimeMax = 1.2f;
        em.velocityMin = {-0.3f, 2.0f, -0.3f};
        em.velocityMax = {0.3f, 4.0f, 0.3f};
        em.colorStart = {1.0f, 0.65f, 0.15f, 1.0f};
        em.colorEnd = {0.9f, 0.15f, 0.02f, 0.0f};
        em.gravity = {0.0f, 1.5f, 0.0f};
        em.curlNoiseAmplitude = 1.5f;
    } else if (templateName == "FX_Explosion") {
        em.looping = false;
        em.duration = 2.0f;
        em.spawnRate = 0.0f;
        em.bursts.push_back({0.0f, 120, 1, 1.0f});
        em.shape = EmitterShape::Sphere;
        em.shapeRadius = 0.3f;
        em.velocityMin = {-8.0f, 1.0f, -8.0f};
        em.velocityMax = {8.0f, 10.0f, 8.0f};
        em.colorStart = {1.0f, 0.8f, 0.25f, 1.0f};
        em.colorEnd = {0.2f, 0.2f, 0.2f, 0.0f};
        em.drag = 1.5f;
    } else if (templateName == "FX_Smoke") {
        em.shape = EmitterShape::Disc;
        em.shapeRadius = 0.6f;
        em.spawnRate = 20.0f;
        em.lifetimeMin = 2.5f;
        em.lifetimeMax = 4.0f;
        em.velocityMin = {-0.2f, 0.8f, -0.2f};
        em.velocityMax = {0.2f, 1.6f, 0.2f};
        em.colorStart = {0.45f, 0.45f, 0.45f, 0.6f};
        em.colorEnd = {0.25f, 0.25f, 0.25f, 0.0f};
        em.gravity = {0.0f, 0.3f, 0.0f};
        em.curlNoiseAmplitude = 0.8f;
    } else if (templateName == "FX_Sparks") {
        em.shape = EmitterShape::Point;
        em.spawnRate = 80.0f;
        em.lifetimeMin = 0.5f;
        em.lifetimeMax = 1.2f;
        em.velocityMin = {-3.5f, 2.0f, -3.5f};
        em.velocityMax = {3.5f, 6.0f, 3.5f};
        em.colorStart = {1.0f, 0.85f, 0.3f, 1.0f};
        em.colorEnd = {1.0f, 0.3f, 0.05f, 0.0f};
        em.enablePlaneCollision = true;
        em.collisionRestitution = 0.55f;
    } else if (templateName == "FX_Rain") {
        em.shape = EmitterShape::Box;
        em.shapeExtents = {15.0f, 0.5f, 15.0f};
        em.spawnRate = 400.0f;
        em.lifetimeMin = 1.5f;
        em.lifetimeMax = 2.0f;
        em.velocityMin = {0.0f, -18.0f, 0.0f};
        em.velocityMax = {0.2f, -22.0f, 0.2f};
        em.colorStart = {0.75f, 0.85f, 0.95f, 0.7f};
        em.colorEnd = {0.75f, 0.85f, 0.95f, 0.2f};
        em.enablePlaneCollision = true;
        em.killOnCollision = true;
    } else if (templateName == "FX_Snow") {
        em.shape = EmitterShape::Box;
        em.shapeExtents = {15.0f, 0.5f, 15.0f};
        em.spawnRate = 180.0f;
        em.lifetimeMin = 4.0f;
        em.lifetimeMax = 6.0f;
        em.velocityMin = {-0.5f, -1.5f, -0.5f};
        em.velocityMax = {0.5f, -2.5f, 0.5f};
        em.gravity = {0.0f, -0.2f, 0.0f};
        em.curlNoiseAmplitude = 0.6f;
    } else if (templateName == "FX_MagicOrb") {
        em.shape = EmitterShape::Sphere;
        em.shapeRadius = 1.0f;
        em.surfaceOnly = true;
        em.spawnRate = 90.0f;
        em.vortexStrength = 4.0f;
        em.gravity = {0.0f, 0.0f, 0.0f};
        em.colorStart = {0.3f, 0.7f, 1.0f, 1.0f};
        em.colorEnd = {0.6f, 0.2f, 1.0f, 0.0f};
    } else if (templateName == "FX_SwordTrail") {
        em.renderer = RendererKind::Ribbon;
        em.spawnRate = 120.0f;
        em.lifetimeMin = 0.25f;
        em.lifetimeMax = 0.35f;
        em.gravity = {0.0f, 0.0f, 0.0f};
    } else if (templateName == "FX_Debris") {
        em.renderer = RendererKind::Mesh;
        em.looping = false;
        em.bursts.push_back({0.0f, 32, 1, 1.0f});
        em.enablePlaneCollision = true;
        em.collisionRestitution = 0.35f;
    } else if (templateName == "FX_Lightning") {
        em.renderer = RendererKind::Beam;
        em.spawnRate = 30.0f;
        em.lifetimeMin = 0.1f;
        em.lifetimeMax = 0.2f;
        em.colorStart = {0.5f, 0.85f, 1.0f, 1.0f};
    } else if (templateName == "FX_Fireflies") {
        em.shape = EmitterShape::Box;
        em.shapeExtents = {6.0f, 2.0f, 6.0f};
        em.spawnRate = 15.0f;
        em.lifetimeMin = 3.0f;
        em.lifetimeMax = 5.0f;
        em.gravity = {0.0f, 0.0f, 0.0f};
        em.curlNoiseAmplitude = 1.2f;
        em.colorStart = {0.75f, 1.0f, 0.3f, 1.0f};
    }

    sys.emitters.push_back(std::move(em));
    return sys;
}

}  // namespace Luma::LumeX
