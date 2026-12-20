#pragma once

#include <vector>

namespace spora
{

// 長さが固定のモノラルのリングバッファ。確保は prepare() だけで行う
class RingBuffer
{
public:
    void prepare (int lengthSamples)
    {
        len = lengthSamples > 0 ? lengthSamples : 1;
        data.assign (static_cast<size_t> (len), 0.0f);
        w = 0;
    }

    void clear()
    {
        std::fill (data.begin(), data.end(), 0.0f);
    }

    // start から n サンプルを 0 にする。Panic のときに、数ブロックに分けて消すのに使う
    void clearRange (int start, int n) noexcept
    {
        int idx = wrap (start);
        for (int i = 0; i < n; ++i)
        {
            data[static_cast<size_t> (idx)] = 0.0f;
            if (++idx >= len)
                idx = 0;
        }
    }

    // src の start から n サンプルを、同じ位置にコピーする。Freeze のスナップショットを分けてコピーするのに使う。
    // 2 つのバッファは同じ長さで確保するので、位置をそのまま対応させればよい
    void copyRangeFrom (const RingBuffer& src, int start, int n) noexcept
    {
        int idx = wrap (start);
        for (int i = 0; i < n; ++i)
        {
            data[static_cast<size_t> (idx)] = src.data[static_cast<size_t> (idx)];
            if (++idx >= len)
                idx = 0;
        }
    }

    void write (float v) noexcept
    {
        data[static_cast<size_t> (w)] = v;
        if (++w >= len)
            w = 0;
    }

    // 4 点の Catmull-Rom 補間で読む
    float readCatmullRom (double pos) const noexcept
    {
        const int i1 = static_cast<int> (pos);
        const float t = static_cast<float> (pos - static_cast<double> (i1));
        return catmullRom (data[static_cast<size_t> (wrap (i1 - 1))],
                           data[static_cast<size_t> (wrap (i1))],
                           data[static_cast<size_t> (wrap (i1 + 1))],
                           data[static_cast<size_t> (wrap (i1 + 2))], t);
    }

    // Freeze のループ用。補間に使う前後の点も、選んだ範囲の中で折り返す。
    // 4 秒のバッファの、範囲の外の音は読まない
    float readCatmullRomRegion (int regionStart, int regionLength,
                                double localPos) const noexcept
    {
        const int i1 = static_cast<int> (localPos);
        const float t = static_cast<float> (localPos - static_cast<double> (i1));
        const auto sampleAt = [&] (int localIndex) noexcept
        {
            while (localIndex < 0)             localIndex += regionLength;
            while (localIndex >= regionLength) localIndex -= regionLength;
            return data[static_cast<size_t> (wrap (regionStart + localIndex))];
        };
        return catmullRom (sampleAt (i1 - 1), sampleAt (i1),
                           sampleAt (i1 + 1), sampleAt (i1 + 2), t);
    }

    int length() const noexcept      { return len; }
    int writeIndex() const noexcept  { return w; }

    // 中身には触らずに、書き込み位置だけを動かす。Release の保持に入るときに使う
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
