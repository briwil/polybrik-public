// Area-coverage upscale for the framebuffer presenter. A destination pixel that lies inside one source
// pixel copies it; one that straddles two mixes them by coverage. At 800 -> 1024 this keeps strokes an
// even width (nearest neighbour makes some 1 px wide and others 2 px) without the blur of bilinear.
#pragma once

#include <cstdint>
#include <vector>

struct SharpTap
{
    uint16_t i;   // first source pixel
    uint16_t w;   // share of pixel i + 1, out of 256; 0 = copy pixel i
};

// Taps for scaling src pixels up to dst (dst >= src).
inline std::vector<SharpTap> sharpTaps(int src, int dst)
{
    std::vector<SharpTap> t((size_t)dst);
    for (int d = 0; d < dst; d++)
    {
        const int a = d * src, b = a + src, i = a / dst, edge = (i + 1) * dst;
        t[d] = { (uint16_t)i, (uint16_t)(b > edge ? (b - edge) * 256 / src : 0) };
    }
    return t;
}

// 0xFFRRGGBB mix of p and q, w of 256 from q.
inline uint32_t sharpMix(uint32_t p, uint32_t q, uint32_t w)
{
    const uint32_t rb = (((p & 0xFF00FF) * (256 - w) + (q & 0xFF00FF) * w) >> 8) & 0xFF00FF;
    const uint32_t g = (((p & 0x00FF00) * (256 - w) + (q & 0x00FF00) * w) >> 8) & 0x00FF00;
    return 0xFF000000u | rb | g;
}

inline void sharpRow(uint32_t* dst, const uint32_t* src, const std::vector<SharpTap>& tx)
{
    for (size_t x = 0; x < tx.size(); x++)
    {
        const SharpTap t = tx[x];
        dst[x] = t.w ? sharpMix(src[t.i], src[t.i + 1], t.w) : src[t.i];
    }
}
