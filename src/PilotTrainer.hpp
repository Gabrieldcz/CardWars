#pragma once
#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "DeckLibrary.hpp"

namespace cw {

enum class TrainCpuMode { Eco = 0, Balanced = 1, Max = 2 };

struct PilotTrainStats {
    bool running = false;
    TrainCpuMode cpuMode = TrainCpuMode::Balanced;
    int threads = 0;
    int generation = 0;
    long long iterations = 0;
    long long totalGames = 0;
    double gamesPerSec = 0.0;
    double vsChampionRate = 0.5;
    double vsPlainRate = 0.0;
    double valueLoss = 0.0;
    std::size_t ramMb = 0;
    std::string status = "Pronto para treinar";
};

// RAM-accelerated self-play + evolving-opponent trainer for CardWarsAuto.exe.
// Trades abundant free RAM (up to ~1.3 GB) for massive sample efficiency via:
//   1. Giant PolicyReplayBuffer (200k search-distilled DAgger decisions replayed every iteration with zero game sim CPU)
//   2. Giant ValueReplayBuffer (2M board positions, 384 mini-batch Adam steps/iter)
//   3. Early-stopping duplicate-deal evaluation & lowerThreadPriority() so Windows stays responsive.
class PilotTrainer {
public:
    struct Buffers;

    PilotTrainer();
    ~PilotTrainer();

    PilotTrainer(const PilotTrainer&) = delete;
    PilotTrainer& operator=(const PilotTrainer&) = delete;

    void loadSaved(const std::filesystem::path& dataDir);
    void start(const std::filesystem::path& dataDir, std::vector<BuiltDeck> decks, TrainCpuMode cpuMode);
    void requestStop();   // non-blocking for UI thread
    void stop();          // blocking join (safe: cancels all workers within milliseconds)
    void releaseRam();
    void resetWeights(const std::filesystem::path& dataDir);

    bool running() const { return running_.load(); }
    bool stopping() const { return stopRequested_.load() && running_.load(); }
    PilotTrainStats stats() const;

private:
    void runLoop(std::filesystem::path dataDir, std::vector<BuiltDeck> decks, TrainCpuMode cpuMode);
    void updateStats(const PilotTrainStats& next);

    mutable std::mutex statsMutex_;
    PilotTrainStats stats_;
    std::unique_ptr<Buffers> buffers_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stopRequested_{false};
    std::thread worker_;
};

} // namespace cw
