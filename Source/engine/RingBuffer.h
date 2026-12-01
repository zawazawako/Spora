#pragma once

#include <vector>

namespace spora
{

// Fixed-length mono ring buffer (PLAN §3.1). All allocation happens in prepare().
class RingBuffer
{
public:
    void prepare (int lengthSamples)
    {
        len = lengthSamples > 0 ? lengthSamples : 1;
        data.assign ((size_t) len, 0.0f);
        w = 0;
    }

    void clear()
    {
        std::fill (data.begin(), data.end(), 0.0f);
    }

    // clears n samples starting at 'start' (wrapping); for split-clear on panic
    void clearRange (int start, int n) noexcept
    {
        int idx = wrap (start);
        for (int i = 0; i < n; ++i)
        {
            data[(size_t) idx] = 0.0f;
            if (++idx >= len)
                idx = 0;
        }
    }

    // Copies n samples from src into this buffer, starting at the same index 'start'
    // in both (wrapping). Used by FreezeSlots for the split-copy snapshot from the
    // live ring (PLAN §3.7): both buffers are prepared to the same length, so a plain
    // index-for-index copy is sufficient (no resampling). This is a member of
    // RingBuffer so it can reach src's private `data` directly - no public raw-sample
    // accessor is needed elsewhere. No allocation; safe to call from processBlock.
    void copyRangeFrom (const RingBuffer& src, int start, int n) noexcept
    {
        int idx = wrap (start);
        for (int i = 0; i < n; ++i)
        {
            data[(size_t) idx] = src.data[(size_t) idx];
            if (++idx >= len)
                idx = 0;
        }
    }

    void write (float v) noexcept
    {
        data[(size_t) w] = v;
        if (++w >= len)
            w = 0;
    }

    // Linear interpolation retained for non-grain callers and reference tests.
    float readLinear (double pos) const noexcept
    {
        const int i0 = (int) pos;           // pos is kept in [0, len) by the caller
        const float frac = (float) (pos - (double) i0);
        const int i1 = i0 + 1 < len ? i0 + 1 : 0;
        const float a = data[(size_t) i0];
        return a + frac * (data[(size_t) i1] - a);
    }

    // Linear interpolation inside a circular sub-region of this buffer (direction
    // 0730_1 Freeze loop). Unlike readLinear(), the interpolation guard sample at
    // the region end wraps to regionStart rather than escaping into the rest of the
    // four-second snapshot.
    float readLinearRegion (int regionStart, int regionLength, double localPos) const noexcept
    {
        const int i0 = (int) localPos;
        const float frac = (float) (localPos - (double) i0);
        const int i1 = i0 + 1 < regionLength ? i0 + 1 : 0;
        const float a = data[(size_t) wrap (regionStart + i0)];
        const float b = data[(size_t) wrap (regionStart + i1)];
        return a + frac * (b - a);
    }

    // Four-point Catmull-Rom interpolation (PLAN §3.4, quality stage 2).
    float readCatmullRom (double pos) const noexcept
    {
        const int i1 = (int) pos;
        const float t = (float) (pos - (double) i1);
        return catmullRom (data[(size_t) wrap (i1 - 1)],
                           data[(size_t) wrap (i1)],
                           data[(size_t) wrap (i1 + 1)],
                           data[(size_t) wrap (i1 + 2)], t);
    }

    // Region-scoped variant used by Freeze loops. Guard points wrap inside the
    // selected region, never into adjacent material in the four-second buffer.
    float readCatmullRomRegion (int regionStart, int regionLength,
                                double localPos) const noexcept
    {
        const int i1 = (int) localPos;
        const float t = (float) (localPos - (double) i1);
        const auto sampleAt = [&] (int localIndex) noexcept
        {
            while (localIndex < 0)             localIndex += regionLength;
            while (localIndex >= regionLength) localIndex -= regionLength;
            return data[(size_t) wrap (regionStart + localIndex)];
        };
        return catmullRom (sampleAt (i1 - 1), sampleAt (i1),
                           sampleAt (i1 + 1), sampleAt (i1 + 2), t);
    }

    int length() const noexcept      { return len; }
    int writeIndex() const noexcept  { return w; }

    // Rewinds/advances the write head without touching any sample data (PLAN §3.12,
    // direction 0711_1 §3: used once on the Active->Held capture-hold transition to
    // snap the head back to "last loud position + a small margin", so the grains'
    // held material is the sounding tail rather than the decayed-to-silence one).
    void setWriteIndex (int newIndex) noexcept { w = wrap (newIndex); }

    int wrap (int i) const noexcept
    {
        while (i < 0)    i += len;
        while (i >= len) i -= len;
        return i;
    }

private:
    static float catmullRom (float p0, float p1, float p2, float p3,
                             float t) noexcept
    {
        return p1 + 0.5f * t
            * (p2 - p0
               + t * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3
                      + t * (3.0f * (p1 - p2) + p3 - p0)));
    }

    std::vector<float> data;
    int w = 0;
    int len = 1;
};

} // namespace spora
