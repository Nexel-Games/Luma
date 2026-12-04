#include "Luma/Fluid/FluidMaterial.h"

namespace Luma::Fluid {

namespace {

const SerialValue& Field(const SerialValue& o, std::string_view k) {
    static const SerialValue kNull;
    if (const auto* f = o.Find(k)) return *f;
    return kNull;
}

SerialValue VecToSerial(Math::Vec3 v) {
    SerialValue a = SerialValue::MakeArray();
    a.PushBack(SerialValue(static_cast<f64>(v.x)));
    a.PushBack(SerialValue(static_cast<f64>(v.y)));
    a.PushBack(SerialValue(static_cast<f64>(v.z)));
    return a;
}

Math::Vec3 VecFromSerial(const SerialValue& v, Math::Vec3 def) {
    if (!v.IsArray() || v.Size() < 3) return def;
    return {static_cast<f32>(v.At(0).AsFloat(def.x)),
            static_cast<f32>(v.At(1).AsFloat(def.y)),
            static_cast<f32>(v.At(2).AsFloat(def.z))};
}

SerialValue F(f32 v) { return SerialValue(static_cast<f64>(v)); }

f32 FF(const SerialValue& v, f32 def) { return static_cast<f32>(v.AsFloat(def)); }

}  // namespace

SerialValue FluidMaterial::ToSerial() const {
    SerialValue o = SerialValue::MakeObject();
    o["name"] = SerialValue(name);
    o["id"] = SerialValue(id);

    o["restDensity"] = F(restDensity);
    o["viscosity"] = F(viscosity);
    o["surfaceTension"] = F(surfaceTension);
    o["vorticityStrength"] = F(vorticityStrength);
    o["compressibility"] = F(compressibility);
    o["gravityScale"] = F(gravityScale);
    o["collisionFriction"] = F(collisionFriction);
    o["collisionRestitution"] = F(collisionRestitution);
    o["temperature"] = F(temperature);

    o["baseColor"] = VecToSerial(baseColor);
    o["absorption"] = VecToSerial(absorption);
    o["scattering"] = VecToSerial(scattering);
    o["emissiveColor"] = VecToSerial(emissiveColor);
    o["absorptionDistance"] = F(absorptionDistance);
    o["refractionIndex"] = F(refractionIndex);
    o["roughness"] = F(roughness);
    o["scatteringIntensity"] = F(scatteringIntensity);
    o["opacity"] = F(opacity);
    o["foamThreshold"] = F(foamThreshold);
    o["foamColor"] = VecToSerial(foamColor);
    o["surfaceSmoothness"] = F(surfaceSmoothness);
    return o;
}

bool FluidMaterial::FromSerial(const SerialValue& v, FluidMaterial& out) {
    if (!v.IsObject()) return false;
    out.name = Field(v, "name").AsString(out.name);
    out.id = Field(v, "id").AsString(out.id);

    out.restDensity = FF(Field(v, "restDensity"), out.restDensity);
    out.viscosity = FF(Field(v, "viscosity"), out.viscosity);
    out.surfaceTension = FF(Field(v, "surfaceTension"), out.surfaceTension);
    out.vorticityStrength = FF(Field(v, "vorticityStrength"), out.vorticityStrength);
    out.compressibility = FF(Field(v, "compressibility"), out.compressibility);
    out.gravityScale = FF(Field(v, "gravityScale"), out.gravityScale);
    out.collisionFriction = FF(Field(v, "collisionFriction"), out.collisionFriction);
    out.collisionRestitution = FF(Field(v, "collisionRestitution"), out.collisionRestitution);
    out.temperature = FF(Field(v, "temperature"), out.temperature);

    out.baseColor = VecFromSerial(Field(v, "baseColor"), out.baseColor);
    out.absorption = VecFromSerial(Field(v, "absorption"), out.absorption);
    out.scattering = VecFromSerial(Field(v, "scattering"), out.scattering);
    out.emissiveColor = VecFromSerial(Field(v, "emissiveColor"), out.emissiveColor);
    out.absorptionDistance = FF(Field(v, "absorptionDistance"), out.absorptionDistance);
    out.refractionIndex = FF(Field(v, "refractionIndex"), out.refractionIndex);
    out.roughness = FF(Field(v, "roughness"), out.roughness);
    out.scatteringIntensity = FF(Field(v, "scatteringIntensity"), out.scatteringIntensity);
    out.opacity = FF(Field(v, "opacity"), out.opacity);
    out.foamThreshold = FF(Field(v, "foamThreshold"), out.foamThreshold);
    out.foamColor = VecFromSerial(Field(v, "foamColor"), out.foamColor);
    out.surfaceSmoothness = FF(Field(v, "surfaceSmoothness"), out.surfaceSmoothness);
    return true;
}

}  // namespace Luma::Fluid