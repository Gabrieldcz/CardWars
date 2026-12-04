#pragma once

#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

namespace cw {

// Cross-platform deterministic Fisher-Yates shuffle for std::mt19937.
// std::shuffle and std::uniform_int_distribution are implementation-defined across C++ standard libraries
// (GCC libstdc++ vs LLVM libc++ vs MSVC STL), which causes multiplayer lockstep stateHash desyncs between
// Windows and Linux builds. This implementation uses explicit fixed-width integer math over std::mt19937
// (whose 32-bit output sequence is standardized by ISO C++) and matches GCC libstdc++'s paired Lemire
// algorithm so existing Windows MinGW builds stay wire-compatible with Linux/macOS/MSVC builds.
template <typename T>
void deterministicShuffle(std::vector<T>& items, std::mt19937& rng) {
    const std::size_t n = items.size();
    if (n <= 1) return;

    auto nextBelow = [&rng](std::uint32_t range) -> std::uint32_t {
        std::uint64_t product = static_cast<std::uint64_t>(rng()) * static_cast<std::uint64_t>(range);
        std::uint32_t low = static_cast<std::uint32_t>(product);
        if (low < range) {
            const std::uint32_t threshold = static_cast<std::uint32_t>(0u - range) % range;
            while (low < threshold) {
                product = static_cast<std::uint64_t>(rng()) * static_cast<std::uint64_t>(range);
                low = static_cast<std::uint32_t>(product);
            }
        }
        return static_cast<std::uint32_t>(product >> 32);
    };

    if (n <= 65535u) {
        std::size_t i = 1;
        if ((n & 1u) == 0u) {
            std::swap(items[i], items[nextBelow(2u)]);
            ++i;
        }
        while (i < n) {
            const std::uint32_t b0 = static_cast<std::uint32_t>(i + 1u);
            const std::uint32_t b1 = b0 + 1u;
            const std::uint32_t x = nextBelow(b0 * b1);
            std::swap(items[i], items[x / b1]);
            ++i;
            std::swap(items[i], items[x % b1]);
            ++i;
        }
        return;
    }

    for (std::size_t i = 1; i < n; ++i) {
        std::swap(items[i], items[nextBelow(static_cast<std::uint32_t>(i + 1u))]);
    }
}

} // namespace cw
