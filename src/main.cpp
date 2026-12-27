#include <d3d11.h>
#include <shellapi.h>
#include <array>
#include <memory>
#include "menu.hpp"
#include "../imgui/imgui_impl_dx11.h"
#include "../imgui/imgui_impl_win32.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {
ID3D11Device* device = nullptr;
ID3D11DeviceContext* context = nullptr;
IDXGISwapChain* chain = nullptr;
ID3D11RenderTargetView* target = nullptr;
UINT resizeWidth = 0, resizeHeight = 0;
bool finished = false, visible = true;

void CreateTarget() {
    ID3D11Texture2D* back = nullptr;
    if (SUCCEEDED(chain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&back)))) {
        device->CreateRenderTargetView(back, nullptr, &target);
        back->Release();
    }
}

void ReleaseTarget() {
    if (target) target->Release();
    target = nullptr;
}

void Show(HWND window, bool show) {
    visible = show;
    ShowWindow(window, show ? SW_SHOW : SW_HIDE);
    if (show) SetForegroundWindow(window);
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam)) return TRUE;
    switch (message) {
    case WM_HOTKEY: Show(window, !visible); return 0;
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) {
            resizeWidth = LOWORD(lParam);
            resizeHeight = HIWORD(lParam);
        }
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_CLOSE: finished = true; return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

std::filesystem::path Executable() {
    std::array<wchar_t, 32768> path{};
    GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    return path.data();
}

std::wstring SecondDisplay() {
    for (const auto& display : ac::Displays()) if (!display.primary) return display.name;
    return {};
}

// A duplicated or single-screen desktop has no second output for the fuser.
void ExtendDisplays() {
    std::array<wchar_t, MAX_PATH> system{};
    GetSystemDirectoryW(system.data(), MAX_PATH);
    const auto tool = std::filesystem::path(system.data()) / L"DisplaySwitch.exe";
    ShellExecuteW(nullptr, L"open", tool.c_str(), L"/extend", nullptr, SW_HIDE);
}

int Error(const wchar_t* text) {
    MessageBoxW(nullptr, text, L"AssaultCube DMA", MB_ICONERROR);
    return 1;
}

int RunMenu(HINSTANCE instance, const std::string& deviceName, bool autoOverlay) {
    WNDCLASSEXW cls{};
    cls.cbSize = sizeof(cls);
    cls.lpfnWndProc = WindowProc;
    cls.hInstance = instance;
    cls.lpszClassName = L"AssaultCubeDmaMenu";
    cls.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassExW(&cls);
    const HDC screen = GetDC(nullptr);
    const float scale = GetDeviceCaps(screen, LOGPIXELSX) / 96.0f;
    ReleaseDC(nullptr, screen);
    const HWND window = CreateWindowW(cls.lpszClassName, L"AssaultCube DMA", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                      static_cast<int>(760 * scale), static_cast<int>(820 * scale), nullptr, nullptr, instance, nullptr);
    if (!window) return Error(L"Cannot create the window");

    DXGI_SWAP_CHAIN_DESC descriptor{};
    descriptor.BufferCount = 2;
    descriptor.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    descriptor.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    descriptor.OutputWindow = window;
    descriptor.SampleDesc.Count = 1;
    descriptor.Windowed = TRUE;
    descriptor.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                                             &descriptor, &chain, &device, nullptr, &context))) return Error(L"Direct3D 11 initialization failed");
    CreateTarget();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ac::ApplyStyle();
    ImGui::GetStyle().ScaleAllSizes(scale);
    if (!io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 17 * scale)) io.Fonts->AddFontDefault();
    ImGui_ImplWin32_Init(window);
    ImGui_ImplDX11_Init(device, context);
    ShowWindow(window, SW_SHOWDEFAULT);
    const bool hotkey = RegisterHotKey(window, 1, MOD_NOREPEAT, VK_INSERT) != FALSE;

    int result = 0;
    try {
        const auto executable = Executable(), directory = executable.parent_path();
        auto settings = std::make_unique<Settings>();
        auto report = std::make_unique<ac::Report>();
        ac::Fuser fuser;
        ac::Worker worker(fuser, directory / L"runtime", deviceName, *settings);
        ac::MenuModel model{*settings, *report, worker.Requests(), fuser.Shared()};
        model.profile = directory / L"AssaultCube-DMA.ini";
        ULONGLONG overlayDue = 0; // waiting for Windows to extend the desktop
        if (autoOverlay && !SecondDisplay().empty()) fuser.Start(executable, SecondDisplay(), settings->dma);

        while (!finished) {
            MSG message;
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            if (overlayDue && GetTickCount64() >= overlayDue) {
                overlayDue = 0;
                if (!fuser.Start(executable, SecondDisplay(), settings->dma)) model.message = "No second display for the overlay.";
            }
            if (!visible || IsIconic(window)) {
                Sleep(30);
                continue;
            }
            if (resizeWidth) {
                ReleaseTarget();
                chain->ResizeBuffers(0, resizeWidth, resizeHeight, DXGI_FORMAT_UNKNOWN, 0);
                resizeWidth = resizeHeight = 0;
                CreateTarget();
            }
            worker.Copy(*report);
            model.overlayRunning = fuser.Running();
            ImGui_ImplDX11_NewFrame();
            ImGui_ImplWin32_NewFrame();
            ImGui::NewFrame();
            ac::DrawMenu(model);
            ImGui::Render();
            worker.Set(*settings);
            if (model.stopOverlay) fuser.Stop();
            if (model.startOverlay) {
                if (SecondDisplay().empty()) {
                    ExtendDisplays();
                    overlayDue = GetTickCount64() + 2500;
                } else {
                    fuser.Start(executable, SecondDisplay(), settings->dma);
                }
            }
            model.startOverlay = model.stopOverlay = false;
            const float background[4] = {0.06f, 0.06f, 0.07f, 1};
            context->OMSetRenderTargets(1, &target, nullptr);
            context->ClearRenderTargetView(target, background);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            if (chain->Present(1, 0) == DXGI_STATUS_OCCLUDED) Sleep(50);
        }
    } catch (const std::exception& e) {
        MessageBoxA(window, e.what(), "AssaultCube DMA", MB_ICONERROR);
        result = 1;
    }

    if (hotkey) UnregisterHotKey(window, 1);
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    ReleaseTarget();
    chain->Release();
    context->Release();
    device->Release();
    DestroyWindow(window);
    return result;
}
} // namespace

// AssaultCube-DMA.exe [--device <leechcore device>] [--no-overlay] | --diagnostic <log> | --fuser <mapping> <display>
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    using DpiFn = BOOL(WINAPI*)(HANDLE);
    if (const auto dpi = reinterpret_cast<DpiFn>(reinterpret_cast<void*>(
            GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext"))))
        dpi(reinterpret_cast<HANDLE>(-4));

    int count = 0;
    LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!arguments) return 2;
    std::string deviceName = "fpga";
    std::filesystem::path log;
    bool autoOverlay = true;
    for (int i = 1; i < count; ++i) {
        const std::wstring option = arguments[i];
        if (option == L"--fuser" && i + 2 < count) return ac::RunFuser(arguments[i + 1], arguments[i + 2]);
        if (option == L"--device" && i + 1 < count) {
            const std::wstring value = arguments[++i];
            deviceName.clear();
            for (const wchar_t c : value) deviceName += static_cast<char>(c);
        } else if (option == L"--diagnostic" && i + 1 < count) {
            log = arguments[++i];
        } else if (option == L"--no-overlay") {
            autoOverlay = false;
        }
    }
    LocalFree(arguments);
    if (!log.empty()) return ac::Diagnostic(Executable().parent_path() / L"runtime", deviceName, log);
    return RunMenu(instance, deviceName, autoOverlay);
}
