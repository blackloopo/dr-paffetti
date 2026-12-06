#pragma once
// Kit di fabbrica (pacchetto dentro il plugin) e kit costruiti dai tuoi one-shot.
#include <juce_audio_formats/juce_audio_formats.h>
#include "DrumVoices.h"
#include <map>
#include <mutex>

namespace drp
{
struct KitInfo { juce::String id, name, kind, credit; };

class KitLibrary
{
public:
    KitLibrary();

    // elenco fisso dei kit di fabbrica (l'ordine è quello del parametro KIT)
    static const juce::StringArray& factoryIds();
    static const juce::StringArray& factoryNames();
    static constexpr int USER_KIT_INDEX = 10;

    bool hasPack() const { return ! kitsJson.isVoid(); }
    juce::String packLocation() const { return location; }

    // carica (con cache) un kit di fabbrica; nullptr se non c'è
    KitPtr loadFactory (int index);

    // costruisce un kit dai tuoi file: per ogni slot una lista di file (variazioni)
    KitPtr buildUserKit (const std::array<juce::StringArray, NUM_SLOTS>& files, const std::array<float, NUM_SLOTS>& semis);

    // legge un file di testo dal pacchetto (es. fills.json)
    juce::String readText (const juce::String& name);

    // carica un singolo file audio (mono o stereo), con taglio del silenzio iniziale
    SamplePtr loadFile (const juce::File& f, double maxSeconds = 6.0);

    juce::AudioFormatManager formats;

    // registro di diagnosi: ~/Library/Application Support/Black Loops/Dr Paffetti/registro.txt
    static void log (const juce::String& line);

    static void finishKit (KitData& k);          // crash al contrario, intonazione stimata
    static float estimatePitch (const Sample& s);

private:
    juce::var kitsJson;
    juce::File packFile, folder;
    juce::int64 dataStart = 0;
    juce::String location;
    std::map<juce::String, std::pair<juce::int64, juce::int64>> offsets;   // file -> (offset, dimensione)
    std::map<int, KitPtr> cache;
    std::mutex mutex;

    SamplePtr loadPacked (const juce::String& name);
    SamplePtr decode (std::unique_ptr<juce::InputStream> in, const juce::String& name, double maxSeconds);
    void locate();
};
} // namespace drp
