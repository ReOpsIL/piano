/**
 * @file hk_engine.h
 * @brief Public C API of the Hammerklavier physical-modelling piano engine.
 *
 * This header is the *only* contract between the C++ synthesis engine and
 * any host (the SwiftUI app, the offline renderer, tests). It is plain C so
 * that Swift can import it directly through the `PianoEngine` module map.
 *
 * Threading model
 * ---------------
 *  - `hk_engine_render` must be called from exactly one real-time audio
 *    thread. It never allocates, locks, or blocks.
 *  - Every other `hk_engine_*` function is safe to call from any thread
 *    (UI thread, MIDI thread, ...). Events are passed to the audio thread
 *    through a lock-free queue; parameters are stored in atomics.
 *  - Parameters that change the physical model (string scaling, hammer felt,
 *    soundboard, ...) trigger an asynchronous rebuild on an internal worker
 *    thread; the new model is swapped in atomically. Notes that are already
 *    sounding keep their old model until they are re-struck from silence.
 *
 * Units
 * -----
 *  - MIDI note numbers 21 (A0) ... 108 (C8). Notes outside are ignored.
 *  - Velocities and pedal positions are normalised to [0, 1].
 *  - Parameter values are in the "natural" unit given by `hk_param_info.unit`.
 */
#ifndef HK_ENGINE_H
#define HK_ENGINE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Lowest / highest playable MIDI note and the number of keys. */
#define HK_FIRST_KEY 21
#define HK_LAST_KEY 108
#define HK_NUM_KEYS 88

/** Maximum number of samples `hk_engine_read_scope` can return. */
#define HK_SCOPE_CAPACITY 8192

/** Opaque engine instance. */
typedef struct hk_engine hk_engine;

/**
 * Instrument engines. The active one is selected by the "instrument" parameter
 * (normally through a preset). Masks below use bit (1 << hk_instrument).
 */
typedef enum hk_instrument {
    HK_INSTRUMENT_ACOUSTIC = 0, /**< Physical-model acoustic piano / harpsichord / fortepiano. */
    HK_INSTRUMENT_ELECTRIC = 1, /**< Electro-mechanical piano (tine or reed, with pickups and amp). */
    HK_INSTRUMENT_ORGAN = 2,    /**< Tonewheel organ with drawbars, percussion, vibrato and rotary speaker. */
    HK_INSTRUMENT_SYNTH = 3,    /**< Subtractive synthesizer. */
    HK_INSTRUMENT_PARTICLES = 4,/**< Granular clouds. */
    HK_INSTRUMENT_MODAL = 5,    /**< Mallets, bells and plucked strings. */
    HK_INSTRUMENT_GUITAR = 6,   /**< Plucked guitars, modelled string by string. */
    HK_INSTRUMENT_DRUMS = 7,    /**< A modelled drum kit and hand percussion, on the General MIDI map. */
    HK_INSTRUMENT_COUNT = 8
} hk_instrument;

/** Bit mask with every instrument set. */
#define HK_INSTRUMENT_MASK_ALL 0xFFu

/** Piano pedals. */
typedef enum hk_pedal {
    HK_PEDAL_SUSTAIN = 0,   /**< Right pedal: lifts all dampers (CC64). */
    HK_PEDAL_SOSTENUTO = 1, /**< Middle pedal: holds dampers of keys down at press time (CC66). */
    HK_PEDAL_SOFT = 2       /**< Left pedal / una corda: shifts the action (CC67). */
} hk_pedal;

/** Bit flags describing a parameter. */
typedef enum hk_param_flags {
    HK_PARAM_FLAG_NONE = 0,
    HK_PARAM_FLAG_LOG = 1u << 0,     /**< UI should use a logarithmic taper. */
    HK_PARAM_FLAG_INTEGER = 1u << 1, /**< Value is quantised to integers. */
    HK_PARAM_FLAG_REBUILD = 1u << 2, /**< Changing it rebuilds the physical model (not instantaneous). */
    HK_PARAM_FLAG_BIPOLAR = 1u << 3, /**< Centre-detented around zero (draw the arc from the middle). */
    HK_PARAM_FLAG_CHOICE = 1u << 4,  /**< Integer index into `choices` (show as segmented control / menu). */
    HK_PARAM_FLAG_TOGGLE = 1u << 5,  /**< On/off switch (0 or 1). */
    HK_PARAM_FLAG_DRAWBAR = 1u << 6, /**< Organ drawbar, integer 0..8 (show as a pull-out drawbar). */
    HK_PARAM_FLAG_HIDDEN = 1u << 7,  /**< Not shown as a control (e.g. "instrument", set by presets). */
    HK_PARAM_FLAG_ADVANCED = 1u << 8 /**< Shown only when its card is switched to advanced. */
} hk_param_flags;

/** Static description of one parameter. All strings have static lifetime. */
typedef struct hk_param_info {
    const char* id;          /**< Stable identifier used for presets, e.g. "hammer_hardness". */
    const char* name;        /**< Short display name, e.g. "Hardness". */
    const char* group;       /**< Display group, e.g. "Hammer". */
    const char* unit;        /**< Display unit ("", "dB", "ct", "Hz", "ms", "s", "x"). */
    const char* description; /**< One-sentence tooltip text. */
    float min_value;
    float max_value;
    float default_value;
    uint32_t flags;          /**< Combination of hk_param_flags. INTEGER, CHOICE and TOGGLE values are rounded by the engine. */
    const char* choices;     /**< For HK_PARAM_FLAG_CHOICE: '|'-separated labels ("Slow|Fast|Stop"), else NULL. */
    uint32_t instruments;    /**< Bit mask (1 << hk_instrument) of the instruments this parameter applies to. */
} hk_param_info;

/**
 * Display group of parameters, in recommended display order. A group is relevant
 * to the instruments in its mask; show only the groups (and parameters) whose
 * mask contains the active instrument.
 */
typedef struct hk_group_info {
    const char* name;      /**< Matches hk_param_info.group. */
    uint32_t instruments;  /**< Bit mask (1 << hk_instrument). */
} hk_group_info;

/**
 * Keyboard parts, each an independent sound. Their roles follow a stage keyboard: Main and Coupled
 * stack, Lower sits below a split, Pedal plays a bass line. A role is only a default for
 * hk_part_settings; key ranges decide what each part actually plays.
 */
typedef enum hk_part {
    HK_PART_MAIN = 0,    /**< Always plays. Its parameters also hold the shared Room and Output. */
    HK_PART_LOWER = 1,   /**< Below the split. Default keys: up to B3. */
    HK_PART_COUPLED = 2, /**< Stacked on Main; Morph crossfades the two. */
    HK_PART_PEDAL = 3,   /**< Bass line. Default keys: up to B2, lowest note only, no pedals. */
    HK_PART_BAND_GUITAR = 4, /**< Played by the band. Keys and patch changes do not reach it. */
    HK_PART_BAND_BASS = 5,   /**< Played by the band. Keys and patch changes do not reach it. */
    HK_PART_BAND_DRUMS = 6,  /**< Played by the band. Keys and patch changes do not reach it. */
    HK_PART_BAND_KEYS = 7,   /**< Played by the band. Keys and patch changes do not reach it. */
    HK_PART_COUNT = 8
} hk_part;

/** How a part is played. Read it with hk_engine_get_part and change what you need. */
typedef struct hk_part_settings {
    bool enabled;           /**< Ignored for Main, which always plays. */
    float level_db;         /**< -60..+6, 0 = unchanged. */
    float pan;              /**< -1 left .. +1 right (balance; centre leaves the stereo image intact). */
    int32_t transpose;      /**< Semitones, -48..+48. */
    int32_t key_low;        /**< Lowest and highest played MIDI note that reach this part. */
    int32_t key_high;
    int32_t velocity_low;   /**< Velocities 1..127 that reach this part. */
    int32_t velocity_high;
    bool receive_pedals;    /**< False: the sustain, sostenuto and soft pedals do not affect this part. */
    bool low_note_priority; /**< Plays only the lowest held note in its range (a bass line). Ignored for Main. */
} hk_part_settings;

/** Monitoring snapshot of one part. */
typedef struct hk_part_status {
    int32_t active_voices;
    int32_t instrument;   /**< hk_instrument selected by the part's parameters. */
    int32_t preset_index; /**< Factory preset last applied to this part, or -1. */
    bool rebuilding;      /**< True while this part's acoustic model is being rebuilt. */
} hk_part_status;

/** Snapshot of the engine state for meters and indicators. */
typedef struct hk_status {
    int32_t active_voices;   /**< Keys whose strings are currently vibrating. */
    float cpu_load;          /**< Smoothed render time / real time, 0..1+ . */
    float peak_left;         /**< Decaying output peak, linear (1.0 = 0 dBFS). */
    float peak_right;
    float sustain_pedal;     /**< Current pedal positions, 0..1. */
    float sostenuto_pedal;
    float soft_pedal;
    uint32_t model_generation; /**< Increments every time a rebuilt model goes live. */
    bool rebuilding;         /**< True while a model rebuild is pending. */
    double sample_rate;
    int32_t instrument;        /**< Active hk_instrument. */
    uint32_t param_generation; /**< Increments whenever any parameter changes (re-read params when it moves). */
    int32_t preset_index;      /**< Last factory preset applied (also via MIDI program change), or -1. */
    float peak_load;           /**< Slowest recent callback as a share of its deadline, 0..1+. Falls over about 1 s. */
    uint32_t missed_deadlines; /**< Callbacks that took longer than their deadline. */
    uint32_t device_overloads; /**< Overloads the audio device reported (hk_engine_report_device_overload). */
    uint32_t shed_voices;      /**< Voices the load guard faded out to protect a deadline. */
    int32_t render_threads;    /**< Threads that can render parts, counting the audio thread. */
} hk_status;

/** One MIDI message of a take, stamped with its frame from the start of the take. */
typedef struct hk_midi_event {
    uint32_t frame;
    uint8_t status;
    uint8_t data1;
    uint8_t data2;
} hk_midi_event;

/** State of the take being recorded. */
typedef struct hk_capture_status {
    bool active;
    uint32_t frames;           /**< Length of the take so far. */
    uint32_t dropped_frames;   /**< Frames lost because the reader fell behind; 0 in a clean take. */
    uint32_t dropped_messages; /**< MIDI messages lost for the same reason. */
} hk_capture_status;

/** State of MIDI playback. */
typedef struct hk_player_status {
    bool playing;
    double position_seconds;
    double length_seconds; /**< Length of the loaded sequence, 0 if none. */
} hk_player_status;

/** Factory preset description. Strings have static lifetime. */
typedef struct hk_preset_info {
    const char* name;
    const char* description;
    const char* category;   /**< Library category, e.g. "Grand Pianos", "Tonewheel Organs". */
    const char* tags;       /**< Comma-separated search tags, e.g. "bright,pop,close". */
    int32_t instrument;     /**< hk_instrument this preset selects. */
    int32_t layers;         /**< Extra parts of a layered patch; 0 for a single sound. */
} hk_preset_info;

/* ------------------------------------------------------------------ */
/* Lifecycle                                                           */
/* ------------------------------------------------------------------ */

/**
 * Creates an engine. Builds the initial piano model synchronously, so this
 * may take a few tens of milliseconds. Never call from the audio thread.
 * @param sample_rate      Output sample rate in Hz (e.g. 44100, 48000, 96000).
 * @param max_block_frames Largest `frames` value that will be passed to render.
 * @return A new engine, or NULL on failure.
 */
hk_engine* hk_engine_create(double sample_rate, int32_t max_block_frames);

/** Destroys an engine. The audio thread must no longer be calling render. */
void hk_engine_destroy(hk_engine* engine);

/** Library version string, e.g. "1.0.0". */
const char* hk_version(void);

/* ------------------------------------------------------------------ */
/* Audio (real-time thread only)                                       */
/* ------------------------------------------------------------------ */

/**
 * Renders `frames` stereo samples into two non-interleaved buffers
 * (overwrites, does not accumulate). Real-time safe.
 */
void hk_engine_render(hk_engine* engine, float* left, float* right, int32_t frames);

/* ------------------------------------------------------------------ */
/* Performance events (any thread)                                     */
/* ------------------------------------------------------------------ */

/** Strikes a key. velocity in (0, 1]; a velocity of 0 is treated as note-off. */
void hk_engine_note_on(hk_engine* engine, int32_t midi_note, float velocity);

/** Releases a key (the damper falls back unless a pedal holds it). */
void hk_engine_note_off(hk_engine* engine, int32_t midi_note);

/** Sets a pedal position in [0, 1] (continuous: half-pedalling is supported). */
void hk_engine_set_pedal(hk_engine* engine, hk_pedal pedal, float value);

/**
 * Feeds raw MIDI 1.0 bytes (one or more complete channel messages; running
 * status is supported). Handles note on/off, program change and CC 1/11/64/66/67/120/123; other
 * messages are ignored. All channels are accepted. Program change N applies factory
 * preset N; CC1 (mod wheel) toggles the organ's rotary speed above/below 64;
 * CC11 (expression) acts as a swell pedal.
 */
void hk_engine_send_midi(hk_engine* engine, const uint8_t* bytes, int32_t length);

/** Releases all keys and pedals and quickly damps every string. */
void hk_engine_all_notes_off(hk_engine* engine);

/**
 * Gives MIDI channel `channel` (1..16) of `hk_engine_send_midi` to a keyboard part (`hk_part`,
 * Main to Pedal): a second keyboard on that channel plays the part across its whole range, and
 * the shared keys stop playing it. -1 gives the channel back to the keys, as every channel is at
 * first. Held notes are released. False if out of range.
 */
bool hk_engine_set_channel_part(hk_engine* engine, int32_t channel, int32_t part);

/** The part MIDI channel `channel` (1..16) plays, or -1 for the keys. */
int32_t hk_engine_get_channel_part(const hk_engine* engine, int32_t channel);

/* ------------------------------------------------------------------ */
/* Parameters (any thread)                                             */
/* ------------------------------------------------------------------ */

/** Number of parameters. Indices are stable within a library version. */
int32_t hk_param_count(void);

/** Fills `out` with the description of parameter `index`. Returns false if out of range. */
bool hk_param_get_info(int32_t index, hk_param_info* out);

/** Returns the index of the parameter with the given id, or -1. */
int32_t hk_param_find(const char* id);

/** Sets a parameter (clamped to its range). */
void hk_engine_set_param(hk_engine* engine, int32_t index, float value);

/** Reads the current value of a parameter. */
float hk_engine_get_param(const hk_engine* engine, int32_t index);

/** Number of display groups. */
int32_t hk_group_count(void);

/** Fills `out` with display group `index` (display order). Returns false if out of range. */
bool hk_group_get_info(int32_t index, hk_group_info* out);

/** Resets Main to its defaults, disables the other parts and sets hk_status.preset_index to -1. */
void hk_engine_reset_params(hk_engine* engine);

/* ------------------------------------------------------------------ */
/* Factory presets (any thread)                                        */
/* ------------------------------------------------------------------ */

int32_t hk_preset_count(void);
bool hk_preset_get_info(int32_t index, hk_preset_info* out);

/**
 * Applies a preset as a complete patch: Main takes its parameters, the other parts return to their
 * role defaults, and a layered preset then sets up its own parts. Changes between instruments leave
 * the outgoing sound and its effect tails to ring out. A layered preset builds parts it needs for
 * the first time, which takes a few hundred milliseconds each, so call this off the main thread.
 */
bool hk_engine_apply_preset(hk_engine* engine, int32_t index);

/* ------------------------------------------------------------------ */
/* Parts                                                               */
/* ------------------------------------------------------------------ */

/**
 * Changes how a part is played. The first time a part is enabled this builds it, which takes a
 * few tens of milliseconds, so never call this from the audio thread.
 */
bool hk_engine_set_part(hk_engine* engine, hk_part part, const hk_part_settings* settings);
bool hk_engine_get_part(const hk_engine* engine, hk_part part, hk_part_settings* out);
void hk_engine_get_part_status(const hk_engine* engine, hk_part part, hk_part_status* out);

/** Sets a parameter of one part, building the part if needed. Room and Output are read from Main only. */
void hk_engine_set_part_param(hk_engine* engine, hk_part part, int32_t index, float value);
float hk_engine_get_part_param(const hk_engine* engine, hk_part part, int32_t index);

/** Applies a preset to one part, leaving the other parts as they are. Builds the part if needed. */
bool hk_engine_apply_part_preset(hk_engine* engine, hk_part part, int32_t index);

/**
 * Balance of Main and Coupled: 0 Main only, 0.5 both at full level (default), 1 Coupled only.
 * Has no effect while Coupled is disabled. Also driven by MIDI CC 16.
 */
void hk_engine_set_morph(hk_engine* engine, float value);
float hk_engine_get_morph(const hk_engine* engine);

/* ------------------------------------------------------------------ */
/* Recording (any thread except audio)                                 */
/* ------------------------------------------------------------------ */

/**
 * Starts a take of the final output and the performance. While it runs, call the read functions
 * several times a second: if the reader falls behind, data is dropped and counted, never waited
 * for, so recording cannot disturb the sound. The first call allocates.
 */
void hk_engine_capture_start(hk_engine* engine);
void hk_engine_capture_stop(hk_engine* engine);
void hk_engine_capture_get_status(const hk_engine* engine, hk_capture_status* out);

/** Copies up to `max_frames` recorded frames. One reader only. @return Frames copied. */
int32_t hk_engine_capture_read_audio(hk_engine* engine, float* left, float* right, int32_t max_frames);
/** Copies up to `max_events` recorded messages. One reader only. @return Messages copied. */
int32_t hk_engine_capture_read_midi(hk_engine* engine, hk_midi_event* out, int32_t max_events);

/**
 * Encodes messages as a Standard MIDI File.
 * @return The size of the file in bytes. Nothing is written unless `capacity` is large enough, so
 *         call once with NULL to learn the size.
 */
int32_t hk_midi_file_encode(const hk_midi_event* events, int32_t count, double sample_rate,
                            uint8_t* out, int32_t capacity);

/**
 * The same, for a take played to the click at `bpm` from the first beat of a bar of
 * `beats_per_bar`: the file keeps that tempo and meter, so it can be written as a score.
 */
int32_t hk_midi_file_encode_in_time(const hk_midi_event* events, int32_t count, double sample_rate, double bpm,
                                    int32_t beats_per_bar, uint8_t* out, int32_t capacity);

/** A note of a MIDI file, for a score. */
typedef struct hk_score_note {
    double beat;        /**< Quarter notes from the start. */
    double length;      /**< Quarter notes. */
    double seconds;     /**< When it sounds, by the file's tempo map. */
    int32_t midi;
    int32_t velocity;
    int32_t track;
    int32_t channel;
} hk_score_note;

/** A tempo of a file's tempo map. */
typedef struct hk_score_tempo {
    double beat;
    double seconds;
    double bpm;
} hk_score_tempo;

typedef struct hk_score_info {
    int32_t note_count;
    bool has_tempo;            /**< The file sets a tempo. Without one there is no beat to write it on. */
    bool has_meter;
    int32_t numerator, denominator;  /**< The first time signature, 4/4 if none. */
    bool has_key;
    bool minor;
    int32_t fifths;            /**< The first key signature: sharps, or flats when negative. */
    double length_beats;
    int32_t tempo_count;       /**< Entries of `tempos` used; a longer map is cut short. */
    hk_score_tempo tempos[64];
} hk_score_info;

/**
 * Reads a Standard MIDI File as a score: its notes in beats, in order of their start, and its tempo,
 * meter and key. Returns the number of notes, writing up to `capacity`, or -1 if it is not a MIDI
 * file. Any thread; needs no engine.
 */
int32_t hk_midi_file_read_score(const uint8_t* bytes, int32_t length, hk_score_note* notes, int32_t capacity,
                                hk_score_info* info);

/* ------------------------------------------------------------------ */
/* MIDI playback (any thread except audio)                             */
/* ------------------------------------------------------------------ */

/**
 * Loads a Standard MIDI File, format 0 or 1. A track holding the text event `hk:part=NAME` (main,
 * lower, coupled, pedal, band-guitar, band-bass, band-drums, band-keys) is played by that part
 * alone, whatever its key range, if the part is on; other tracks go through the keys as played.
 * @return False if it cannot be read.
 */
bool hk_engine_player_load(hk_engine* engine, const uint8_t* bytes, int32_t length);
/** Plays from the start, through the same path as live playing, so it can itself be recorded. */
void hk_engine_player_play(hk_engine* engine);
/** Stops and releases every note and pedal the sequence was holding. */
void hk_engine_player_stop(hk_engine* engine);
void hk_engine_player_get_status(const hk_engine* engine, hk_player_status* out);
/** Playback speed, 0.25..2 (1 as recorded). The notes keep their pitch. */
void hk_engine_player_set_speed(hk_engine* engine, float speed);
/**
 * Plays from `start_seconds` to `end_seconds` round and round, starting there; position_seconds
 * stays in the sequence's time. Off, or a section under a quarter of a second, plays it all once.
 */
void hk_engine_player_set_loop(hk_engine* engine, bool on, double start_seconds, double end_seconds);
/**
 * The practice click, on every beat of the tempo, the first of each bar higher. It is never in a
 * take. While a sequence plays it counts from the sequence's start, at its speed; a take recorded
 * with it on starts on a bar, so the two keep time. `level` 0..1.
 */
void hk_engine_set_metronome(hk_engine* engine, bool on, float level, int32_t beats_per_bar);

/* ------------------------------------------------------------------ */
/* Monitoring (any thread, lock-free, values may be a few ms old)      */
/* ------------------------------------------------------------------ */

void hk_engine_get_status(const hk_engine* engine, hk_status* out);

/** Records an overload reported by the audio device. Safe from any thread, including the HAL's. */
void hk_engine_report_device_overload(hk_engine* engine);
/** Zeroes missed_deadlines, device_overloads and shed_voices. */
void hk_engine_reset_health(hk_engine* engine);
/**
 * Starts `count` helper threads that render parts on other cores when two or more parts are
 * sounding. Call once, before audio starts. `callback_seconds` is the audio buffer length.
 */
void hk_engine_start_render_workers(hk_engine* engine, int32_t count, double callback_seconds);
/**
 * Has the helpers join the audio device's workgroup (an os_workgroup_t, or NULL to leave), which
 * gives them the audio thread's deadline and cores. The engine retains it; the caller keeps its own.
 */
void hk_engine_set_render_workgroup(hk_engine* engine, void* workgroup);
/** Looper commands. */
typedef enum hk_loop_command {
    HK_LOOP_NEXT = 1,  /**< The main button: arm, close the loop, overdub, or play again. */
    HK_LOOP_STOP = 2,  /**< Stops playing and keeps the loop. */
    HK_LOOP_CLEAR = 3  /**< Throws the loop away. */
} hk_loop_command;

/** What the looper is doing. */
typedef enum hk_loop_state {
    HK_LOOP_EMPTY = 0,
    HK_LOOP_ARMED = 1,       /**< Waiting for the first note. */
    HK_LOOP_RECORDING = 2,
    HK_LOOP_PLAYING = 3,
    HK_LOOP_OVERDUBBING = 4,
    HK_LOOP_STOPPED = 5
} hk_loop_state;

typedef struct hk_loop_status {
    int32_t state;           /**< hk_loop_state. */
    double position_seconds;
    double length_seconds;
} hk_loop_status;

/** Sends a command to the looper. Safe from any thread. */
void hk_engine_loop_command(hk_engine* engine, hk_loop_command command);
void hk_engine_loop_get_status(const hk_engine* engine, hk_loop_status* out);

/* ---- The backing band ------------------------------------------------------------------------ */

/** What a backing band plays by. Read a table with the functions below. */
typedef struct hk_band_style_info {
    const char* name;
    const char* family;        /**< "Jazz", "Blues" or "Folk & Spanish". */
    const char* description;
    float tempo;               /**< Beats per minute it sits best at. */
    float swing;               /**< 0.5 straight .. 0.67 a triplet swing. */
    int32_t beats_per_bar;
    bool has_bass;             /**< False when the guitar's thumb is the bass. */
    const char* guitar_preset; /**< The factory patches it is usually heard with. */
    const char* bass_preset;
    const char* progression;   /**< The progression it is usually heard with. */
    bool has_drums;
    bool has_keys;
    const char* drum_preset;
    const char* keys_preset;
} hk_band_style_info;

typedef struct hk_band_progression_info {
    const char* name;
    const char* family;
    const char* chart;         /**< Usually in C or A minor. */
    const char* style;         /**< The style it sits best in. */
} hk_band_progression_info;

/** Who plays the tune, on the band's keys part. */
typedef enum hk_band_lead {
    HK_BAND_LEAD_OFF = 0,        /**< The keys comp, as always. */
    HK_BAND_LEAD_TWO_HANDS = 1,  /**< A pianist: the tune and solos in the right hand, shells in the left. */
    HK_BAND_LEAD_LINE = 2,       /**< One line and nothing under it, as vibes or a guitar would play. */
} hk_band_lead;

typedef struct hk_band_settings {
    int32_t style;
    float tempo;
    float swing;               /**< 0.5..0.75, or negative for the style's own. */
    float busy;                /**< 0 sparse .. 1 busy. */
    float feel;                /**< 0 exact .. 1 loose. */
    bool follow_left_hand;     /**< Keys up to split_midi set the chord instead of sounding. */
    int32_t split_midi;
    uint32_t muted;            /**< A bit per player: guitar, bass, drums, piano. */
    int32_t loop_first;        /**< Bars of the chart to go round, from 0, or -1 for all of it. */
    int32_t loop_last;
    int32_t count_in;          /**< Bars of clicks first, 0..4. */
    int32_t choruses;          /**< Times through before it ends itself, or 0 to go on. */
    int32_t comp_voicing;      /**< A comping lesson (hk_comp_voicing), or HK_COMP_OFF. */
    int32_t comp_rhythm;       /**< Its rhythm (hk_comp_rhythm). */
    int32_t intro;             /**< 0 straight in, 1 the chart's last four bars first. */
    int32_t ending;            /**< 0 the home chord, 1 a tag: the last four bars twice more, then it. */
    /**
     * A soloist on the keys part (hk_band_lead): the head on the first time round and, with
     * choruses set, the last; solos between; the head's last bars in a tag.
     */
    int32_t lead;
    uint32_t seed;             /**< Picks the tune and the solos: the same seed plays the same ones. */
} hk_band_settings;

typedef struct hk_band_status {
    bool playing;
    bool ending;               /**< Heading for its last chord. */
    int32_t bar;               /**< Bar of the chart, from 0. */
    int32_t bars;              /**< Bars in the chart. */
    int32_t beat;              /**< Beat of the bar, from 0. */
    int32_t pass;              /**< Times through the chart so far. */
    bool counting_in;
    uint32_t chord_notes;      /**< The chord being played, a bit per pitch class from C (bit 0); 0 if none. */
    int32_t chord_root;        /**< Its root, 0 (C) to 11, or -1. */
    uint32_t scale_notes;      /**< The scale that fits it, as pitch classes; 0 if none. */
} hk_band_status;

int32_t hk_band_style_count(void);
bool hk_band_get_style(int32_t index, hk_band_style_info* out);
int32_t hk_band_progression_count(void);
bool hk_band_get_progression(int32_t index, hk_band_progression_info* out);

/**
 * Gives the band a chart, such as "Dm7 G7 | Cmaj7 | Cmaj7", moved up by `transpose` semitones.
 * Bars are split by |, and a . holds a chord for a slot. It takes over from the next step.
 * @return False, changing nothing, if a chord cannot be read.
 */
bool hk_engine_band_set_chart(hk_engine* engine, const char* text, int32_t transpose);
/** Copies the chart as printed, in its key, with a terminating zero. Returns the full length. */
int32_t hk_engine_band_get_chart(const hk_engine* engine, char* out, int32_t capacity);
/** A new style waits for the next bar; the rest apply straight away. Safe from any thread. */
void hk_engine_band_set_settings(hk_engine* engine, const hk_band_settings* settings);
/** Starts now, on the shared clock. Control thread: it may build the band's parts. */
void hk_engine_band_play(hk_engine* engine);
/** Plays a last chord at the next bar, and stops. Safe from any thread. */
void hk_engine_band_end(hk_engine* engine);
/** Stops at once. Safe from any thread. */
void hk_engine_band_stop(hk_engine* engine);
void hk_engine_band_get_status(const hk_engine* engine, hk_band_status* out);
/**
 * Balance between the band and the keyboard parts, -1..1, 0 = as set. Above 0 the keyboard parts
 * give way (by up to 30 dB at 1) while the band plays; below 0 the band gives way. Not part of any
 * patch. Safe from any thread.
 */
void hk_engine_band_set_balance(hk_engine* engine, float balance);
float hk_engine_band_get_balance(const hk_engine* engine);

/* ---- Learning to comp -------------------------------------------------------------------------- */

/**
 * A comping lesson: the band plans what a pianist would play on each chord of the chart, a couple
 * of bars ahead. With the band's piano playing (not muted) it plays exactly that; muted, the keys
 * you play are judged against it. Each voicing moves as little as it can from the one before.
 */
typedef enum hk_comp_voicing {
    HK_COMP_OFF = 0,
    HK_COMP_SHELLS = 1,       /**< Root, third and seventh. */
    HK_COMP_GUIDE_TONES = 2,  /**< The third and seventh alone. */
    HK_COMP_THREE_NOTE = 3,   /**< Third, seventh and a colour. */
    HK_COMP_ROOTLESS = 4,     /**< Four notes, without the root. */
    HK_COMP_TRIADS = 5,       /**< Three-note chords and their inversions. */
} hk_comp_voicing;

typedef enum hk_comp_rhythm {
    HK_COMP_ON_THE_CHANGE = 0,  /**< Each new chord, and each bar, held. */
    HK_COMP_CHARLESTON = 1,     /**< One, and the and of two. */
    HK_COMP_ANTICIPATE = 2,     /**< Each new chord half a beat early. */
    HK_COMP_TWO_AND_FOUR = 3,   /**< Short chords on the backbeat. */
} hk_comp_rhythm;

typedef enum hk_comp_grade {
    HK_COMP_COMING = 0,       /**< Not yet judged. */
    HK_COMP_RIGHT = 1,        /**< The keys shown. */
    HK_COMP_RIGHT_NOTES = 2,  /**< The notes shown, in another octave or order. */
    HK_COMP_CLOSE = 3,        /**< One note missing or wrong. */
    HK_COMP_WRONG = 4,
    HK_COMP_MISSED = 5,       /**< Yours to play, and not played. */
    HK_COMP_PASSED = 6,       /**< The band played it: not judged. */
} hk_comp_grade;

/** One hit of a lesson. Times are the band's beats from its first downbeat. */
typedef struct hk_comp_hit {
    double at;                 /**< When it is due. */
    float length;              /**< Beats. */
    double chord_at;           /**< Where its chord begins (after the hit, for a push). */
    int32_t notes[4];          /**< MIDI notes, lowest first. */
    int32_t count;
    int32_t played[6];         /**< The keys you struck for it. */
    int32_t played_count;
    int32_t chord_root;        /**< 0 (C) to 11. */
    uint32_t chord_notes;      /**< A bit per pitch class from C. */
    char name[16];             /**< The chord as the chart prints it. */
    bool pushed;               /**< Half a beat ahead of its chord. */
    bool fresh;                /**< The first hit of a new chord. */
    int32_t grade;             /**< hk_comp_grade. */
    float timing_ms;           /**< Your first key against when it was due; negative is early. */
} hk_comp_hit;

typedef struct hk_comp_status {
    double beat;               /**< Now, in the band's beats, when the list was made. */
    float tempo;               /**< Beats per minute, to move on from `beat` smoothly. */
    double bar_start;          /**< Where a bar began: bar lines fall every beats_per_bar from it. */
    int32_t beats_per_bar;
    int32_t judged, right, on_time;                 /**< This time round, so far. */
    int32_t last_judged, last_right, last_on_time;  /**< The time round before. */
} hk_comp_status;

/**
 * The lesson's hits from a little behind now to a couple of bars ahead, oldest first. Returns how
 * many were written; 0 with no lesson or the band stopped. Any thread.
 */
int32_t hk_engine_comp_get_hits(const hk_engine* engine, hk_comp_hit* out, int32_t capacity, hk_comp_status* status);

/** A chord of the band's chart, to look at before Play. */
typedef struct hk_chart_chord {
    int32_t bar;           /**< Bar of the chart, from 0. */
    float position;        /**< How far through the bar it starts, 0..1. */
    char name[16];         /**< As printed, in the chart's key. */
    int32_t root;          /**< 0 (C) to 11. */
    uint32_t chord_notes;  /**< A bit per pitch class from C, with the bass of a slash chord. */
    uint32_t scale_notes;  /**< The scale that fits it, as pitch classes. */
    int32_t notes[4];      /**< The keys a lesson in the asked voicing plays it on, lowest first. */
    int32_t count;         /**< 0 for HK_COMP_OFF. */
} hk_chart_chord;

/**
 * The chart's chords in order, each voiced as a comping lesson in `voicing` (hk_comp_voicing)
 * first plays it, starting from `first_bar` (0, or a loop's first bar). Returns how many chords the
 * chart has. Control thread.
 */
int32_t hk_engine_band_get_chart_chords(const hk_engine* engine, int32_t voicing, int32_t first_bar,
                                        hk_chart_chord* out, int32_t capacity);

/* ---- Dream: slow music that plays itself -------------------------------------------------------- */

/** A mood: what a dream plays with, and in what mode. */
typedef struct hk_dream_mood_info {
    const char* name;
    const char* description;
    const char* tradition;  /**< Where its music comes from ("Hindustani raga"); "" for the first moods. */
    const char* cycle;      /**< Its drum cycle ("Keherwa, 8 beats"), or "". */
    int32_t temperament;    /**< The tuning its parts are given, an index of the temperament parameter; 0 for theirs. */
    bool still;             /**< Drone music: no chord changes, and home never wanders. */
} hk_dream_mood_info;

typedef struct hk_dream_settings {
    int32_t mood;        /**< Applies from the next play. */
    int32_t key;         /**< Home, 0 (C) to 11. A change waits for the next chord. */
    float density;       /**< 0 sparse .. 1 fuller. */
    float minutes;       /**< Fades out and stops after this long; 0 goes on. */
    uint32_t seed;       /**< The same seed and settings play the same piece. Applies from the next play. */
    float a4_hz;         /**< Tuning of the dream's parts, 415..466; 440 is concert pitch. */
    float beat_hz;       /**< A binaural beat between the ears (headphones), or 0 for none. */
    uint32_t listen;     /**< hk_dream_listen flags: how it answers the player at the keyboard. */
    int32_t scale;       /**< A scale (hk_dream_get_scale) in place of the mood's own; 0 keeps them. Waits for a chord. */
} hk_dream_settings;

/** How a dream answers the player at the keyboard; each is a flag of its own. */
typedef enum hk_dream_listen {
    HK_DREAM_MAKE_ROOM = 1 << 0,      /**< Its phrases and sparkles step back while you play. */
    HK_DREAM_WAIT_FOR_ME = 1 << 1,    /**< The chord holds while you play. */
    HK_DREAM_FOLLOW_CHORDS = 1 << 2,  /**< A chord of the key you hold becomes its chord. */
    HK_DREAM_ECHO_ME = 1 << 3,        /**< A phrase you play comes back in its loops. */
    HK_DREAM_RIGHT_NOTES = 1 << 4     /**< Every key plays a note of its scale. */
} hk_dream_listen;

typedef struct hk_dream_status {
    bool playing;
    bool ending;         /**< Fading out. */
    double seconds;      /**< Since it started. */
    float level;         /**< 1 while playing, falling to 0 through the fade. */
    uint32_t chord_notes; /**< The chord, a bit per pitch class from C (bit 0); 0 if none. */
    int32_t chord_root;  /**< 0 (C) to 11, or -1. */
    uint32_t scale_notes; /**< The mode in its key, as pitch classes; 0 if not playing. */
    int32_t home;        /**< Home now, 0 (C) to 11: it wanders to a neighbouring key and back. -1 if stopped. */
    float breath;        /**< In a mood that breathes, how full the lungs are, 0..1; -1 otherwise. */
    int32_t mode;        /**< Which of its mood's two modes this piece plays in, 0 or 1. */
} hk_dream_status;

/** A scale a dream can play in place of its mood's own: the Western and jazz scales. */
typedef struct hk_dream_scale_info {
    const char* name;
    const char* family;   /**< "Major and its modes", "Minor", "Pentatonic and blues", "Jazz"; "" for the mood's own. */
    uint32_t notes;       /**< Its notes as semitones above home, a bit each (bit 0 is home); 0 for the mood's own. */
} hk_dream_scale_info;

int32_t hk_dream_scale_count(void);
bool hk_dream_get_scale(int32_t index, hk_dream_scale_info* out);

/** One step of the scale a dream plays, at its true pitch. */
typedef struct hk_dream_degree {
    int32_t semitones;   /**< Above home, as a keyboard has it (0..12). */
    float cents;         /**< Above home as tuned: Rast's third is 350. */
    float down_cents;    /**< Coming down through it; equal to `cents` unless the step changes. */
    bool skipped;        /**< Left out of the phrases (a five-note scale). */
    bool dwell;          /**< A note the phrases rest on. */
} hk_dream_degree;

/**
 * The seven steps of `mood`'s mode `mode` (0 or 1), or of `scale` when it is not 0, with the mood's
 * tuning. Returns how many were written. Any thread.
 */
int32_t hk_dream_get_degrees(int32_t mood, int32_t mode, int32_t scale, hk_dream_degree* out, int32_t capacity);

int32_t hk_dream_mood_count(void);
bool hk_dream_get_mood(int32_t index, hk_dream_mood_info* out);
/**
 * What a piece of a mood is made of, such as "Midnight Felt, Velvet Pad and Tiny Chimes, in rain
 * on the roof", with a terminating zero. Returns the full length.
 */
int32_t hk_dream_describe(int32_t mood, uint32_t seed, char* out, int32_t capacity);
/** What a dream plays: a note of one of its voices, or a chord. */
typedef enum hk_dream_event_kind {
    HK_DREAM_PHRASE = 0,
    HK_DREAM_PAD = 1,
    HK_DREAM_DRONE = 2,
    HK_DREAM_GLINT = 3,
    HK_DREAM_CHORD = 4,
    HK_DREAM_STROKE = 5    /**< A stroke of a Rhythm voice's cycle (hand drums); listed after all the rest. */
} hk_dream_event_kind;

typedef struct hk_dream_event {
    double at;             /**< Seconds on the dream's clock (hk_dream_status.seconds). */
    float length;          /**< Seconds it sounds; for a chord, until the next one. */
    float certainty;       /**< 1 will play as shown; less, it may yet change or not come. */
    uint32_t chord_notes;  /**< A chord's notes, a bit per pitch class from C. */
    int32_t midi;          /**< A note's MIDI number, or a chord's root, 0 (C) to 11. */
    int32_t voice;         /**< 0..3. */
    int32_t kind;          /**< hk_dream_event_kind. */
    bool yours;            /**< A phrase the player played, coming back. */
} hk_dream_event;

/**
 * What the dream is playing and will play in the next 24 seconds, so it can be drawn ahead and
 * played along with. Any thread. `now_seconds` receives the dream's clock when the list was made.
 * @return How many events were written.
 */
int32_t hk_engine_dream_get_events(const hk_engine* engine, hk_dream_event* out, int32_t capacity, double* now_seconds);
/** Safe from any thread. */
void hk_engine_dream_set_settings(hk_engine* engine, const hk_dream_settings* settings);
/** Starts a new piece on the band's parts, stopping the band. Control thread: it sets up the parts. */
void hk_engine_dream_play(hk_engine* engine);
/** Fades out over `seconds`, then stops. Safe from any thread. */
void hk_engine_dream_end(hk_engine* engine, float seconds);
/** Stops at once. Safe from any thread. */
void hk_engine_dream_stop(hk_engine* engine);
void hk_engine_dream_get_status(const hk_engine* engine, hk_dream_status* out);

/**
 * Offline use only, on an engine of its own that no audio thread renders: builds every part's
 * model now, so what is rendered next has its sounds from the first sample. Used to render a
 * dream to a file, after hk_engine_dream_play.
 */
void hk_engine_rebuild_now(hk_engine* engine);

/** Turns the load guard on or off: near a deadline it fades the quietest voices instead of clicking. */
void hk_engine_set_load_guard(hk_engine* engine, bool enabled);

/**
 * Per-key visual state for HK_NUM_KEYS keys (index 0 = A0).
 * @param levels  Receives the vibration level of each key, 0..1 (perceptual scale). May be NULL.
 * @param held    Receives 1 if the key is physically held down, else 0. May be NULL.
 * @param count   Number of entries available in the arrays (normally HK_NUM_KEYS).
 * @return Number of entries written.
 */
int32_t hk_engine_get_key_states(const hk_engine* engine, float* levels, uint8_t* held, int32_t count);

/**
 * Copies the most recent `count` mono output samples (oldest first) for
 * oscilloscopes / spectrum analysers. count is clamped to HK_SCOPE_CAPACITY.
 * @return Number of samples written.
 */
int32_t hk_engine_read_scope(const hk_engine* engine, float* out, int32_t count);

/* ------------------------------------------------------------------ */
/* Key voicing (acoustic piano; any thread except audio)               */
/* ------------------------------------------------------------------ */

/**
 * A piano's patch can be voiced key by key, as a technician does: for each quantity (level,
 * hardness, sustain, tuning...) an amount per key, -1 ... 1, with 0 leaving the key exactly as the
 * patch's knobs make it. The amounts are relative to the knobs. Applying a factory preset or
 * resetting a part clears them. Changing them rebuilds the key models (tens of milliseconds).
 */
typedef struct hk_voicing_info {
    const char* id;          /**< Stable identifier, e.g. "hardness". */
    const char* name;        /**< Display name. */
    const char* group;       /**< "Output", "Hammer", "Strings" or "Action". */
    const char* unit;        /**< Unit of the values below ("dB", "ct", "x", ...). */
    const char* description;
    float low_value;         /**< Value at amount -1. */
    float neutral_value;     /**< Value at amount 0. */
    float high_value;        /**< Value at amount 1. */
    uint32_t flags;          /**< HK_PARAM_FLAG_LOG for multipliers (geometric between the values). */
} hk_voicing_info;

/** Number of voicing quantities. */
int32_t hk_voicing_count(void);

/** Fills `out` with voicing quantity `index`. Returns false if out of range. */
bool hk_voicing_get_info(int32_t index, hk_voicing_info* out);

/** The value (in hk_voicing_info.unit) that `amount` (-1 ... 1) of quantity `index` stands for. */
float hk_voicing_value(int32_t index, float amount);

/** Sets one quantity's amounts for keys 0 ... count-1 (index 0 = A0) of a part, building the part if needed. */
void hk_engine_set_part_voicing(hk_engine* engine, hk_part part, int32_t index, const float* amounts, int32_t count);

/** Reads one quantity's amounts of a part (zeros if the part is not built). Returns the number written. */
int32_t hk_engine_get_part_voicing(const hk_engine* engine, hk_part part, int32_t index, float* amounts,
                                   int32_t count);

/** What one key of an acoustic piano part is, physically, with its knobs and voicing. */
typedef struct hk_key_physics {
    int32_t midi;
    int32_t string_count;
    int32_t partials;          /**< Partials below the top of the modelled band. */
    float frequency_hz;        /**< Tuned pitch of partial 1. */
    float inharmonicity;       /**< String stiffness B. */
    float length_m;            /**< Speaking length. */
    float tension_n;           /**< Tension per string. */
    float strike_ratio;        /**< Strike position / speaking length. */
    float hammer_mass_g;       /**< Hammer mass with the Mass knob and voicing. */
    float contact_ms;          /**< Hammer contact time at mezzo-forte. */
    float prompt_t60;          /**< Decay time of the first partial's prompt sound (s). */
    float aftersound_t60;      /**< Decay time of the first partial's aftersound (s). */
} hk_key_physics;

/**
 * Builds key `key` (0 = A0) of a part's piano from its current knobs and voicing and describes it.
 * Takes a few milliseconds: call it off the main thread. Returns false if the arguments are out of range.
 */
bool hk_engine_describe_key(const hk_engine* engine, hk_part part, int32_t key, hk_key_physics* out);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* HK_ENGINE_H */
