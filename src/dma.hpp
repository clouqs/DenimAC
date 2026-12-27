#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <string>
#include "memory.hpp"

// MemProcFS backend. Same calls and flags as the reader in Spankerfield-DMA-Cpp, plus writes.
class DmaMemory final : public mem::Memory {
    using Handle = void*;
    using InitFn = Handle (*)(DWORD, const char*[]);
    using CloseFn = void (*)(Handle);
    using PidFn = BOOL (*)(Handle, const char*, DWORD*);
    using ModuleFn = std::uint64_t (*)(Handle, DWORD, const char*);
    using WriteFn = BOOL (*)(Handle, DWORD, std::uint64_t, BYTE*, DWORD);
    using ScatterInitFn = Handle (*)(Handle, DWORD, DWORD);
    using ScatterPrepareFn = BOOL (*)(Handle, std::uint64_t, DWORD, BYTE*, DWORD*);
    using ScatterExecFn = BOOL (*)(Handle);
    using ScatterClearFn = BOOL (*)(Handle, DWORD, DWORD);
    using ScatterCloseFn = void (*)(Handle);
    static constexpr DWORD NoCache = 0x0001; // VMMDLL_FLAG_NOCACHE
    static constexpr std::uint32_t PageSize = 0x1000;

    struct Part {
        std::size_t item;
        mem::Address address;
        BYTE* out;
        DWORD size;
        DWORD received;
        bool prepared;
    };

    HMODULE library_ = nullptr;
    Handle vmm_ = nullptr, scatter_ = nullptr;
    DWORD pid_ = 0;
    InitFn initialize_{};
    CloseFn close_{};
    PidFn pidByName_{};
    ModuleFn moduleBase_{};
    WriteFn write_{};
    ScatterInitFn scatterInit_{};
    ScatterPrepareFn scatterPrepare_{};
    ScatterExecFn scatterExecute_{};
    ScatterClearFn scatterClear_{};
    ScatterCloseFn scatterClose_{};
    std::vector<Part> parts_;

    template <typename T> void symbol(T& out, const char* name) {
        out = reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(library_, name)));
        if (!out) throw std::runtime_error(std::string("MemProcFS: missing ") + name);
    }

public:
    explicit DmaMemory(const std::filesystem::path& runtime) {
        SetDllDirectoryW(runtime.c_str());
        library_ = LoadLibraryW((runtime / L"vmm.dll").c_str());
        if (!library_) throw std::runtime_error("Cannot load runtime\\vmm.dll");
        try {
            symbol(initialize_, "VMMDLL_Initialize");
            symbol(close_, "VMMDLL_Close");
            symbol(pidByName_, "VMMDLL_PidGetFromName");
            symbol(moduleBase_, "VMMDLL_ProcessGetModuleBaseU");
            symbol(write_, "VMMDLL_MemWrite");
            symbol(scatterInit_, "VMMDLL_Scatter_Initialize");
            symbol(scatterPrepare_, "VMMDLL_Scatter_PrepareEx");
            symbol(scatterExecute_, "VMMDLL_Scatter_ExecuteRead");
            symbol(scatterClear_, "VMMDLL_Scatter_Clear");
            symbol(scatterClose_, "VMMDLL_Scatter_CloseHandle");
        } catch (...) {
            FreeLibrary(library_);
            throw;
        }
    }
    DmaMemory(const DmaMemory&) = delete;
    DmaMemory& operator=(const DmaMemory&) = delete;
    ~DmaMemory() override {
        detach();
        if (vmm_) close_(vmm_);
        if (library_) FreeLibrary(library_);
    }

    bool connect(const std::string& device) {
        if (vmm_) return true;
        const char* arguments[] = {"", "-device", device.c_str()};
        vmm_ = initialize_(3, arguments);
        return vmm_ != nullptr;
    }

    // Returns the module base, or 0 when the process is not there.
    mem::Address attach(const char* process) {
        detach();
        if (!vmm_ || !pidByName_(vmm_, process, &pid_)) return 0;
        const std::uint64_t base = moduleBase_(vmm_, pid_, process);
        if (base && base <= 0xFFFFFFFFull) scatter_ = scatterInit_(vmm_, pid_, NoCache);
        if (!scatter_) {
            detach();
            return 0;
        }
        return static_cast<mem::Address>(base);
    }

    void detach() {
        if (scatter_) scatterClose_(scatter_);
        scatter_ = nullptr;
        pid_ = 0;
    }

    bool read(std::vector<mem::Read>& items) override {
        parts_.clear();
        for (std::size_t i = 0; i < items.size(); ++i) {
            auto& item = items[i];
            item.ok = scatter_ != nullptr;
            std::memset(item.out, 0, item.size);
            // Split at page boundaries: MemProcFS only shortens reads (up to 0x400 bytes) that
            // stay in one page, and fetches the full 4 KB page otherwise.
            for (std::uint32_t done = 0; done < item.size;) {
                const std::uint32_t at = item.address + done;
                const std::uint32_t size = std::min(item.size - done, PageSize - (at & (PageSize - 1)));
                parts_.push_back({i, at, static_cast<BYTE*>(item.out) + done, size, 0, false});
                done += size;
            }
        }
        bool any = false;
        if (scatter_ && scatterClear_(scatter_, pid_, NoCache)) {
            // parts_ no longer grows, so the addresses of "received" stay valid.
            for (auto& part : parts_) {
                part.prepared = scatterPrepare_(scatter_, part.address, part.size, part.out, &part.received) != FALSE;
                any = any || part.prepared;
            }
            any = any && scatterExecute_(scatter_);
        }
        for (const auto& part : parts_)
            if (!any || !part.prepared || part.received != part.size) items[part.item].ok = false;
        if (scatter_) scatterClear_(scatter_, pid_, NoCache);
        bool complete = true;
        for (auto& item : items) {
            if (item.ok) continue;
            std::memset(item.out, 0, item.size);
            if (item.required) complete = false;
        }
        return complete;
    }

    bool write(mem::Address address, const void* data, std::uint32_t size) override {
        // LeechCore builds whole dwords and may read up to 3 bytes past the source: pad the copy.
        alignas(8) BYTE buffer[sizeof(mem::Write::data) + 8]{};
        if (!scatter_ || !size || size > sizeof(mem::Write::data)) return false;
        std::memcpy(buffer, data, size);
        return write_(vmm_, pid_, address, buffer, size) != FALSE;
    }
};
