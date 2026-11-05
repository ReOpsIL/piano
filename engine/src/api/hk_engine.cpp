/**
 * @file hk_engine.cpp
 * @brief C API implementation: a thin, exception-safe shim over hk::Engine.
 *
 * Every entry point validates its pointers, so a host bug results in a no-op
 * rather than a crash inside the audio callback.
 */
#include "hk_engine.h"

#include <new>

#include "core/Engine.h"
#include "core/Parameters.h"
#include "core/Presets.h"

struct hk_engine {
    explicit hk_engine(double sampleRate, int32_t maxBlock) : engine(sampleRate, maxBlock) {}
    hk::Engine engine;
};

namespace {
bool validParam(int32_t index) { return index >= 0 && index < hk::kParamCount; }
bool validPart(hk_part part) { return part >= HK_PART_MAIN && part < HK_PART_COUNT; }
}  // namespace

extern "C" {

hk_engine* hk_engine_create(double sample_rate, int32_t max_block_frames) {
    if (!(sample_rate >= 8000.0 && sample_rate <= 384000.0)) return nullptr;
    try {
        return new hk_engine(sample_rate, max_block_frames);
    } catch (...) {
        return nullptr;
    }
}

void hk_engine_destroy(hk_engine* engine) { delete engine; }

const char* hk_version(void) { return "1.4.0"; }

void hk_engine_render(hk_engine* engine, float* left, float* right, int32_t frames) {
    if (engine == nullptr || left == nullptr || right == nullptr || frames <= 0) return;
    engine->engine.render(left, right, frames);
}

void hk_engine_note_on(hk_engine* engine, int32_t midi_note, float velocity) {
    if (engine) engine->engine.noteOn(midi_note, velocity);
}

void hk_engine_note_off(hk_engine* engine, int32_t midi_note) {
    if (engine) engine->engine.noteOff(midi_note);
}

void hk_engine_set_pedal(hk_engine* engine, hk_pedal pedal, float value) {
    if (engine == nullptr) return;
    if (pedal < HK_PEDAL_SUSTAIN || pedal > HK_PEDAL_SOFT) return;
    engine->engine.setPedal(static_cast<hk::Pedal>(pedal), value);
}

void hk_engine_send_midi(hk_engine* engine, const uint8_t* bytes, int32_t length) {
    if (engine && bytes && length > 0) engine->engine.sendMidi(bytes, length);
}

void hk_engine_all_notes_off(hk_engine* engine) {
    if (engine) engine->engine.allNotesOff();
}

int32_t hk_param_count(void) { return hk::kParamCount; }

bool hk_param_get_info(int32_t index, hk_param_info* out) {
    if (!validParam(index) || out == nullptr) return false;
    const hk::ParamSpec& s = hk::paramTable()[static_cast<size_t>(index)];
    out->id = s.id;
    out->name = s.name;
    out->group = s.group;
    out->unit = s.unit;
    out->description = s.description;
    out->min_value = s.minValue;
    out->max_value = s.maxValue;
    out->default_value = s.defaultValue;
    out->flags = s.flags;
    out->choices = s.choices;
    out->instruments = s.instruments;
    return true;
}

int32_t hk_group_count(void) { return static_cast<int32_t>(hk::groupTable().size()); }

bool hk_group_get_info(int32_t index, hk_group_info* out) {
    const auto& groups = hk::groupTable();
    if (out == nullptr || index < 0 || index >= static_cast<int32_t>(groups.size())) return false;
    out->name = groups[static_cast<size_t>(index)].name;
    out->instruments = groups[static_cast<size_t>(index)].instruments;
    return true;
}

int32_t hk_param_find(const char* id) { return hk::findParam(id); }

void hk_engine_set_param(hk_engine* engine, int32_t index, float value) {
    if (engine && validParam(index)) engine->engine.params().set(static_cast<hk::ParamId>(index), value);
}

float hk_engine_get_param(const hk_engine* engine, int32_t index) {
    if (engine == nullptr || !validParam(index)) return 0.0f;
    return engine->engine.params().get(static_cast<hk::ParamId>(index));
}

void hk_engine_reset_params(hk_engine* engine) {
    if (engine) engine->engine.resetParams();
}

int32_t hk_preset_count(void) { return static_cast<int32_t>(hk::factoryPresets().size()); }

bool hk_preset_get_info(int32_t index, hk_preset_info* out) {
    const auto presets = hk::factoryPresets();
    if (out == nullptr || index < 0 || index >= static_cast<int32_t>(presets.size())) return false;
    const hk::Preset& p = presets[static_cast<size_t>(index)];
    out->name = p.name;
    out->description = p.description;
    out->category = p.category;
    out->tags = p.tags;
    out->instrument = p.instrument;
    return true;
}

bool hk_engine_apply_preset(hk_engine* engine, int32_t index) {
    return engine != nullptr && engine->engine.applyPreset(index);
}

bool hk_engine_set_part(hk_engine* engine, hk_part part, const hk_part_settings* settings) {
    if (engine == nullptr || settings == nullptr || !validPart(part)) return false;
    hk::PartSettings s;
    s.enabled = settings->enabled;
    s.levelDb = settings->level_db;
    s.pan = settings->pan;
    s.transpose = settings->transpose;
    s.keyLow = settings->key_low;
    s.keyHigh = settings->key_high;
    s.velocityLow = settings->velocity_low;
    s.velocityHigh = settings->velocity_high;
    s.receivePedals = settings->receive_pedals;
    s.lowNotePriority = settings->low_note_priority;
    try {
        return engine->engine.setPart(part, s);
    } catch (...) {
        return false;
    }
}

bool hk_engine_get_part(const hk_engine* engine, hk_part part, hk_part_settings* out) {
    if (engine == nullptr || out == nullptr || !validPart(part)) return false;
    const hk::PartSettings s = engine->engine.partSettings(part);
    out->enabled = s.enabled;
    out->level_db = s.levelDb;
    out->pan = s.pan;
    out->transpose = s.transpose;
    out->key_low = s.keyLow;
    out->key_high = s.keyHigh;
    out->velocity_low = s.velocityLow;
    out->velocity_high = s.velocityHigh;
    out->receive_pedals = s.receivePedals;
    out->low_note_priority = s.lowNotePriority;
    return true;
}

void hk_engine_get_part_status(const hk_engine* engine, hk_part part, hk_part_status* out) {
    if (engine == nullptr || out == nullptr || !validPart(part)) return;
    const hk::PartStatus s = engine->engine.partStatus(part);
    out->active_voices = s.activeVoices;
    out->instrument = s.instrument;
    out->preset_index = s.presetIndex;
    out->rebuilding = s.rebuilding;
}

void hk_engine_set_part_param(hk_engine* engine, hk_part part, int32_t index, float value) {
    if (engine == nullptr || !validParam(index) || !validPart(part)) return;
    try {
        if (hk::ParameterStore* store = engine->engine.partParams(part)) {
            store->set(static_cast<hk::ParamId>(index), value);
        }
    } catch (...) {
    }
}

float hk_engine_get_part_param(const hk_engine* engine, hk_part part, int32_t index) {
    if (engine == nullptr || !validParam(index) || !validPart(part)) return 0.0f;
    return engine->engine.partParam(part, static_cast<hk::ParamId>(index));
}

bool hk_engine_apply_part_preset(hk_engine* engine, hk_part part, int32_t index) {
    if (engine == nullptr || !validPart(part)) return false;
    try {
        return engine->engine.applyPartPreset(part, index);
    } catch (...) {
        return false;
    }
}

void hk_engine_set_morph(hk_engine* engine, float value) {
    if (engine) engine->engine.setMorph(value);
}

float hk_engine_get_morph(const hk_engine* engine) { return engine ? engine->engine.morph() : 0.5f; }

void hk_engine_get_status(const hk_engine* engine, hk_status* out) {
    if (engine == nullptr || out == nullptr) return;
    const hk::EngineStatus s = engine->engine.status();
    out->active_voices = s.activeVoices;
    out->cpu_load = s.cpuLoad;
    out->peak_left = s.peakLeft;
    out->peak_right = s.peakRight;
    out->sustain_pedal = s.sustain;
    out->sostenuto_pedal = s.sostenuto;
    out->soft_pedal = s.soft;
    out->model_generation = s.modelGeneration;
    out->rebuilding = s.rebuilding;
    out->sample_rate = s.sampleRate;
    out->instrument = s.instrument;
    out->param_generation = s.paramGeneration;
    out->preset_index = s.presetIndex;
}

int32_t hk_engine_get_key_states(const hk_engine* engine, float* levels, uint8_t* held, int32_t count) {
    if (engine == nullptr) return 0;
    return engine->engine.keyStates(levels, held, count);
}

int32_t hk_engine_read_scope(const hk_engine* engine, float* out, int32_t count) {
    if (engine == nullptr) return 0;
    return engine->engine.readScope(out, count);
}

}  // extern "C"
