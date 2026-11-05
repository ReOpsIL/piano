/**
 * @file ModelBuilder.h
 * @brief Worker thread that rebuilds the piano model when structural parameters change.
 *
 * Building the 88 key models (unison eigen-solves, hammer stiffness fitting)
 * or the soundboard IR takes tens of milliseconds — far too long for the
 * audio thread. The builder polls the parameter store's generation counters,
 * debounces bursts of changes (e.g. while a knob is being dragged), builds new
 * immutable objects and publishes them through ObjectExchange.
 */
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>

#include "core/ObjectExchange.h"
#include "core/Parameters.h"
#include "model/Hammer.h"
#include "model/KeyModel.h"
#include "model/Soundboard.h"

namespace hk {

class ModelBuilder {
public:
    ModelBuilder(const ParameterStore& params, double sampleRate, size_t blockSize);
    ~ModelBuilder();

    ModelBuilder(const ModelBuilder&) = delete;
    ModelBuilder& operator=(const ModelBuilder&) = delete;

    /**
     * Builds and returns objects synchronously from the current parameters. Used for the
     * initial model and by offline tools; thread-safe with respect to the worker.
     */
    std::unique_ptr<ModelSet> buildModelsNow();
    std::unique_ptr<SoundboardResponse> buildSoundboardNow();

    /** Starts the background worker. */
    void start();

    /** Audio-thread side of the hand-off. */
    ObjectExchange<ModelSet>& models() noexcept { return models_; }
    ObjectExchange<SoundboardResponse>& soundboard() noexcept { return soundboard_; }

    /** True while a parameter change is waiting to be (or being) built. */
    bool rebuilding() const noexcept { return rebuilding_.load(std::memory_order_relaxed); }

    /** Snapshot of the structural parameters from the store. */
    static DesignParams designParams(const ParameterStore& p) noexcept;
    static StringParams stringParams(const ParameterStore& p) noexcept;
    static SoundboardParams soundboardParams(const ParameterStore& p) noexcept;

private:
    void run();

    const ParameterStore& params_;
    double sampleRate_;
    size_t blockSize_;
    HammerSimulator hammerSim_;
    ObjectExchange<ModelSet> models_;
    ObjectExchange<SoundboardResponse> soundboard_;

    uint32_t builtModelGeneration_ = 0;
    uint32_t builtBoardGeneration_ = 0;
    uint32_t nextModelId_ = 1;

    std::mutex buildMutex_;  ///< Serialises builds (worker vs. synchronous offline rebuilds).
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stop_ = false;
    std::atomic<bool> rebuilding_{false};
};

}  // namespace hk
