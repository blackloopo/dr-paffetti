#pragma once
// I tuoi fill WAV: lunghezza in battute e tempo, poi messa a tempo "a fette" (ogni colpo resta intatto).
#include "Kits.h"

namespace drp
{
struct AudioFill
{
    juce::String path, name;
    double srcBpm = 120.0, beats = 4.0;
    SamplePtr sample;
    std::vector<int> onsets;     // inizio dei colpi, in campioni del file
};

class AudioFills
{
public:
    // tempo e battute: prima dal nome del file ("124bpm", "_124_"), altrimenti dalla durata
    static void estimateTempo (const juce::String& fileName, double durationSec, double& bpm, double& beats);
    static std::shared_ptr<AudioFill> load (KitLibrary& lib, const juce::String& path);
    // stampa il fill al tempo del progetto (campioni all'uscita)
    static void render (const AudioFill& f, double targetBpm, double sampleRate, juce::AudioBuffer<float>& out, int& fillSamples);
private:
    static std::vector<int> detectOnsets (const Sample& s);
};
} // namespace drp
