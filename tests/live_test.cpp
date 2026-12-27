// The same reader, aim and modifiers as the application, against a real AssaultCube started by this
// test on a hidden desktop of this PC. ReadProcessMemory replaces the DMA device, and only the
// process started here is opened. The user's AssaultCube profile is not used.
//
// live_test <AssaultCube folder> <empty home folder> <output folder>
#include <windows.h>
#include <d3d11.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#include "esp.hpp"
#include "menu.hpp"
#include "../imgui/imgui_impl_dx11.h"

using namespace ac;
namespace fs = std::filesystem;

static int passed = 0, failed = 0;
#define CHECK(x) do { if (x) ++passed; else { ++failed; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

namespace {
constexpr const wchar_t* DesktopName = L"acdma_test";

struct LocalMemory final : mem::Memory {
    HANDLE process = nullptr;
    int writes = 0;
    bool read(std::vector<mem::Read>& items) override {
        bool complete = true;
        for (auto& item : items) {
            SIZE_T done = 0;
            item.ok = ReadProcessMemory(process, reinterpret_cast<void*>(static_cast<std::uintptr_t>(item.address)), item.out, item.size, &done) && done == item.size;
            if (!item.ok) {
                std::memset(item.out, 0, item.size);
                if (item.required) complete = false;
            }
        }
        return complete;
    }
    bool write(mem::Address address, const void* data, std::uint32_t size) override {
        ++writes;
        SIZE_T done = 0;
        return WriteProcessMemory(process, reinterpret_cast<void*>(static_cast<std::uintptr_t>(address)), data, size, &done) && done == size;
    }
};

struct Game {
    HDESK desktop = nullptr;
    HANDLE job = nullptr;
    PROCESS_INFORMATION process{};
    HWND window = nullptr;
    ~Game() {
        if (job) CloseHandle(job); // kills the game
        if (process.hProcess) { WaitForSingleObject(process.hProcess, 3000); CloseHandle(process.hProcess); CloseHandle(process.hThread); }
        if (desktop) CloseDesktop(desktop);
    }
    bool Start(const fs::path& game, const fs::path& home) {
        desktop = CreateDesktopW(DesktopName, nullptr, nullptr, 0, GENERIC_ALL, nullptr);
        job = CreateJobObjectW(nullptr, nullptr);
        if (!desktop || !job) return false;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
        limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof(limit));
        const fs::path exe = game / "bin_win32" / "ac_client.exe";
        std::wstring command = L"\"" + exe.wstring() + L"\" \"--home=" + home.wstring() + L"\" -t0 -w1280 -h720 -v0";
        std::wstring name = DesktopName;
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        startup.lpDesktop = name.data();
        if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED | BELOW_NORMAL_PRIORITY_CLASS,
                            nullptr, game.c_str(), &startup, &process)) return false;
        AssignProcessToJobObject(job, process.hProcess);
        ResumeThread(process.hThread);
        return true;
    }
    bool Alive() const { return WaitForSingleObject(process.hProcess, 0) == WAIT_TIMEOUT; }
    // Keys reach the game only from a thread on the same desktop.
    void Key(int virtualKey, bool down) {
        if (!window) EnumDesktopWindows(desktop, [](HWND w, LPARAM data) -> BOOL {
            wchar_t name[64]{};
            GetClassNameW(w, name, 64);
            if (std::wstring(name).rfind(L"SDL", 0) != 0) return TRUE;
            *reinterpret_cast<HWND*>(data) = w;
            return FALSE;
        }, reinterpret_cast<LPARAM>(&window));
        const UINT scan = MapVirtualKeyW(virtualKey, MAPVK_VK_TO_VSC);
        LPARAM l = 1 | (scan << 16);
        if (!down) l |= (1u << 30) | (1u << 31);
        PostMessageW(window, down ? WM_KEYDOWN : WM_KEYUP, virtualKey, l);
    }
};

struct Live {
    LocalMemory& memory;
    Session session;
    Settings settings;
    Actions actions;
    mem::Address base;
    Live(LocalMemory& m, mem::Address b) : memory(m), session(m, b), base(b) {}
    void Run(int milliseconds) {
        const ULONGLONG end = GetTickCount64() + milliseconds;
        do {
            session.Tick(settings, actions, GetTickCount64() / 1000.0);
            Sleep(2);
        } while (GetTickCount64() < end);
    }
    const Snapshot& View() const { return session.View(); }
    template <typename T> T Value(mem::Address address) { T v{}; memory.get(address, v); return v; }
    template <typename T> void Poke(mem::Address address, const T& v) { memory.write(address, &v, sizeof(v)); }
};

// Offscreen Direct3D target, saved as a 32-bit BMP.
struct Canvas {
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    Canvas() { D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context); }
    ~Canvas() { if (context) context->Release(); if (device) device->Release(); }

    template <typename F> bool Save(const fs::path& file, int width, int height, float fontSize, F draw) {
        D3D11_TEXTURE2D_DESC d{};
        d.Width = width; d.Height = height; d.MipLevels = d.ArraySize = 1;
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_RENDER_TARGET;
        ID3D11Texture2D *texture = nullptr, *staging = nullptr;
        ID3D11RenderTargetView* target = nullptr;
        if (!device || FAILED(device->CreateTexture2D(&d, nullptr, &texture))) return false;
        device->CreateRenderTargetView(texture, nullptr, &target);
        d.BindFlags = 0; d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        device->CreateTexture2D(&d, nullptr, &staging);
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        ApplyStyle();
        io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", fontSize);
        ImGui_ImplDX11_Init(device, context);
        for (int frame = 0; frame < 3; ++frame) { // tab selection settles on the second frame
            io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
            io.DeltaTime = 1.0f / 60;
            ImGui_ImplDX11_NewFrame();
            ImGui::NewFrame();
            draw(io.DisplaySize);
            ImGui::Render();
            const float black[4] = {0, 0, 0, 1};
            context->OMSetRenderTargets(1, &target, nullptr);
            context->ClearRenderTargetView(target, black);
            D3D11_VIEWPORT v{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
            context->RSSetViewports(1, &v);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        }
        context->CopyResource(staging, texture);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        const bool ok = SUCCEEDED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped));
        if (ok) {
            BITMAPFILEHEADER head{};
            BITMAPINFOHEADER info{};
            info.biSize = sizeof(info); info.biWidth = width; info.biHeight = -height; info.biPlanes = 1; info.biBitCount = 32;
            head.bfType = 0x4D42; head.bfOffBits = sizeof(head) + sizeof(info); head.bfSize = head.bfOffBits + width * height * 4;
            std::ofstream out(file, std::ios::binary);
            out.write(reinterpret_cast<const char*>(&head), sizeof(head));
            out.write(reinterpret_cast<const char*>(&info), sizeof(info));
            for (int y = 0; y < height; ++y) out.write(static_cast<const char*>(mapped.pData) + y * mapped.RowPitch, width * 4);
            context->Unmap(staging, 0);
        }
        ImGui_ImplDX11_Shutdown();
        ImGui::DestroyContext();
        target->Release(); staging->Release(); texture->Release();
        return ok;
    }
};

float AngleTo(const Snapshot& s, const Vec3& point) {
    const float x = point.x - s.self.o.x, y = point.y - s.self.o.y, z = point.z - s.self.o.z;
    const float yaw = std::atan2(y, x) * 57.29578f + 90, pitch = std::atan2(z, std::hypot(x, y)) * 57.29578f;
    return std::hypot(std::remainder(yaw - s.self.yaw, 360.0f), pitch - s.self.pitch);
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 4) { std::puts("live_test <AssaultCube folder> <home folder> <output folder>"); return 2; }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const fs::path home = argv[2], out = argv[3];
    fs::create_directories(home / "config" / "autostart");
    fs::create_directories(out);
    std::ofstream(home / "config" / "autostart" / "_veryfirst_test.cfg") << "audio 0\nscreenshottype 2\n";
    // Runs after the game's own start-up: a bot match, bots standing still.
    std::ofstream(home / "config" / "autostart" / "test_match.cfg")
        << "mapstartonce = []\nsleep 3000 [ addOnLoadOnce [ kickallbots; addnbot 4 random good; idlebots 1 ]; mode 8; map ac_desert ] 1\n";

    Game game;
    if (!game.Start(argv[1], home)) { std::printf("Cannot start the game (%lu)\n", GetLastError()); return 3; }
    SetThreadDesktop(game.desktop);
    LocalMemory memory;
    memory.process = game.process.hProcess;
    const mem::Address base = 0x400000;

    // Wait for the map and the bots.
    auto live = std::make_unique<Live>(memory, base);
    const ULONGLONG limit = GetTickCount64() + 60000;
    while (GetTickCount64() < limit && game.Alive() && !(live->View().Ready() && live->View().count >= 4 && live->View().self.Alive())) live->Run(250);
    const Snapshot& s = live->View();
    game.Key(VK_ESCAPE, true); live->Run(100); game.Key(VK_ESCAPE, false); live->Run(500); // first-run menu
    std::printf("State: %s, mode %d, %d players, %dx%d\n", Describe(s.state), s.gamemode, s.count, s.width, s.height);
    CHECK(CheckBuild(memory, base) == Build::Supported);
    CHECK(s.Ready() && s.count >= 4 && s.gamemode == 8 && s.matrixValid);
    if (!s.Ready()) return 1;
    live->Run(1500);
    CHECK(memory.writes == 0); // read-only by default
    for (int i = 0; i < s.count; ++i) {
        const Player& p = s.players[i];
        const Vec3 head = live->Value<Vec3>(p.address + ac1302::player::head);
        std::printf("  %-12s hp %3d  %-7s head-eye (%.2f %.2f %.2f)\n", p.name, p.health, WeaponName(p.gun),
                    head.x - p.eye.x, head.y - p.eye.y, head.z - p.eye.z);
    }
    MEMORY_BASIC_INFORMATION page{};
    VirtualQueryEx(memory.process, reinterpret_cast<void*>(static_cast<std::uintptr_t>(base + ac1302::rva::guns)), &page, sizeof(page));
    std::printf("Gun table page protection: 0x%lX\n", page.Protect);

    // Keys as read from the game.
    game.Key(VK_SPACE, true); live->Run(300);
    CHECK(s.keys[Space]);
    game.Key(VK_SPACE, false); live->Run(1200);
    CHECK(!s.keys[Space]);

    // Aim: turns the real camera onto a bot.
    auto& a = live->settings.aim;
    live->settings.dma.allowWrites = true;
    a.enabled = true; a.aimKey = false; a.screenCheck = false; a.smoothAim = false; a.fov = 180; a.switchDelayMs = 0;
    live->Run(600);
    CHECK(live->session.Target().address != 0);
    const float error = AngleTo(s, live->session.Target().point);
    std::printf("Aim error: %.3f degrees\n", error);
    CHECK(error < 0.5f);
    a.enabled = false;
    live->Run(200);

    // Modifiers, checked on what the game keeps after running its own frames.
    auto& m = live->settings.modifiers;
    const auto self = [&] { return s.selfAddress; };
    const auto tail = [&](int gun) { return live->Value<ac1302::GunTail>(base + ac1302::rva::guns + gun * ac1302::gun_stride + ac1302::gun_tail); };
    const float fov = live->Value<float>(base + ac1302::rva::fov), maxroll = s.self.maxroll;
    m.godMode = true; m.healthValue = 500; m.armourValue = 300; live->Run(400);
    CHECK(s.self.health == 500 && s.self.armour == 300);
    m.godMode = false;
    m.infiniteAmmo = true; live->Run(400);
    CHECK(s.self.ammo[ac1302::PISTOL] == 100 && s.self.mag[ac1302::PISTOL] == ac1302::stock_guns[1].magsize);
    m.infiniteAmmo = false;
    m.noRecoil = m.noSpread = m.noReload = m.fullAuto = m.rapidFire = true; live->Run(600);
    CHECK(tail(6).recoil == 0 && tail(6).spread == 0 && tail(6).reloadtime == 1 && tail(6).isauto == 1 && tail(6).attackdelay == 60);
    CHECK(!live->session.Stats().gunsUnknown);
    m.fovOverride = true; m.fovValue = 120; m.timeScale = true; m.gameSpeed = 60; m.noRoll = true; live->Run(600);
    CHECK(live->Value<float>(base + ac1302::rva::fov) == 120 && s.gamespeed == 60 && s.self.maxroll == 0);
    m.airJump = true;
    const float ground = s.self.o.z;
    game.Key(VK_SPACE, true); live->Run(150); game.Key(VK_SPACE, false); live->Run(100);
    std::printf("Jump height seen: %.2f\n", s.self.o.z - ground);
    m.airJump = false; live->Run(2000);
    // Save on the ground, fly away in noclip, come back.
    live->actions.savePosition = true; live->Run(200);
    const Vec3 saved = s.self.o;
    m.noClip = true; live->Run(300);
    CHECK(s.self.state == 4);
    const float flyFrom = s.self.o.z;
    game.Key(VK_SPACE, true); live->Run(700); game.Key(VK_SPACE, false); live->Run(100);
    std::printf("Fly height gained: %.2f\n", s.self.o.z - flyFrom);
    CHECK(s.self.o.z > flyFrom + 1);
    const Vec3 flown = s.self.o;
    m.noClip = false; live->Run(200);
    CHECK(s.self.state == 0);
    live->actions.teleport = true; live->Run(1000);
    std::printf("Saved (%.1f %.1f %.1f), flew to (%.1f %.1f %.1f), back at (%.1f %.1f %.1f)\n", saved.x, saved.y, saved.z,
                flown.x, flown.y, flown.z, s.self.o.x, s.self.o.y, s.self.o.z);
    CHECK(std::fabs(s.self.o.x - saved.x) < 1 && std::fabs(s.self.o.y - saved.y) < 1 && std::fabs(s.self.o.z - saved.z) < 1);
    m.speedHack = true; m.speedMultiplier = 3;
    const Vec3 start = s.self.o;
    game.Key('W', true); live->Run(500); game.Key('W', false); live->Run(100);
    std::printf("Moved in 0.5 s at 3x: %.1f\n", std::hypot(s.self.o.x - start.x, s.self.o.y - start.y));
    CHECK(std::hypot(s.self.o.x - start.x, s.self.o.y - start.y) > 3);
    live->settings.dma.allowWrites = false; live->Run(1000);
    CHECK(!live->session.NeedsRestore());
    for (int i = 0; i < 9; ++i) {
        const auto now = tail(i);
        CHECK(std::memcmp(&now, &ac1302::stock_guns[i], sizeof(now)) == 0);
    }
    CHECK(live->Value<float>(base + ac1302::rva::fov) == fov && s.gamespeed == 100 && s.self.maxroll == maxroll);
    CHECK(game.Alive() && live->session.Stats().failed == 0);
    const int before = memory.writes;
    live->Run(500);
    CHECK(memory.writes == before);

    // Visual check: face a bot, freeze, take a game screenshot and draw the overlay for that frame.
    live->settings = Settings{};
    live->settings.dma.allowWrites = true;
    a.enabled = true; a.aimKey = false; a.smoothAim = false; a.screenCheck = false; a.fov = 180; a.switchDelayMs = 0;
    a.priority = AimSettings::ClosestDistance; a.targetBone = AimSettings::Chest;
    live->Run(800);
    live->Poke<std::int32_t>(base + ac1302::rva::ispaused, 1);
    live->Run(500);
    game.Key(VK_F12, true); live->Run(100); game.Key(VK_F12, false);
    live->Run(1500);
    live->settings.esp.radar = live->settings.esp.offscreen = live->settings.esp.drawHead = true;
    Canvas canvas;
    CHECK(canvas.Save(out / "overlay.bmp", s.width, s.height, 14.0f * s.height / 1080.0f, [&](ImVec2 size) {
        const EspCounts counts = DrawEsp(ImGui::GetBackgroundDrawList(), ImVec2(0, 0), size, s, live->settings.esp, a, live->session.Target());
        static int reported = 0;
        if (!reported++) std::printf("ESP: %d alive, %d filtered, %d drawn\n", counts.alive, counts.filtered, counts.drawn);
    }));

    auto report = std::make_unique<Report>();
    std::memcpy(static_cast<void*>(&report->snapshot), &s, s.UsedBytes());
    report->target = live->session.Target();
    report->stats = live->session.Stats();
    report->rate = 500;
    auto overlay = std::make_unique<FuserShared>();
    MenuModel model{live->settings, *report, live->actions, *overlay};
    model.profile = out / "AssaultCube-DMA.ini";
    for (int tab = 0; tab < 7; ++tab) {
        model.forceTab = tab;
        const std::string name = "menu" + std::to_string(tab) + ".bmp";
        CHECK(canvas.Save(out / name, 760, 820, 17, [&](ImVec2) { DrawMenu(model); }));
    }
    live->Poke<std::int32_t>(base + ac1302::rva::ispaused, 0);

    std::printf("%s: %d checks passed, %d failed (real game, ReadProcessMemory)\n", failed ? "FAIL" : "PASS", passed, failed);
    return failed ? 1 : 0;
}
