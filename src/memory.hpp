#pragma once
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

// The features only see this interface. The application implements it with MemProcFS (dma.hpp),
// the tests with synthetic memory or with a game running on the same PC.
namespace mem {
// AssaultCube is a 32-bit process: its addresses fit in 32 bits even though this reader is x64.
using Address = std::uint32_t;

inline bool pointer(Address a) { return a >= 0x10000 && a < 0xFFFF0000u && (a & 3) == 0; }

struct Read {
    Address address = 0;
    void* out = nullptr;
    std::uint32_t size = 0;
    bool required = true;
    bool ok = false;
};

struct Write {
    Address address = 0;
    std::uint32_t size = 0;
    std::uint8_t data[36]{};
};

class Memory {
public:
    virtual ~Memory() = default;
    // One transaction. Items that fail are zeroed; returns false if a required one failed.
    virtual bool read(std::vector<Read>& items) = 0;
    virtual bool write(Address address, const void* data, std::uint32_t size) = 0;

    template <typename T> bool get(Address address, T& out) {
        static_assert(std::is_trivially_copyable_v<T>);
        std::vector<Read> one{{address, &out, sizeof(T)}};
        return read(one);
    }
};

template <typename T> void add(std::vector<Read>& batch, Address address, T& out, bool required = true) {
    static_assert(std::is_trivially_copyable_v<T>);
    batch.push_back({address, &out, sizeof(T), required, false});
}

template <typename T> void put(std::vector<Write>& writes, Address address, const T& value) {
    static_assert(std::is_trivially_copyable_v<T> && sizeof(T) <= sizeof(Write::data));
    Write w;
    w.address = address;
    w.size = sizeof(T);
    std::memcpy(w.data, &value, sizeof(T));
    writes.push_back(w);
}
} // namespace mem
