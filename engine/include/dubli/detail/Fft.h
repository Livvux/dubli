// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <vector>

namespace dubli::detail
{

/** In-place radix-2 complex FFT over separate real and imaginary arrays.

    The size must be a power of two. Every buffer is allocated in prepare(), so
    forward() and inverse() never allocate and are safe on the audio thread. */
class Fft
{
public:
    void prepare (int size);

    /** X[k] = sum over n of x[n] * e^(-2 pi i n k / size). */
    void forward (float* re, float* im) noexcept;

    /** Inverse transform, normalised by 1/size. */
    void inverse (float* re, float* im) noexcept;

    int getSize() const noexcept { return size; }

private:
    void transform (float* re, float* im, bool inverseTransform) noexcept;

    int size = 0;
    std::vector<int>   bitReversal;
    std::vector<float> cosTable;
    std::vector<float> sinTable;
};

} // namespace dubli::detail
