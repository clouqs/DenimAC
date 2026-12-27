#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <filesystem>
#include <string>
#include <vector>
#include "aim.hpp"
#include "settings.hpp"

namespace ac {
struct OverlayFrame {
    EspSettings esp;
    AimSettings aim;
    AimTarget target;
    bool calibration = false;
    Snapshot snapshot; // last: only the used part is copied
};

enum class FuserStatus : LONG { Starting, Exclusive, Borderless, Restoring, Stopped, Failed };

// Shared memory between the application and the overlay process.
struct FuserShared {
    volatile LONG sequence, status, error, stop; // sequence is odd while a frame is being written
    DWORD ownerPid;
    LONG exclusive, refreshRate;
    LONG outputWidth, outputHeight, outputMilliHz;
    volatile LONG64 updated; // GetTickCount64 of the last frame
    OverlayFrame frame;
};

// The overlay runs in a second process, as in Spankerfield-DMA-Cpp: exclusive fullscreen needs its
// own foreground window, which clicking on the menu would take away. Same executable, started
// with --fuser.
class Fuser {
public:
    Fuser();
    ~Fuser();
    Fuser(const Fuser&) = delete;
    Fuser& operator=(const Fuser&) = delete;

    bool Start(const std::filesystem::path& executable, const std::wstring& display, const DmaSettings& settings);
    void Stop();
    bool Running() const { return process_ && WaitForSingleObject(process_, 0) == WAIT_TIMEOUT; }
    void Publish(const Snapshot& snapshot, const AimTarget& target, const Settings& settings);
    const FuserShared& Shared() const { return *shared_; }

private:
    std::wstring name_;
    HANDLE mapping_ = nullptr, process_ = nullptr;
    FuserShared* shared_ = nullptr;
};

struct Display { std::wstring name; int width, height; bool primary; };
std::vector<Display> Displays();

// Entry point of the overlay process.
int RunFuser(const wchar_t* mapping, const wchar_t* display);
} // namespace ac
