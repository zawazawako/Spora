#pragma once

namespace spora
{

// パラメータの定義。ID はホストの保存データと合わせるので、変えたり消したりしない
struct ParamDesc
{
    enum class Type { Float, Choice, Bool };

    const char* id;          // APVTS のパラメータ ID と同じ
    const char* name;
    Type type;
    float min = 0.0f, max = 1.0f, def = 0.0f;      // Float
    const char* const* choices = nullptr;          // Choice
    int numChoices = 0, defaultIndex = 0;          // Choice
    bool defaultOn = false;                        // Bool
};

// 保存データの互換のため、既存の値は変えない。新しいパラメータは末尾に足す
enum ParamIndex
{
    pClock = 0, pBlur, pAge, pFeed, pSpread, pMix, pPitch,
    pFreeze1, pFreeze2, pFreeze3, pMonoOut, pInputGain, pOutputGain,
    pHaze,
    pChance,
    pClockSync, pSyncDiv, pBpm, pClockRand, pDecay,
    pRelease,
    pFreeze1Level, pFreeze2Level, pFreeze3Level,
    pInputSource,
    numParams
};

} // namespace spora
