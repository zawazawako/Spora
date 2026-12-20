#include "GrainScheduler.h"
#include <cmath>

namespace spora
{

void GrainScheduler::prepare (double sampleRate)
{
    sr = sampleRate;
    recompute();
    reset();
}

void GrainScheduler::reset()
{
    countdown = 0.0;   // 最初の tick で出して、すぐにウェットが鳴るようにする
    fireEvents = 0;
    intervalSum = intervalSumSq = 0.0;
    intervalCount = 0;
}

void GrainScheduler::setClock (float clock01)
{
    if (clock == clock01)
        return;
    clock = clock01;
    recompute();
}

void GrainScheduler::setBlur (float blur01)
{
    if (blur == blur01)
        return;
    blur = blur01;
    recompute();
}

// BPM に同期するときの周期。0 より大きければ Clock のつまみの代わりに使い、0 なら Clock に戻す。
// Blur による長さ、数、散らばり、揺らぎは、同期のときもこの T に対して同じようにかかる
void GrainScheduler::setSyncPeriodMs (double periodMsOrZero) noexcept
{
    if (syncPeriodMs == periodMsOrZero)
        return;
    syncPeriodMs = periodMsOrZero;
    recompute();
}

// Clock と Blur と同期の周期から、グレインを出す間隔や長さを求め直す。T は 2000 ms × (62.5 / 2000)^Clock
void GrainScheduler::recompute() noexcept
{
    // 同期のときは、SporaEngine が Div、BPM、ホストのテンポから求めた周期を使う。
    // そうでなければ、Clock で 2000 ms から 62.5 ms まで対数で変える
    const double periodMs = syncPeriodMs > 0.0
        ? syncPeriodMs
        : 2000.0 * std::pow (62.5 / 2000.0, static_cast<double> (clock));
    period = periodMs * sr / 1000.0;

    // グレインの長さは T の k 倍にする。Blur が約 0.2 より上なら、重なり E × k が 1 を下回らない
    const double k = static_cast<double> (map3 (blur, 0.4f, 0.7f, 1.2f));
    grainLen = juce::jlimit (0.030 * sr, 0.800 * sr, k * period);
    spray    = static_cast<double> (map3 (blur, 0.0f, 1.0f, 4.0f)) * period;
    expected = map3 (blur, 1.0f, 4.5f, 12.0f);
    jitter   = 0.05f + 0.25f * blur;

    fireInterval = period / juce::jmax (1.0e-6, static_cast<double> (expected));
}

// 1 サンプル進める。間隔が来たら 1 を返してグレインを 1 個出させ、次の間隔を決める。出さないときは 0 を返す。
// E の小数の部分は、余分なグレインを確率で出すのではなく、間隔 T/E に含める
int GrainScheduler::tick (juce::Random& rng) noexcept
{
    countdown -= 1.0;
    if (countdown > 0.0)
        return 0;

    // 揺らぎ: (T/E) × (1 + jitter × u)、u は -1〜1 の一様乱数
    const double u = rng.nextDouble() * 2.0 - 1.0;
    double next = fireInterval * (1.0 + static_cast<double> (jitter) * u);
    if (next < 1.0)
        next = 1.0;

    // Clock のランダム化。この 1 回の間隔だけにかけ、あとの間隔には残らない。
    // 正の値: 確率 |v| で、間隔を同じ確率で 2 倍か 0.5 倍にする。
    // 負の値: 間隔に 2^(u × |v|) を掛ける。どちらも 1 サンプルから 4T の間に収める
    if (clockRand != 0.0f)
    {
        const float a = std::abs (clockRand);
        if (clockRand > 0.0f)
        {
            if (rng.nextFloat() < a)
                next *= rng.nextBool() ? 2.0 : 0.5;
        }
        else
        {
            const double u2 = rng.nextDouble() * 2.0 - 1.0;
            next *= std::exp2 (u2 * static_cast<double> (a));
        }
        next = juce::jlimit (1.0, period * 4.0, next);
    }

    countdown += next;
    if (countdown <= 0.0)      // 間隔が急に縮んで、遅れが残ったとき
        countdown = next;

    intervalSum += next;
    intervalSumSq += next * next;
    ++intervalCount;
    ++fireEvents;

    return 1;
}

} // namespace spora
