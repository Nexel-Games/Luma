#include "Luma/Audio/AudioMixer.h"

#include <fstream>
#include <sstream>

#include "Luma/Serialization/Json.h"

namespace Luma::Audio {

usize AudioMixerAsset::Sanitize() {
    masterGainDb = ClampFaderDb(masterGainDb);
    return graph.Sanitize();
}

AudioMixerAsset AudioMixerAsset::Default() {
    AudioMixerAsset m;
    m.graph = AudioBusGraph::Default();
    return m;
}

SerialValue SaveMixer(const AudioMixerAsset& mixer) {
    SerialValue root = SerialValue::MakeObject();
    root["type"] = std::string("AudioMixer");
    root["version"] = static_cast<i64>(2);

    SerialValue master = SerialValue::MakeObject();
    master["gainDb"] = static_cast<f64>(mixer.masterGainDb);
    master["mute"] = mixer.masterMute;
    master["solo"] = mixer.masterSolo;
    if (!mixer.masterEffects.empty()) master["effects"] = SaveEffectChain(mixer.masterEffects);
    root["master"] = std::move(master);

    SerialValue buses = SerialValue::MakeArray();
    for (const AudioBusDef& b : mixer.graph.Buses()) {
        SerialValue bus = SerialValue::MakeObject();
        bus["name"] = b.name;
        bus["parent"] = b.parent;
        bus["gainDb"] = static_cast<f64>(b.gainDb);
        bus["pan"] = static_cast<f64>(b.pan);
        bus["mute"] = b.mute;
        bus["solo"] = b.solo;
        if (!b.color.empty()) bus["color"] = b.color;
        if (!b.effects.empty()) bus["effects"] = SaveEffectChain(b.effects);
        buses.PushBack(std::move(bus));
    }
    root["buses"] = std::move(buses);
    return root;
}

AudioMixerAsset LoadMixer(const SerialValue& value) {
    AudioMixerAsset m;
    if (!value.IsObject()) {
        m.graph = AudioBusGraph::Default();
        return m;
    }
    if (const SerialValue* master = value.Find("master"); master && master->IsObject()) {
        m.masterGainDb = static_cast<f32>(master->Find("gainDb") ? master->Find("gainDb")->AsFloat(0.0) : 0.0);
        m.masterMute = master->Find("mute") ? master->Find("mute")->AsBool(false) : false;
        m.masterSolo = master->Find("solo") ? master->Find("solo")->AsBool(false) : false;
        if (const SerialValue* fx = master->Find("effects")) m.masterEffects = LoadEffectChain(*fx);
    }
    if (const SerialValue* buses = value.Find("buses"); buses && buses->IsArray()) {
        for (const SerialValue& b : buses->Elements()) {
            AudioBusDef bus;
            if (const SerialValue* v = b.Find("name")) bus.name = v->AsString();
            if (bus.name.empty()) continue;  // a nameless bus is meaningless
            if (const SerialValue* v = b.Find("parent")) bus.parent = v->AsString();
            if (const SerialValue* v = b.Find("gainDb")) bus.gainDb = static_cast<f32>(v->AsFloat(0.0));
            if (const SerialValue* v = b.Find("pan")) bus.pan = static_cast<f32>(v->AsFloat(0.0));
            if (const SerialValue* v = b.Find("mute")) bus.mute = v->AsBool(false);
            if (const SerialValue* v = b.Find("solo")) bus.solo = v->AsBool(false);
            if (const SerialValue* v = b.Find("color")) bus.color = v->AsString();
            if (const SerialValue* v = b.Find("effects")) bus.effects = LoadEffectChain(*v);
            m.graph.Buses().push_back(std::move(bus));
        }
    }
    m.Sanitize();
    return m;
}

bool SaveMixerToFile(const AudioMixerAsset& mixer, const std::filesystem::path& file,
                     std::string* error) {
    std::error_code ec;
    if (!file.parent_path().empty()) std::filesystem::create_directories(file.parent_path(), ec);
    if (ec) {
        if (error) *error = "could not create mixer directory: " + ec.message();
        return false;
    }
    const std::string json = WriteJson(SaveMixer(mixer), /*pretty*/ true);
    std::filesystem::path tmp = file;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) *error = "could not open mixer file for writing";
            return false;
        }
        out << json;
        out.flush();
        if (!out) {
            if (error) *error = "could not write mixer file";
            out.close();
            std::filesystem::remove(tmp, ec);
            return false;
        }
    }
    std::filesystem::rename(tmp, file, ec);
    if (ec) {
        // Fall back to a copy if rename across devices fails.
        std::filesystem::copy_file(tmp, file, std::filesystem::copy_options::overwrite_existing, ec);
        std::filesystem::remove(tmp, ec);
        if (ec) {
            if (error) *error = "could not replace mixer file: " + ec.message();
            return false;
        }
    }
    return true;
}

bool LoadMixerFromFile(AudioMixerAsset& mixer, const std::filesystem::path& file,
                       std::string* error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        if (error) *error = "could not open mixer file for reading";
        return false;
    }
    std::ostringstream stream;
    stream << in.rdbuf();
    auto parsed = ParseJson(stream.str(), error);
    if (!parsed) return false;
    mixer = LoadMixer(*parsed);
    return true;
}

}  // namespace Luma::Audio
