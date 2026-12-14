#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

namespace byteon {

template <typename T, size_t Capacity>
class RingBuffer {
public:
    void Push(const T& value) {
        data_[head_] = value;
        head_ = (head_ + 1) % Capacity;
        if (count_ < Capacity) {
            ++count_;
        }
    }

    void Clear() {
        head_ = 0;
        count_ = 0;
    }

    size_t Size() const { return count_; }
    constexpr size_t MaxCapacity() const { return Capacity; }
    bool Empty() const { return count_ == 0; }

    // Index 0 = oldest element, Size() - 1 = newest element
    const T& At(size_t index) const {
        const size_t start = (count_ == Capacity) ? head_ : 0;
        return data_[(start + index) % Capacity];
    }

    const T& Latest() const {
        const size_t last = (head_ + Capacity - 1) % Capacity;
        return data_[last];
    }

    std::vector<T> ToVector(size_t maxSamples = Capacity) const {
        const size_t n = std::min(count_, maxSamples);
        std::vector<T> out;
        out.reserve(n);
        const size_t skip = count_ - n;
        for (size_t i = skip; i < count_; ++i) {
            out.push_back(At(i));
        }
        return out;
    }

    // Zero-allocation copy of up to maxSamples most recent items (oldest-to-newest)
    size_t CopyRecent(T* dst, size_t maxSamples) const {
        if (!dst || maxSamples == 0) return 0;
        const size_t n = std::min(count_, maxSamples);
        const size_t skip = count_ - n;
        for (size_t i = 0; i < n; ++i) {
            dst[i] = At(skip + i);
        }
        return n;
    }

private:
    std::array<T, Capacity> data_{};
    size_t head_ = 0;
    size_t count_ = 0;
};

} // namespace byteon
