#pragma once
// Esamina le tue cartelle di one-shot: riconosce cos'è ogni suono (dal nome e dall'ascolto)
// e costruisce i kit per i fill.
#include "Kits.h"
#include <atomic>

namespace drp
{
enum SampleCat
{
    SC_KICK = 0, SC_SNARE, SC_CLAP, SC_RIM, SC_TOM, SC_CONGA, SC_BONGO, SC_CH, SC_OH, SC_RIDE, SC_CRASH, SC_SHAKER, SC_PERC,
    SC_FILL, SC_UNKNOWN, NUM_CATS
};
const char* catName (int c);

struct ScannedSample
{
    juce::String path;
    int cat = SC_UNKNOWN;
    bool byName = false;      // riconosciuto dal nome (true) o dall'ascolto (false)
    float duration = 0, centroid = 0, low = 0, high = 0, flatness = 0, pitch = 0; int bursts = 0;
    float bpm = 0, beats = 0;  // solo per i fill WAV
    juce::String folder;      // cartella che lo contiene
};

class SampleScanner
{
public:
    explicit SampleScanner (KitLibrary& lib);

    // ---- libreria (salvata su disco, così non si riesamina ogni volta) ----
    void load();
    void save() const;
    juce::StringArray folders() const;
    int size() const;
    std::array<int, NUM_CATS> counts() const;
    std::vector<ScannedSample> audioFills() const;      // i tuoi fill WAV
    std::vector<ScannedSample> snapshot() const;

    // esame di una cartella (lento: va chiamato da un thread in background)
    void scanFolder (const juce::File& dir, std::atomic<bool>* cancel = nullptr);
    void removeFolder (const juce::String& dir);
    std::atomic<int> progressDone { 0 }, progressTotal { 0 };
    std::atomic<bool> scanning { false };

    // classificazione (pubbliche per il banco di prova)
    static int classifyByName (const juce::String& fullPath);
    void analyse (ScannedSample& s);
    static int classifyBySound (const ScannedSample& s);

    // ---- costruzione del kit ----
    struct UserKit
    {
        std::array<juce::StringArray, NUM_SLOTS> files;   // per ogni slot: variazioni
        std::array<float, NUM_SLOTS> semis {};
    };
    UserKit buildRandomKit (uint32_t seed) const;
    // cambia il suono di uno slot (dir = +1 / -1) tra quelli adatti
    juce::StringArray nextForSlot (int slot, const juce::String& current, int dir) const;
    static int catForSlot (int slot);

    static juce::File libraryFile();

private:
    KitLibrary& kits;
    std::vector<ScannedSample> items;
    juce::StringArray scannedFolders;
    mutable juce::CriticalSection lock;
    juce::StringArray variationsOf (const ScannedSample& s, const std::vector<ScannedSample>& all) const;
};
} // namespace drp
