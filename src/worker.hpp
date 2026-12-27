#pragma once
#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include "dma.hpp"
#include "fuser.hpp"
#include "session.hpp"

namespace ac {
double Now(); // seconds, monotonic

// What the menu shows.
struct Report {
    Snapshot snapshot;
    AimTarget target;
    SessionStats stats;
    float rate = 0;
    std::string error;
};

// The DMA thread: connects, attaches to the game, runs the session and feeds the overlay.
class Worker {
public:
    Worker(Fuser& fuser, const std::filesystem::path& runtime, std::string device, const Settings& settings);
    ~Worker();
    void Set(const Settings& settings);
    void Copy(Report& out);
    Actions& Requests() { return actions_; }

private:
    void Run();
    void Play(DmaMemory& memory, mem::Address base);
    void Idle(State state, const std::string& error, int milliseconds);
    void Publish(const Session& session, float rate);
    Settings Current();

    Fuser& fuser_;
    std::filesystem::path runtime_;
    std::string device_;
    std::mutex settingsMutex_, reportMutex_;
    Settings settings_;
    std::unique_ptr<Report> report_ = std::make_unique<Report>();
    Actions actions_;
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

// Read-only check of the DMA path, written to a text file. Returns the process exit code.
int Diagnostic(const std::filesystem::path& runtime, const std::string& device, const std::filesystem::path& log);
} // namespace ac
