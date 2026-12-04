// SPDX-License-Identifier: AGPL-3.0-only
#include "dubli/detail/Fft.h"

#include <cmath>
#include <utility>

namespace dubli::detail
{

namespace
{
constexpr double pi = 3.14159265358979323846;
} // namespace

void Fft::prepare (int newSize)
{
    size = newSize > 1 ? newSize : 2;

    bitReversal.assign (static_cast<std::size_t> (size), 0);
    cosTable.assign (static_cast<std::size_t> (size / 2), 0.0f);
    sinTable.assign (static_cast<std::size_t> (size / 2), 0.0f);

    int bits = 0;
    while ((1 << bits) < size)
        ++bits;

    for (int i = 0; i < size; ++i)
    {
        int reversed = 0;

        for (int b = 0; b < bits; ++b)
            if ((i & (1 << b)) != 0)
                reversed |= 1 << (bits - 1 - b);

        bitReversal[static_cast<std::size_t> (i)] = reversed;
    }

    for (int k = 0; k < size / 2; ++k)
    {
        const auto angle = 2.0 * pi * static_cast<double> (k) / static_cast<double> (size);
        cosTable[static_cast<std::size_t> (k)] = static_cast<float> (std::cos (angle));
        sinTable[static_cast<std::size_t> (k)] = static_cast<float> (std::sin (angle));
    }
}

void Fft::transform (float* re, float* im, bool inverseTransform) noexcept
{
    const auto n = size;

    for (int i = 0; i < n; ++i)
    {
        const auto j = bitReversal[static_cast<std::size_t> (i)];

        if (i < j)
        {
            std::swap (re[i], re[j]);
            std::swap (im[i], im[j]);
        }
    }

    const auto sign = inverseTransform ? 1.0f : -1.0f;

    for (int len = 2; len <= n; len <<= 1)
    {
        const auto half = len >> 1;
        const auto step = n / len;

        for (int start = 0; start < n; start += len)
        {
            for (int j = 0; j < half; ++j)
            {
                const auto k  = j * step;
                const auto wr = cosTable[static_cast<std::size_t> (k)];
                const auto wi = sign * sinTable[static_cast<std::size_t> (k)];

                const auto a = start + j;
                const auto b = a + half;

                const auto xr = re[b] * wr - im[b] * wi;
                const auto xi = re[b] * wi + im[b] * wr;

                re[b] = re[a] - xr;
                im[b] = im[a] - xi;
                re[a] = re[a] + xr;
                im[a] = im[a] + xi;
            }
        }
    }

    if (inverseTransform)
    {
        const auto scale = 1.0f / static_cast<float> (n);

        for (int i = 0; i < n; ++i)
        {
            re[i] *= scale;
            im[i] *= scale;
        }
    }
}

void Fft::forward (float* re, float* im) noexcept
{
    transform (re, im, false);
}

void Fft::inverse (float* re, float* im) noexcept
{
    transform (re, im, true);
}

} // namespace dubli::detail
