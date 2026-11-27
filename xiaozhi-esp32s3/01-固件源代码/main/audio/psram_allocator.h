// psram_allocator.h
// ============================================================================
// 让 std::vector / std::basic_string 等 STL 容器把数据分配到外部 PSRAM，
// 而不是稀缺的内部 SRAM。ESP32-S3 配有 8MB Octal PSRAM，适合放音频数据缓冲。
// 用法：std::vector<int16_t, PsramAllocator<int16_t>> buf;
// 注意：PSRAM 不可用于 DMA 描述符/中断上下文；这里仅用于普通 CPU 访问的数据。
// ============================================================================
#ifndef PSRAM_ALLOCATOR_H
#define PSRAM_ALLOCATOR_H

#include <cstddef>
#include <cstdint>
#include <new>
#include "esp_heap_caps.h"

template <typename T>
struct PsramAllocator {
    using value_type = T;
    using pointer = T*;
    using const_pointer = const T*;
    using reference = T&;
    using const_reference = const T&;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;

    PsramAllocator() noexcept = default;
    template <typename U> PsramAllocator(const PsramAllocator<U>&) noexcept {}

    pointer allocate(size_type n) {
        if (n == 0) return nullptr;
        void* p = heap_caps_malloc(n * sizeof(T), MALLOC_CAP_SPIRAM);
        if (!p) throw std::bad_alloc();
        return static_cast<pointer>(p);
    }

    void deallocate(pointer p, size_type) noexcept {
        if (p) heap_caps_free(p);
    }

    template <typename U> struct rebind { using other = PsramAllocator<U>; };
    size_type max_size() const noexcept { return 0x7fffffffU / sizeof(T); }
};

template <typename T, typename U>
bool operator==(const PsramAllocator<T>&, const PsramAllocator<U>&) noexcept { return true; }
template <typename T, typename U>
bool operator!=(const PsramAllocator<T>&, const PsramAllocator<U>&) noexcept { return false; }

#endif // PSRAM_ALLOCATOR_H