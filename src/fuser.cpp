#include "fuser.hpp"
#include <d3d11.h>
#include <dxgi.h>
#include <cstddef>
#include <cstring>
#include <memory>
#include <stdexcept>
#include "esp.hpp"
#include "../imgui/imgui_impl_dx11.h"

namespace ac {
namespace {
template <typename T> void Release(T*& object) {
    if (object) object->Release();
    object = nullptr;
}

void Activate(HWND window) {
    const HWND foreground = GetForegroundWindow();
    const DWORD other = foreground ? GetWindowThreadProcessId(foreground, nullptr) : 0;
    const DWORD own = GetCurrentThreadId();
    const bool attached = other && other != own && AttachThreadInput(own, other, TRUE);
    BringWindowToTop(window);
    SetForegroundWindow(window);
    SetActiveWindow(window);
    SetFocus(window);
    if (attached) AttachThreadInput(own, other, FALSE);
}

bool closing = false;

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) closing = true;
        return 0;
    case WM_CLOSE:
        closing = true;
        return 0;
    case WM_SETCURSOR:
        SetCursor(nullptr);
        return TRUE;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

void Pump() {
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

// Seqlock reader: the writer never waits for the overlay.
bool CopyFrame(const FuserShared* shared, OverlayFrame& out) {
    for (int attempt = 0; attempt < 8; ++attempt) {
        const LONG begin = shared->sequence;
        if (begin & 1) { YieldProcessor(); continue; }
        MemoryBarrier();
        std::memcpy(static_cast<void*>(&out), &shared->frame, offsetof(OverlayFrame, snapshot) + offsetof(Snapshot, players));
        if (out.snapshot.count < 0 || out.snapshot.count > MaxPlayers) continue;
        std::memcpy(out.snapshot.players, shared->frame.snapshot.players, out.snapshot.count * sizeof(Player));
        MemoryBarrier();
        if (shared->sequence == begin) return true;
    }
    return false;
}

struct Output {
    IDXGIFactory1* factory = nullptr;
    IDXGIAdapter1* adapter = nullptr;
    IDXGIOutput* output = nullptr;
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    IDXGISwapChain* chain = nullptr;
    ID3D11RenderTargetView* target = nullptr;
    HWND window = nullptr;
    UINT width = 0, height = 0;
    bool imgui = false;

    ~Output() {
        if (imgui) {
            ImGui_ImplDX11_Shutdown();
            ImGui::DestroyContext();
        }
        if (chain) chain->SetFullscreenState(FALSE, nullptr);
        Release(target);
        Release(chain);
        Release(context);
        Release(device);
        Release(output);
        Release(adapter);
        Release(factory);
        if (window) DestroyWindow(window);
    }

    HRESULT Resize(const DXGI_MODE_DESC& mode) {
        Release(target);
        HRESULT hr = chain->ResizeBuffers(0, mode.Width, mode.Height, DXGI_FORMAT_UNKNOWN, DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH);
        if (FAILED(hr)) return hr;
        ID3D11Texture2D* back = nullptr;
        hr = chain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&back));
        if (FAILED(hr)) return hr;
        hr = device->CreateRenderTargetView(back, nullptr, &target);
        Release(back);
        width = mode.Width;
        height = mode.Height;
        return hr;
    }
};

HRESULT Render(FuserShared* shared, const wchar_t* display, HANDLE owner) {
    Output o;
    HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&o.factory));
    if (FAILED(hr)) return hr;
    DXGI_OUTPUT_DESC description{};
    for (UINT a = 0; !o.output && o.factory->EnumAdapters1(a, &o.adapter) != DXGI_ERROR_NOT_FOUND; ++a) {
        for (UINT i = 0; o.adapter->EnumOutputs(i, &o.output) != DXGI_ERROR_NOT_FOUND; ++i) {
            if (SUCCEEDED(o.output->GetDesc(&description)) && description.AttachedToDesktop && _wcsicmp(description.DeviceName, display) == 0) break;
            Release(o.output);
        }
        if (!o.output) Release(o.adapter);
    }
    if (!o.output) return DXGI_ERROR_NOT_FOUND;
    const RECT area = description.DesktopCoordinates;
    const UINT width = area.right - area.left, height = area.bottom - area.top;

    WNDCLASSW cls{};
    cls.lpfnWndProc = WindowProc;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = L"AssaultCubeDmaFuser";
    cls.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    RegisterClassW(&cls);
    o.window = CreateWindowExW(WS_EX_TOPMOST, cls.lpszClassName, L"Fuser - AssaultCube DMA", WS_POPUP,
                               area.left, area.top, width, height, nullptr, nullptr, cls.hInstance, nullptr);
    if (!o.window) return HRESULT_FROM_WIN32(GetLastError());
    ShowWindow(o.window, SW_SHOW);
    Activate(o.window);
    o.factory->MakeWindowAssociation(o.window, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);

    hr = D3D11CreateDevice(o.adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &o.device, nullptr, &o.context);
    if (FAILED(hr)) return hr;
    DXGI_MODE_DESC requested{}, mode{};
    requested.Width = width;
    requested.Height = height;
    requested.RefreshRate = {static_cast<UINT>(shared->refreshRate), 1};
    requested.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    hr = o.output->FindClosestMatchingMode(&requested, &mode, o.device);
    if (FAILED(hr)) return hr;
    DXGI_SWAP_CHAIN_DESC chain{};
    chain.BufferDesc = mode;
    chain.SampleDesc.Count = 1;
    chain.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    chain.BufferCount = 2;
    chain.OutputWindow = o.window;
    chain.Windowed = TRUE;
    chain.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    chain.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    hr = o.factory->CreateSwapChain(o.device, &chain, &o.chain);
    if (FAILED(hr)) return hr;

    bool exclusive = false;
    if (shared->exclusive) for (int attempt = 0; attempt < 12 && !closing && !shared->stop; ++attempt) {
        Activate(o.window);
        Pump();
        hr = o.chain->SetFullscreenState(TRUE, o.output);
        if (SUCCEEDED(hr)) { exclusive = true; break; }
        if (hr != DXGI_ERROR_NOT_CURRENTLY_AVAILABLE && hr != DXGI_STATUS_MODE_CHANGE_IN_PROGRESS) break;
        Sleep(150);
    }
    const HRESULT exclusiveError = shared->exclusive && !exclusive ? hr : S_OK;
    if (!exclusive) { mode.Width = width; mode.Height = height; }
    hr = o.Resize(mode);
    if (FAILED(hr)) return hr;
    shared->outputWidth = o.width;
    shared->outputHeight = o.height;
    shared->outputMilliHz = mode.RefreshRate.Denominator
        ? static_cast<LONG>(1000.0 * mode.RefreshRate.Numerator / mode.RefreshRate.Denominator + 0.5) : 0;

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    // ESP text is 14 px at 1080p: rasterise at the size it will be drawn.
    if (!io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 14.0f * o.height / 1080.0f)) io.Fonts->AddFontDefault();
    if (!ImGui_ImplDX11_Init(o.device, o.context)) {
        ImGui::DestroyContext();
        return E_FAIL;
    }
    o.imgui = true;

    auto frame = std::make_unique<OverlayFrame>(), candidate = std::make_unique<OverlayFrame>();
    bool filled = false;
    ULONGLONG lastRetry = 0;
    while (!closing && !shared->stop && WaitForSingleObject(owner, 0) == WAIT_TIMEOUT) {
        Pump();
        const ULONGLONG now = GetTickCount64();
        BOOL full = FALSE;
        const bool lost = exclusive && (FAILED(o.chain->GetFullscreenState(&full, nullptr)) || !full);
        if (lost) {
            InterlockedExchange(&shared->status, static_cast<LONG>(FuserStatus::Restoring));
            if (now - lastRetry >= 700) {
                lastRetry = now;
                if (SUCCEEDED(o.chain->SetFullscreenState(TRUE, o.output))) {
                    hr = o.Resize(mode);
                    if (FAILED(hr)) return hr;
                }
            }
        } else {
            InterlockedExchange(&shared->error, static_cast<LONG>(exclusiveError));
            InterlockedExchange(&shared->status, static_cast<LONG>(exclusive ? FuserStatus::Exclusive : FuserStatus::Borderless));
        }

        if (CopyFrame(shared, *candidate)) {
            frame.swap(candidate);
            filled = true;
        }
        io.DisplaySize = ImVec2(static_cast<float>(o.width), static_cast<float>(o.height));
        io.DeltaTime = 1.0f / 60;
        ImGui_ImplDX11_NewFrame();
        ImGui::NewFrame();
        const ULONGLONG updated = static_cast<ULONGLONG>(shared->updated);
        if (filled && updated && GetTickCount64() - updated < 600) {
            if (frame->calibration) DrawCalibration(ImGui::GetBackgroundDrawList(), ImVec2(0, 0), io.DisplaySize);
            else DrawEsp(ImGui::GetBackgroundDrawList(), ImVec2(0, 0), io.DisplaySize, frame->snapshot, frame->esp, frame->aim, frame->target);
        }
        ImGui::Render();
        const float black[4] = {0, 0, 0, 1}; // the fuser shows black as transparent
        o.context->OMSetRenderTargets(1, &o.target, nullptr);
        o.context->ClearRenderTargetView(o.target, black);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        hr = o.chain->Present(1, 0);
        if (FAILED(hr)) return hr;
        if (hr == DXGI_STATUS_OCCLUDED) Sleep(80);
    }
    return S_OK;
}
} // namespace

Fuser::Fuser() : name_(L"Local\\AssaultCubeDMA-" + std::to_wstring(GetCurrentProcessId())) {
    mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(FuserShared), name_.c_str());
    if (!mapping_) throw std::runtime_error("Cannot create the overlay mapping");
    shared_ = static_cast<FuserShared*>(MapViewOfFile(mapping_, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(FuserShared)));
    if (!shared_) {
        CloseHandle(mapping_);
        throw std::runtime_error("Cannot map the overlay memory");
    }
    shared_->ownerPid = GetCurrentProcessId();
}

Fuser::~Fuser() {
    Stop();
    UnmapViewOfFile(shared_);
    CloseHandle(mapping_);
}

bool Fuser::Start(const std::filesystem::path& executable, const std::wstring& display, const DmaSettings& settings) {
    if (display.empty() || Running()) return false;
    Stop();
    shared_->stop = 0;
    shared_->status = static_cast<LONG>(FuserStatus::Starting);
    shared_->error = 0;
    shared_->exclusive = settings.exclusive;
    shared_->refreshRate = settings.refreshRate;
    std::wstring command = L"\"" + executable.wstring() + L"\" --fuser \"" + name_ + L"\" \"" + display + L"\"";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        executable.parent_path().c_str(), &startup, &process)) return false;
    AllowSetForegroundWindow(process.dwProcessId);
    CloseHandle(process.hThread);
    process_ = process.hProcess;
    return true;
}

void Fuser::Stop() {
    if (!process_) return;
    InterlockedExchange(&shared_->stop, 1);
    if (WaitForSingleObject(process_, 2000) == WAIT_TIMEOUT) {
        TerminateProcess(process_, 0);
        WaitForSingleObject(process_, 1000);
    }
    CloseHandle(process_);
    process_ = nullptr;
}

void Fuser::Publish(const Snapshot& snapshot, const AimTarget& target, const Settings& settings) {
    InterlockedIncrement(&shared_->sequence);
    OverlayFrame& frame = shared_->frame;
    frame.esp = settings.esp;
    frame.aim = settings.aim;
    frame.target = target;
    frame.calibration = settings.dma.calibration;
    std::memcpy(static_cast<void*>(&frame.snapshot), &snapshot, snapshot.UsedBytes());
    InterlockedExchange64(&shared_->updated, static_cast<LONG64>(GetTickCount64()));
    InterlockedIncrement(&shared_->sequence);
}

std::vector<Display> Displays() {
    std::vector<Display> displays;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, LPRECT, LPARAM data) -> BOOL {
        MONITORINFOEXW info{};
        info.cbSize = sizeof(info);
        if (GetMonitorInfoW(monitor, &info))
            reinterpret_cast<std::vector<Display>*>(data)->push_back({info.szDevice, static_cast<int>(info.rcMonitor.right - info.rcMonitor.left),
                static_cast<int>(info.rcMonitor.bottom - info.rcMonitor.top), (info.dwFlags & MONITORINFOF_PRIMARY) != 0});
        return TRUE;
    }, reinterpret_cast<LPARAM>(&displays));
    return displays;
}

int RunFuser(const wchar_t* mapping, const wchar_t* display) {
    const HANDLE handle = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, mapping);
    if (!handle) return 3;
    auto* shared = static_cast<FuserShared*>(MapViewOfFile(handle, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(FuserShared)));
    if (!shared) {
        CloseHandle(handle);
        return 4;
    }
    HRESULT hr = E_FAIL;
    if (const HANDLE owner = OpenProcess(SYNCHRONIZE, FALSE, shared->ownerPid)) {
        hr = Render(shared, display, owner);
        CloseHandle(owner);
    }
    InterlockedExchange(&shared->error, static_cast<LONG>(hr));
    InterlockedExchange(&shared->status, static_cast<LONG>(FAILED(hr) ? FuserStatus::Failed : FuserStatus::Stopped));
    UnmapViewOfFile(shared);
    CloseHandle(handle);
    return FAILED(hr) ? 1 : 0;
}
} // namespace ac
