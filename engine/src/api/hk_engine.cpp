/**
 * @file hk_engine.cpp
 * @brief C API implementation: a thin, exception-safe shim over hk::Engine.
 *
 * Every entry point validates its pointers, so a host bug results in a no-op
 * rather than a crash inside the audio callback.
 */
#include "hk_engine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <new>
#include <vector>

#include "core/Engine.h"
#include "core/Parameters.h"
#include "core/Presets.h"
#include "core/ModelBuilder.h"
#include "model/Hammer.h"
#include "model/KeyModel.h"
#include "model/KeyVoicing.h"
#include "model/Temperament.h"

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

bool hk_engine_set_channel_part(hk_engine* engine, int32_t channel, int32_t part) {
    return engine != nullptr && engine->engine.setChannelPart(channel - 1, part);
}

int32_t hk_engine_get_channel_part(const hk_engine* engine, int32_t channel) {
    return engine != nullptr ? engine->engine.channelPart(channel - 1) : -1;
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
    out->layers = static_cast<int32_t>(p.layers.size());
    return true;
}

bool hk_engine_apply_preset(hk_engine* engine, int32_t index) {
    if (engine == nullptr) return false;
    try {
        return engine->engine.applyPreset(index);
    } catch (...) {
        return false;
    }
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

void hk_engine_capture_start(hk_engine* engine) {
    if (engine == nullptr) return;
    try {
        engine->engine.startCapture();
    } catch (...) {
    }
}

void hk_engine_capture_stop(hk_engine* engine) {
    if (engine) engine->engine.stopCapture();
}

void hk_engine_capture_get_status(const hk_engine* engine, hk_capture_status* out) {
    if (engine == nullptr || out == nullptr) return;
    const hk::Capture& capture = engine->engine.capture();
    out->active = capture.active();
    out->frames = capture.framesRecorded();
    out->dropped_frames = capture.droppedFrames();
    out->dropped_messages = capture.droppedMessages();
}

int32_t hk_engine_capture_read_audio(hk_engine* engine, float* left, float* right, int32_t max_frames) {
    if (engine == nullptr || left == nullptr || right == nullptr || max_frames <= 0) return 0;
    return engine->engine.capture().readAudio(left, right, max_frames);
}

int32_t hk_engine_capture_read_midi(hk_engine* engine, hk_midi_event* out, int32_t max_events) {
    if (engine == nullptr || out == nullptr || max_events <= 0) return 0;
    int32_t done = 0;
    hk::TimedMidi message;
    while (done < max_events && engine->engine.capture().readMidi(&message, 1) == 1) {
        out[done++] = {message.frame, message.status, message.data1, message.data2};
    }
    return done;
}

int32_t hk_midi_file_encode(const hk_midi_event* events, int32_t count, double sample_rate,
                            uint8_t* out, int32_t capacity) {
    if (count < 0 || (events == nullptr && count > 0) || !(sample_rate > 0.0)) return 0;
    try {
        std::vector<hk::TimedMidi> messages(static_cast<size_t>(count));
        for (int32_t i = 0; i < count; ++i) {
            messages[static_cast<size_t>(i)] = {events[i].frame, events[i].status, events[i].data1, events[i].data2};
        }
        const std::vector<uint8_t> file = hk::encodeMidiFile(messages.data(), messages.size(), sample_rate);
        const auto size = static_cast<int32_t>(file.size());
        if (out != nullptr && capacity >= size) std::copy(file.begin(), file.end(), out);
        return size;
    } catch (...) {
        return 0;
    }
}

int32_t hk_midi_file_encode_in_time(const hk_midi_event* events, int32_t count, double sample_rate, double bpm,
                                    int32_t beats_per_bar, uint8_t* out, int32_t capacity) {
    if (count < 0 || (events == nullptr && count > 0) || !(sample_rate > 0.0)) return 0;
    try {
        std::vector<hk::TimedMidi> messages(static_cast<size_t>(count));
        for (int32_t i = 0; i < count; ++i) {
            messages[static_cast<size_t>(i)] = {events[i].frame, events[i].status, events[i].data1, events[i].data2};
        }
        const std::vector<uint8_t> file = hk::encodeMidiFile(messages.data(), messages.size(), sample_rate, bpm, beats_per_bar);
        const auto size = static_cast<int32_t>(file.size());
        if (out != nullptr && capacity >= size) std::copy(file.begin(), file.end(), out);
        return size;
    } catch (...) {
        return 0;
    }
}

int32_t hk_midi_file_read_score(const uint8_t* bytes, int32_t length, hk_score_note* notes, int32_t capacity,
                                hk_score_info* info) {
    if (bytes == nullptr || length <= 0) return -1;
    try {
        hk::MidiScore score;
        if (!hk::readMidiScore(bytes, static_cast<size_t>(length), score)) return -1;
        const auto count = static_cast<int32_t>(score.notes.size());
        const int32_t written = notes != nullptr ? std::min(count, std::max(capacity, 0)) : 0;
        for (int32_t i = 0; i < written; ++i) {
            const hk::MidiScore::Note& n = score.notes[static_cast<size_t>(i)];
            notes[i] = {n.beat, n.length, n.seconds, n.midi, n.velocity, n.track, n.channel};
        }
        if (info != nullptr) {
            *info = {};
            info->note_count = count;
            info->has_tempo = score.hasTempo;
            info->has_meter = score.hasMeter;
            info->numerator = score.numerator;
            info->denominator = score.denominator;
            info->has_key = score.hasKey;
            info->minor = score.minor;
            info->fifths = score.fifths;
            info->length_beats = score.lengthBeats;
            info->tempo_count = static_cast<int32_t>(std::min<size_t>(score.tempos.size(), 64));
            for (int32_t i = 0; i < info->tempo_count; ++i) {
                const hk::MidiScore::Tempo& t = score.tempos[static_cast<size_t>(i)];
                info->tempos[i] = {t.beat, t.seconds, t.bpm};
            }
        }
        return count;
    } catch (...) {
        return -1;
    }
}

bool hk_engine_player_load(hk_engine* engine, const uint8_t* bytes, int32_t length) {
    if (engine == nullptr || bytes == nullptr || length <= 0) return false;
    try {
        return engine->engine.loadSequence(bytes, static_cast<size_t>(length));
    } catch (...) {
        return false;
    }
}

void hk_engine_player_play(hk_engine* engine) {
    if (engine) engine->engine.startPlayback();
}

void hk_engine_player_stop(hk_engine* engine) {
    if (engine) engine->engine.stopPlayback();
}

void hk_engine_player_set_speed(hk_engine* engine, float speed) {
    if (engine != nullptr) engine->engine.setPlaybackSpeed(speed);
}

void hk_engine_player_set_loop(hk_engine* engine, bool on, double start_seconds, double end_seconds) {
    if (engine != nullptr) engine->engine.setPlaybackLoop(on, start_seconds, end_seconds);
}

void hk_engine_set_metronome(hk_engine* engine, bool on, float level, int32_t beats_per_bar) {
    if (engine != nullptr) engine->engine.setMetronome(on, level, beats_per_bar);
}

void hk_engine_player_get_status(const hk_engine* engine, hk_player_status* out) {
    if (engine == nullptr || out == nullptr) return;
    out->playing = engine->engine.isPlaying();
    out->position_seconds = engine->engine.playbackSeconds();
    out->length_seconds = engine->engine.sequenceSeconds();
}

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
    out->peak_load = s.peakLoad;
    out->missed_deadlines = s.missedDeadlines;
    out->device_overloads = s.deviceOverloads;
    out->shed_voices = s.shedVoices;
    out->render_threads = s.renderThreads;
}

void hk_engine_loop_command(hk_engine* engine, hk_loop_command command) {
    if (engine != nullptr) engine->engine.loopCommand(static_cast<hk::Looper::Command>(command));
}

void hk_engine_loop_get_status(const hk_engine* engine, hk_loop_status* out) {
    if (engine == nullptr || out == nullptr) return;
    out->state = engine->engine.loopState();
    out->position_seconds = engine->engine.loopSeconds();
    out->length_seconds = engine->engine.loopLengthSeconds();
}

int32_t hk_band_style_count(void) { return static_cast<int32_t>(hk::bandStyles().size()); }

bool hk_band_get_style(int32_t index, hk_band_style_info* out) {
    const auto styles = hk::bandStyles();
    if (out == nullptr || index < 0 || index >= static_cast<int32_t>(styles.size())) return false;
    const hk::BandStyle& s = styles[static_cast<size_t>(index)];
    *out = {s.name, s.family, s.description, s.tempo, s.swing, s.beatsPerBar, s.bass != hk::BassLine::None,
            s.guitarPreset, s.bassPreset, s.progression, !s.drums.empty(), !s.keys.empty(), s.drumPreset, s.keysPreset};
    return true;
}

int32_t hk_band_progression_count(void) { return static_cast<int32_t>(hk::bandProgressions().size()); }

bool hk_band_get_progression(int32_t index, hk_band_progression_info* out) {
    const auto progressions = hk::bandProgressions();
    if (out == nullptr || index < 0 || index >= static_cast<int32_t>(progressions.size())) return false;
    const hk::BandProgression& p = progressions[static_cast<size_t>(index)];
    *out = {p.name, p.family, p.chart, p.style};
    return true;
}

bool hk_engine_band_set_chart(hk_engine* engine, const char* text, int32_t transpose) {
    return engine != nullptr && text != nullptr && engine->engine.setBandChart(text, transpose);
}

int32_t hk_engine_band_get_chart(const hk_engine* engine, char* out, int32_t capacity) {
    if (engine == nullptr) return 0;
    const std::string text = engine->engine.bandChart();
    if (out != nullptr && capacity > 0) {
        const size_t copied = std::min(text.size(), static_cast<size_t>(capacity - 1));
        std::copy_n(text.data(), copied, out);
        out[copied] = '\0';
    }
    return static_cast<int32_t>(text.size());
}

void hk_engine_band_set_settings(hk_engine* engine, const hk_band_settings* settings) {
    if (engine == nullptr || settings == nullptr) return;
    hk::BandSettings s;
    s.style = settings->style;
    s.swing = settings->swing;
    s.busy = settings->busy;
    s.feel = settings->feel;
    s.followLeftHand = settings->follow_left_hand;
    s.splitMidi = settings->split_midi;
    s.muted = settings->muted;
    s.loopFirst = settings->loop_first;
    s.loopLast = settings->loop_last;
    s.countIn = settings->count_in;
    s.choruses = settings->choruses;
    s.compVoicing = static_cast<hk::CompVoicing>(std::clamp(settings->comp_voicing, 0, static_cast<int32_t>(hk::CompVoicing::Count) - 1));
    s.compRhythm = static_cast<hk::CompRhythm>(std::clamp(settings->comp_rhythm, 0, static_cast<int32_t>(hk::CompRhythm::Count) - 1));
    s.intro = std::clamp(settings->intro, 0, 1);
    s.ending = std::clamp(settings->ending, 0, 1);
    s.lead = static_cast<hk::LeadMode>(std::clamp(settings->lead, 0, static_cast<int32_t>(hk::LeadMode::Count) - 1));
    s.seed = settings->seed;
    engine->engine.setBandSettings(s, settings->tempo);
}

int32_t hk_engine_band_get_chart_chords(const hk_engine* engine, int32_t voicing, int32_t first_bar,
                                        hk_chart_chord* out, int32_t capacity) {
    if (engine == nullptr) return 0;
    // The chart as printed is already in its key, so it reads back untransposed.
    auto chart = std::make_unique<hk::BandChart>();
    if (!hk::parseChart(engine->engine.bandChart(), 0, *chart)) return 0;
    std::vector<hk::CompVoice> voices(static_cast<size_t>(chart->count));
    const auto kind = static_cast<hk::CompVoicing>(std::clamp(voicing, 0, static_cast<int32_t>(hk::CompVoicing::Count) - 1));
    hk::voiceChart(*chart, kind, std::max(first_bar, 0), voices);
    const int32_t written = out != nullptr ? std::min(chart->count, capacity) : 0;
    for (int32_t i = 0; i < written; ++i) {
        const hk::BandChart::Slot& slot = chart->slots[static_cast<size_t>(i)];
        const hk::CompVoice& voice = voices[static_cast<size_t>(i)];
        hk_chart_chord& o = out[i];
        o = {};
        o.bar = slot.bar;
        o.position = slot.position;
        std::copy_n(slot.name.data(), sizeof(o.name) - 1, o.name);
        o.root = slot.chord.root;
        o.chord_notes = hk::chordClasses(slot.chord);
        o.scale_notes = hk::rotateClasses(hk::chordScale(slot.chord.kind), slot.chord.root);
        o.count = voice.count;
        for (int32_t n = 0; n < voice.count; ++n) o.notes[n] = voice.notes[static_cast<size_t>(n)];
    }
    return chart->count;
}

int32_t hk_engine_comp_get_hits(const hk_engine* engine, hk_comp_hit* out, int32_t capacity, hk_comp_status* status) {
    if (engine == nullptr) return 0;
    std::array<hk::CompHit, 48> hits{};
    hk::CompState state;
    const int32_t count = engine->engine.compForecast(hits.data(), std::min(std::max(capacity, 1), 48), state);
    const int32_t written = out != nullptr ? std::min(count, capacity) : 0;
    for (int32_t i = 0; i < written; ++i) {
        const hk::CompHit& hit = hits[static_cast<size_t>(i)];
        hk_comp_hit& o = out[i];
        o = {};
        o.at = hit.at;
        o.length = static_cast<float>(hit.length);
        o.chord_at = hit.chordAt;
        o.count = hit.voice.count;
        for (int32_t n = 0; n < hit.voice.count; ++n) o.notes[n] = hit.voice.notes[static_cast<size_t>(n)];
        o.played_count = hit.playedCount;
        for (int32_t n = 0; n < hit.playedCount; ++n) o.played[n] = hit.played[static_cast<size_t>(n)];
        o.chord_root = hit.chord.root;
        o.chord_notes = hk::chordClasses(hit.chord);
        std::copy_n(hit.name.data(), sizeof(o.name) - 1, o.name);
        o.pushed = hit.pushed;
        o.fresh = hit.fresh;
        o.grade = static_cast<int32_t>(hit.grade);
        o.timing_ms = hit.timingMs;
    }
    if (status != nullptr) {
        *status = {};
        status->beat = state.position;
        status->tempo = state.tempo;
        status->bar_start = state.barStart;
        status->beats_per_bar = state.beatsPerBar;
        status->judged = state.score.judged;
        status->right = state.score.right;
        status->on_time = state.score.onTime;
        status->last_judged = state.lastScore.judged;
        status->last_right = state.lastScore.right;
        status->last_on_time = state.lastScore.onTime;
    }
    return written;
}

void hk_engine_band_set_balance(hk_engine* engine, float balance) {
    if (engine != nullptr) engine->engine.setBandBalance(balance);
}

float hk_engine_band_get_balance(const hk_engine* engine) {
    return engine != nullptr ? engine->engine.bandBalance() : 0.0f;
}

void hk_engine_band_play(hk_engine* engine) {
    if (engine != nullptr) engine->engine.playBand();
}

void hk_engine_band_end(hk_engine* engine) {
    if (engine != nullptr) engine->engine.endBand();
}

void hk_engine_band_stop(hk_engine* engine) {
    if (engine != nullptr) engine->engine.stopBand();
}

void hk_engine_band_get_status(const hk_engine* engine, hk_band_status* out) {
    if (engine == nullptr || out == nullptr) return;
    out->playing = engine->engine.bandPlaying();
    out->ending = engine->engine.bandEnding();
    out->bar = engine->engine.bandBar();
    out->bars = engine->engine.bandBars();
    out->beat = engine->engine.bandBeat();
    out->pass = engine->engine.bandPass();
    out->counting_in = engine->engine.bandCountingIn();
    out->chord_notes = engine->engine.bandChordNotes();
    out->chord_root = engine->engine.bandChordRoot();
    out->scale_notes = engine->engine.bandChordScale();
}

int32_t hk_dream_mood_count(void) { return static_cast<int32_t>(hk::dreamMoods().size()); }

bool hk_dream_get_mood(int32_t index, hk_dream_mood_info* out) {
    const auto moods = hk::dreamMoods();
    if (out == nullptr || index < 0 || index >= static_cast<int32_t>(moods.size())) return false;
    const hk::DreamMood& mood = moods[static_cast<size_t>(index)];
    *out = {mood.name, mood.description, mood.tradition, mood.cycle, mood.temperament, mood.still};
    return true;
}

int32_t hk_dream_scale_count(void) { return static_cast<int32_t>(hk::dreamScales().size()); }

bool hk_dream_get_scale(int32_t index, hk_dream_scale_info* out) {
    const auto scales = hk::dreamScales();
    if (out == nullptr || index < 0 || index >= static_cast<int32_t>(scales.size())) return false;
    const hk::DreamScale& scale = scales[static_cast<size_t>(index)];
    uint32_t notes = 0;
    if (index > 0) {
        for (size_t i = 0; i < scale.steps.size(); ++i) {
            if ((scale.skip >> i & 1u) == 0) notes |= 1u << (scale.steps[i] % 12);
        }
    }
    *out = {scale.name, scale.family, notes};
    return true;
}

int32_t hk_dream_get_degrees(int32_t mood, int32_t mode, int32_t scale, hk_dream_degree* out, int32_t capacity) {
    const auto moods = hk::dreamMoods();
    const auto scales = hk::dreamScales();
    if (out == nullptr || capacity <= 0 || mood < 0 || mood >= static_cast<int32_t>(moods.size())) return 0;
    const hk::DreamMood& m = moods[static_cast<size_t>(mood)];
    const auto modeIndex = static_cast<size_t>(std::clamp(mode, 0, 1));
    const bool own = scale <= 0 || scale >= static_cast<int32_t>(scales.size());
    const auto& steps = own ? m.modes[modeIndex] : scales[static_cast<size_t>(scale)].steps;
    const uint8_t skip = own ? m.skip[modeIndex] : scales[static_cast<size_t>(scale)].skip;
    const int32_t count = std::min<int32_t>(capacity, static_cast<int32_t>(steps.size()));
    for (int32_t i = 0; i < count; ++i) {
        const int32_t semitones = steps[static_cast<size_t>(i)];
        const auto cents = [&](int32_t s) {
            return static_cast<float>(s >= 12 ? 1200.0 : hk::temperamentStepCents(m.temperament, s));
        };
        const int32_t down = own ? m.down[modeIndex][static_cast<size_t>(i)] : 0;
        out[i] = {semitones, cents(semitones), down != 0 ? cents(semitones + down) : cents(semitones),
                  (skip >> i & 1u) != 0, own && (m.dwell >> i & 1u) != 0};
    }
    return count;
}

int32_t hk_dream_describe(int32_t mood, uint32_t seed, char* out, int32_t capacity) {
    const hk::DreamPlan plan = hk::dreamPlan(mood, seed);
    std::vector<std::string> sounds;
    for (int32_t voice = 0; voice < hk::Dream::kVoices; ++voice) {
        if (const char* sound = hk::dreamSound(mood, plan, voice)) sounds.emplace_back(sound);
    }
    std::string text;
    for (size_t i = 0; i < sounds.size(); ++i) {
        if (i > 0) text += i + 1 == sounds.size() ? " and " : ", ";
        text += sounds[i];
    }
    if (plan.scene != 0) text += ", in " + std::string(hk::dreamSceneName(plan.scene));
    if (out != nullptr && capacity > 0) {
        const size_t copied = std::min(text.size(), static_cast<size_t>(capacity - 1));
        std::copy_n(text.data(), copied, out);
        out[copied] = '\0';
    }
    return static_cast<int32_t>(text.size());
}

void hk_engine_dream_set_settings(hk_engine* engine, const hk_dream_settings* settings) {
    if (engine == nullptr || settings == nullptr) return;
    hk::DreamSettings s;
    s.key = settings->key;
    s.density = settings->density;
    s.minutes = settings->minutes;
    s.listen = settings->listen;
    s.scale = settings->scale;
    engine->engine.setDreamSettings(settings->mood, s, settings->seed, settings->a4_hz > 0.0f ? settings->a4_hz : 440.0f,
                                    settings->beat_hz);
}

int32_t hk_engine_dream_get_events(const hk_engine* engine, hk_dream_event* out, int32_t capacity, double* now_seconds) {
    if (engine == nullptr || out == nullptr || capacity <= 0) return 0;
    std::array<hk::DreamEvent, 128> events{};
    double now = 0.0;
    const int32_t count = engine->engine.dreamForecast(events.data(), std::min(capacity, 128), now);
    for (int32_t i = 0; i < count; ++i) {
        const hk::DreamEvent& e = events[static_cast<size_t>(i)];
        out[i] = {e.at, e.length, e.certainty, e.chordNotes, e.midi, e.voice, static_cast<int32_t>(e.kind), e.yours};
    }
    if (now_seconds != nullptr) *now_seconds = now;
    return count;
}

void hk_engine_rebuild_now(hk_engine* engine) {
    if (engine != nullptr) engine->engine.rebuildNow();
}

void hk_engine_dream_play(hk_engine* engine) {
    if (engine != nullptr) engine->engine.playDream();
}

void hk_engine_dream_end(hk_engine* engine, float seconds) {
    if (engine != nullptr) engine->engine.endDream(seconds);
}

void hk_engine_dream_stop(hk_engine* engine) {
    if (engine != nullptr) engine->engine.stopDream();
}

void hk_engine_dream_get_status(const hk_engine* engine, hk_dream_status* out) {
    if (engine == nullptr || out == nullptr) return;
    const hk::Engine& e = engine->engine;
    *out = {e.dreamPlaying(), e.dreamEnding(), e.dreamSeconds(), e.dreamLevel(),
            e.dreamChordNotes(), e.dreamChordRoot(), e.dreamScale(), e.dreamHome(), e.dreamBreath(), e.dreamMode()};
}

void hk_engine_report_device_overload(hk_engine* engine) {
    if (engine != nullptr) engine->engine.reportDeviceOverload();
}

void hk_engine_reset_health(hk_engine* engine) {
    if (engine != nullptr) engine->engine.resetHealthCounters();
}

void hk_engine_start_render_workers(hk_engine* engine, int32_t count, double callback_seconds) {
    if (engine != nullptr) engine->engine.startRenderWorkers(count, callback_seconds);
}

void hk_engine_set_render_workgroup(hk_engine* engine, void* workgroup) {
    if (engine != nullptr) engine->engine.setRenderWorkgroup(workgroup);
}

void hk_engine_set_load_guard(hk_engine* engine, bool enabled) {
    if (engine != nullptr) engine->engine.setLoadGuard(enabled);
}

int32_t hk_engine_get_key_states(const hk_engine* engine, float* levels, uint8_t* held, int32_t count) {
    if (engine == nullptr) return 0;
    return engine->engine.keyStates(levels, held, count);
}

int32_t hk_engine_read_scope(const hk_engine* engine, float* out, int32_t count) {
    if (engine == nullptr) return 0;
    return engine->engine.readScope(out, count);
}

int32_t hk_voicing_count(void) { return hk::kVoicingCount; }

bool hk_voicing_get_info(int32_t index, hk_voicing_info* out) {
    if (index < 0 || index >= hk::kVoicingCount || out == nullptr) return false;
    const hk::VoicingSpec& s = hk::voicingTable()[static_cast<size_t>(index)];
    out->id = s.id;
    out->name = s.name;
    out->group = s.group;
    out->unit = s.unit;
    out->description = s.description;
    out->low_value = s.low;
    out->neutral_value = s.neutral;
    out->high_value = s.high;
    out->flags = s.log ? HK_PARAM_FLAG_LOG : 0u;
    return true;
}

float hk_voicing_value(int32_t index, float amount) {
    if (index < 0 || index >= hk::kVoicingCount) return 0.0f;
    return static_cast<float>(hk::voicingValue(static_cast<hk::VoicingId>(index), amount));
}

void hk_engine_set_part_voicing(hk_engine* engine, hk_part part, int32_t index, const float* amounts, int32_t count) {
    if (engine == nullptr || amounts == nullptr || !validPart(part) || index < 0 || index >= hk::kVoicingCount) return;
    try {
        if (hk::ParameterStore* store = engine->engine.partParams(part)) {
            store->setVoicing(static_cast<hk::VoicingId>(index), amounts, count);
        }
    } catch (...) {
    }
}

int32_t hk_engine_get_part_voicing(const hk_engine* engine, hk_part part, int32_t index, float* amounts,
                                   int32_t count) {
    if (engine == nullptr || amounts == nullptr || !validPart(part) || index < 0 || index >= hk::kVoicingCount) return 0;
    const int32_t n = std::clamp(count, 0, hk::kVoicingKeys);
    const hk::ParameterStore* store = engine->engine.builtPartParams(part);
    for (int32_t k = 0; k < n; ++k) {
        amounts[k] = store != nullptr ? store->voicing(static_cast<hk::VoicingId>(index), k) : 0.0f;
    }
    return n;
}

bool hk_engine_describe_key(const hk_engine* engine, hk_part part, int32_t key, hk_key_physics* out) {
    if (engine == nullptr || out == nullptr || !validPart(part) || key < 0 || key >= hk::kVoicingKeys) return false;
    try {
        hk::ParameterStore fallback;
        const hk::ParameterStore* built = engine->engine.builtPartParams(part);
        const hk::ParameterStore& store = built != nullptr ? *built : fallback;
        const double fs = engine->engine.sampleRate();
        const hk::KeyVoicing voicing = store.voicingSnapshot();
        hk::DesignParams design = hk::ModelBuilder::designParams(store);
        design.voicing = voicing.neutral() ? nullptr : &voicing;
        hk::HammerSimulator hammer(fs);
        hk::KeyModel model;
        hk::buildKeyModel(model, key, design, hk::ModelBuilder::stringParams(store), fs, hammer);

        // A mezzo-forte strike with the patch's felt knobs, as the instrument plays it.
        hk::HammerStrike strike;
        strike.speed = hk::calib::kContactReferenceSpeed;
        strike.stiffnessScale = std::pow(10.0, (store.get(hk::ParamId::HammerHardness) - 0.5) * 1.6);
        strike.exponentOffset = (store.get(hk::ParamId::HammerHardening) - 0.5) * 0.8;
        strike.massScale = store.get(hk::ParamId::HammerMass);
        strike.struckStrings = model.design.stringCount;
        hk::ForcePulse pulse;
        hammer.simulate(model.design, strike, pulse);

        const hk::KeyDesign& d = model.design;
        out->midi = d.midi;
        out->string_count = d.stringCount;
        out->partials = model.partialCount;
        out->frequency_hz = static_cast<float>(d.targetHz);
        out->inharmonicity = static_cast<float>(d.inharmonicity);
        out->length_m = static_cast<float>(d.lengthM);
        out->tension_n = static_cast<float>(d.tensionN);
        out->strike_ratio = static_cast<float>(d.strikeRatio);
        out->hammer_mass_g = static_cast<float>(d.hammer.massKg * d.hammer.massTrim * strike.massScale * 1e3);
        out->contact_ms = static_cast<float>(pulse.firstContactMs);
        out->prompt_t60 = static_cast<float>(model.promptT60);
        out->aftersound_t60 = static_cast<float>(model.aftersoundT60);
        return true;
    } catch (...) {
        return false;
    }
}

}  // extern "C"
