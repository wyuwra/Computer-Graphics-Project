#pragma once

#include <cstdint>

namespace RayTracing
{
    // splitmix64: small, fast and well distributed. The stream is fully determined
    // by the seed, so a pixel rendered twice always gets the same random numbers.
    class Random
    {
    public:
        explicit Random(uint64_t seed = 0) { reseed(seed); }

        void reseed(uint64_t seed) {
            state = seed;
            // Advance once so neighbouring seeds do not start with similar output.
            bits();
        }

        uint32_t bits() {
            uint64_t z = (state += 0x9E3779B97F4A7C15ull);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            return static_cast<uint32_t>((z ^ (z >> 31)) >> 32);
        }

        // Uniform in (0, 1): zero and one are excluded so callers can use the value
        // as a weight or a probability without producing degenerate samples.
        double uniform() { return (static_cast<double>(bits()) + 0.5) * (1.0 / 4294967296.0); }

    private:
        uint64_t state = 0;
    };

    // Seed for one (pixel, sample) pair. Depends only on the indices, so changing the
    // image resolution or the sample count never reshuffles the samples already taken.
    inline uint64_t sampleSeed(unsigned x, unsigned y, unsigned sample) {
        uint64_t h = (static_cast<uint64_t>(x) << 32) ^ static_cast<uint64_t>(y);
        h ^= static_cast<uint64_t>(sample) * 0xD1B54A32D192ED03ull;
        h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
        h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
        return h ^ (h >> 31);
    }
}
