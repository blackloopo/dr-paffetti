#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Renderer.h"
#include "Kits.h"
#include "SampleScanner.h"
#include "PlayedFills.h"
#include "AudioFills.h"
#include <atomic>
#include <memory>
#include <map>

#ifndef DRP_VERSION
 #define DRP_VERSION "0.1.0"
#endif

constexpr int NUM_PADS = 12, AUDITION_PAD = 12, FIRST_PAD_NOTE = 12;   // pad sulle note C-1 .. B-1

struct PadSource { int type = 0; juce::String ref; };    // 0 vuoto, 1 fill suonato (id), 2 tuo fill WAV (percorso)
struct PadBank
{
    std::array<std::shared_ptr<drp::RenderedFill>, NUM_PADS + 1> pads;
    std::array<juce::String, NUM_PADS + 1> names;
    uint32_t auditionSerial = 0;
};

class DrPaffettiProcessor : public juce::AudioProcessor,
                            private juce::AudioProcessorValueTreeState::Listener
{
public:
    DrPaffettiProcessor();
    ~DrPaffettiProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Dr. Paffetti"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // ---- azioni dal pannello ----
    void newFill();                 // nuovo fill (con LOCK cambia solo i suoni/variazioni intorno al ritmo)
    void randomizeAll();            // tutto a caso: tipo, forma, quantità
    void setPreview (bool on) { previewOn.store (on); if (! on) previewPos.store (0); }
    bool isPreviewOn() const { return previewOn.load(); }
    void auditionVoice (int voice) { pendingAudition.store (voice); }

    std::shared_ptr<drp::RenderedFill> getCurrent() const { return std::atomic_load (&current); }
    float getDisplayTick() const { return displayTick.load(); }   // -1 = fermo
    double getHostBpm() const { return hostBpm.load(); }
    bool isHostPlaying() const { return hostPlaying.load(); }
    float getLevel() const { return level.load(); }

    // file per il trascinamento in Ableton
    juce::File writeMidiFile();
    juce::File writeAudioFile();
    static juce::File exportFolder();
    juce::String fillDescription() const;

    // per il banco di prova
    void renderNow();
    drp::FillParams currentFillParams() const;
    drp::RenderSettings currentRenderSettings() const;

    uint32_t rhythmSeed = 1, voiceSeed = 1;

    // ---- kit e tuoi campioni ----
    drp::KitLibrary kitLib;
    drp::SampleScanner scanner { kitLib };
    void startScan (const juce::File& dir);
    void newUserKit();                                   // kit a caso dai tuoi campioni
    void stepUserSlot (int slot, int dir);               // cambia il suono di uno slot
    void setUserSlotFiles (int slot, const juce::StringArray& files);
    drp::SampleScanner::UserKit getUserKit() const { const juce::ScopedLock sl (userLock); return userKit; }
    drp::KitPtr getShownKit() const { auto rf = getCurrent(); return rf != nullptr ? rf->sound.kit : nullptr; }

    // ---- fill pronti e pad ----
    drp::PlayedFillLibrary played;
    void setPad (int pad, PadSource src);
    PadSource getPad (int pad) const { const juce::ScopedLock sl (padLock); return padSrc[(size_t) pad]; }
    void auditionSource (PadSource src);                 // ascolta un fill del browser
    void playPad (int pad) { pendingPadPlay.store (pad); }
    std::shared_ptr<PadBank> getPads() const { return std::atomic_load (&padBank); }
    int getPlayingPad() const { return playingPad.load(); }
    float getPadProgress() const { return padProgress.load(); }
    juce::File writePadAudio (int pad);
    juce::File writePadMidi (int pad);
    std::atomic<int> selectedPad { 0 };
    void renderPads();

private:
    void parameterChanged (const juce::String& id, float v) override;
    void markDirty() { dirty.store (true); }
    float pv (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    void publish (std::unique_ptr<drp::RenderedFill>);
    void snapshotLock();

    class RenderThread;
    std::unique_ptr<RenderThread> renderThread;
    friend class RenderThread;
    class ScanThread;
    std::unique_ptr<ScanThread> scanThread;

    drp::SampleScanner::UserKit userKit;
    drp::KitPtr userKitPtr, lastKit;
    bool userKitDirty = true;
    juce::CriticalSection userLock;
    drp::KitPtr resolveKit();

    std::array<PadSource, NUM_PADS + 1> padSrc;
    mutable juce::CriticalSection padLock;
    std::atomic<bool> padsDirty { true };
    std::atomic<uint32_t> auditionCounter { 0 };
    std::shared_ptr<PadBank> padBank;
    std::vector<std::shared_ptr<PadBank>> padGraveyard;
    std::map<juce::String, std::shared_ptr<drp::AudioFill>> wavCache;
    juce::File writeMidiFrom (const drp::RenderedFill& rf, const juce::String& name);
    juce::File writeAudioFrom (const drp::RenderedFill& rf, const juce::String& name);

    std::shared_ptr<drp::RenderedFill> current;
    std::vector<std::shared_ptr<drp::RenderedFill>> graveyard;
    juce::CriticalSection graveLock, lockLock;
    drp::FillParams lockedParams; bool hasLockSnapshot = false;
    std::atomic<bool> dirty { true };
    std::atomic<uint32_t> serialCounter { 0 };

    // thread audio
    std::shared_ptr<drp::RenderedFill> audioRf;
    drp::DrumEngine liveEng;
    drp::MasterChain liveMaster;
    juce::AudioBuffer<float> liveBuf;
    std::atomic<bool> previewOn { false };
    std::atomic<int> previewPos { 0 };
    std::atomic<int> pendingAudition { -1 };
    int manualPos = -1;
    double autoStartedFs = -1.0e9;
    float smoothedGain = 1.0f;
    std::atomic<float> displayTick { -1.0f };
    std::atomic<double> hostBpm { 124.0 }, sampleRateA { 48000.0 };
    std::atomic<bool> hostPlaying { false };
    std::atomic<float> level { 0.0f };
    struct Player { int pad = -1; int pos = 0; };
    std::array<Player, 4> players;
    std::shared_ptr<PadBank> audioPads;
    std::atomic<int> pendingPadPlay { -1 }, playingPad { -1 };
    std::atomic<float> padProgress { 0.0f };
    uint32_t lastAuditionPlayed = 0;
    double padAutoStartedK = -1.0e9;
    double requestedBpm = -1.0;
    void startPlayer (int pad, int offset);

    JUCE_DECLARE_WEAK_REFERENCEABLE (DrPaffettiProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrPaffettiProcessor)
};
