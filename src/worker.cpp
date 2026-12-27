#include "worker.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

namespace ac {
namespace {
constexpr const char* Process = "ac_client.exe";

// Holds the sample rate without spinning a core: the default Windows timer is too coarse.
class Pacer {
    HANDLE timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    double next_ = 0;
public:
    ~Pacer() { if (timer_) CloseHandle(timer_); }
    void Wait(int rate) {
        if (rate <= 0) return;
        const double period = 1.0 / rate, now = Now();
        next_ = std::max(next_ + period, now); // no catching up after a slow sample
        if (next_ - now < 0.0001) return;
        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>((next_ - now) * 1e7);
        if (timer_ && SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer_, 100);
        else Sleep(1);
    }
};
} // namespace

double Now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

Worker::Worker(Fuser& fuser, const std::filesystem::path& runtime, std::string device, const Settings& settings)
    : fuser_(fuser), runtime_(runtime), device_(std::move(device)), settings_(settings), thread_([this] { Run(); }) {}

Worker::~Worker() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
}

void Worker::Set(const Settings& settings) {
    std::lock_guard lock(settingsMutex_);
    settings_ = settings;
}

Settings Worker::Current() {
    std::lock_guard lock(settingsMutex_);
    return settings_;
}

void Worker::Copy(Report& out) {
    std::lock_guard lock(reportMutex_);
    std::memcpy(static_cast<void*>(&out.snapshot), &report_->snapshot, report_->snapshot.UsedBytes());
    out.target = report_->target;
    out.stats = report_->stats;
    out.rate = report_->rate;
    out.error = report_->error;
}

void Worker::Publish(const Session& session, float rate) {
    fuser_.Publish(session.View(), session.Target(), Current());
    std::lock_guard lock(reportMutex_);
    std::memcpy(static_cast<void*>(&report_->snapshot), &session.View(), session.View().UsedBytes());
    report_->target = session.Target();
    report_->stats = session.Stats();
    report_->rate = rate;
    report_->error.clear();
}

void Worker::Idle(State state, const std::string& error, int milliseconds) {
    actions_.Clear();
    {
        std::lock_guard lock(reportMutex_);
        report_->snapshot.state = state;
        report_->snapshot.count = 0;
        report_->target = {};
        report_->stats = {};
        report_->rate = 0;
        report_->error = error;
    }
    for (int i = 0; i < milliseconds && !stop_; i += 20) Sleep(20);
}

void Worker::Run() {
    try {
        DmaMemory memory(runtime_);
        while (!stop_) {
            Idle(State::NoDevice, "", 0);
            if (!memory.connect(device_)) { Idle(State::NoDevice, "", 1000); continue; }
            const mem::Address base = memory.attach(Process);
            const Build build = base ? CheckBuild(memory, base) : Build::Unreadable;
            if (build == Build::Unreadable) { Idle(State::NoGame, "", 1000); continue; }
            if (build == Build::Different) { Idle(State::WrongBuild, "", 2000); continue; }
            Play(memory, base);
            memory.detach();
        }
    } catch (const std::exception& e) {
        Idle(State::NoDevice, e.what(), 0);
    }
}

void Worker::Play(DmaMemory& memory, mem::Address base) {
    auto session = std::make_unique<Session>(memory, base);
    Pacer pacer;
    int errors = 0, samples = 0;
    float rate = 0;
    double since = Now();
    while (!stop_ && !session->Stalled(Now())) {
        const Settings settings = Current();
        const State state = session->Tick(settings, actions_, Now());
        if (state == State::ReadError) {
            if (++errors >= 50) break;
            Sleep(10);
            continue;
        }
        errors = 0;
        ++samples;
        const double now = Now();
        if (now - since >= 0.5) {
            rate = static_cast<float>(samples / (now - since));
            samples = 0;
            since = now;
        }
        Publish(*session, rate);
        pacer.Wait(state == State::Ready ? settings.dma.readRate : 20);
    }
    // Leave the game as it was found. Give up after a second: it may already be closed.
    Settings off;
    for (const double limit = Now() + 1; session->NeedsRestore() && Now() < limit;) {
        session->Tick(off, actions_, Now());
        Sleep(5);
    }
}

int Diagnostic(const std::filesystem::path& runtime, const std::string& device, const std::filesystem::path& log) {
    std::ofstream out(log);
    try {
        DmaMemory memory(runtime);
        if (!memory.connect(device)) { out << "DMA connection failed\n"; return 2; }
        const mem::Address base = memory.attach(Process);
        if (!base) { out << "DMA connected, " << Process << " not found\n"; return 3; }
        out << Process << " base: 0x" << std::hex << base << std::dec << '\n';
        const Build build = CheckBuild(memory, base);
        out << "Build: " << (build == Build::Supported ? "1.3.0.2 x86" : build == Build::Different ? "unsupported" : "unreadable") << '\n';
        if (build != Build::Supported) return 4;
        auto session = std::make_unique<Session>(memory, base);
        Settings settings; // writes are off by default
        Actions actions;
        int samples = 0, errors = 0;
        const double begin = Now();
        while (Now() - begin < 3) session->Tick(settings, actions, Now()) == State::ReadError ? ++errors : ++samples;
        const Snapshot& s = session->View();
        out << "State: " << Describe(s.state) << "\nSamples per second: " << samples / (Now() - begin) << "\nRead errors: " << errors
            << "\nMode: " << s.gamemode << "  Game: " << s.width << 'x' << s.height << "  Matrix: " << (s.matrixValid ? "ok" : "invalid")
            << "\nOther players: " << s.count << '\n';
        if (s.Ready()) for (int i = 0; i < s.count; ++i) {
            const Player& p = s.players[i];
            Vec2 at;
            out << "  " << p.name << "  hp " << p.health << "  " << WeaponName(p.gun) << "  (" << p.eye.x << ", " << p.eye.y << ", " << p.eye.z << ")";
            if (Project(s, p.eye, at, true)) out << "  screen " << at.x * s.width << "," << at.y * s.height;
            out << '\n';
        }
        return s.Ready() ? 0 : 5;
    } catch (const std::exception& e) {
        out << e.what() << '\n';
        return 6;
    }
}
} // namespace ac
