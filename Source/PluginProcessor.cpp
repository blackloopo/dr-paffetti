#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace drp;

static const char* groupIds[NUM_GROUPS] = { "sn", "tm", "cy", "kk" };
static const int lengthBeats[3] = { 2, 4, 8 };
static const int autoBars[5] = { 0, 4, 8, 16, 32 };

// parametri che NON richiedono di ristampare il fill
static bool isLiveOnly (const juce::String& id) { return id == "volume" || id == "auto" || id == "padAuto" || id == "padOrder"; }
static const int padAutoBars[5] = { 0, 4, 8, 16, 32 };

// ============================================================================================
class DrPaffettiProcessor::RenderThread : public juce::Thread
{
public:
    explicit RenderThread (DrPaffettiProcessor& p) : juce::Thread ("Dr Paffetti render"), proc (p) {}
    void run() override
    {
        while (! threadShouldExit())
        {
            if (proc.dirty.load())
            {
                // aspetta che le manopole si fermino un attimo
                proc.dirty.store (false);
                wait (35);
                if (proc.dirty.load()) continue;
                proc.renderNow();
            }
            if (proc.padsDirty.load())
            {
                proc.padsDirty.store (false);
                wait (20);
                if (proc.padsDirty.load()) continue;
                proc.renderPads();
            }
            {
                // libera i fill vecchi che nessuno usa più
                const juce::ScopedLock sl (proc.graveLock);
                proc.graveyard.erase (std::remove_if (proc.graveyard.begin(), proc.graveyard.end(),
                                                      [] (auto& p) { return p.use_count() <= 1; }), proc.graveyard.end());
                proc.padGraveyard.erase (std::remove_if (proc.padGraveyard.begin(), proc.padGraveyard.end(),
                                                         [] (auto& p) { return p.use_count() <= 1; }), proc.padGraveyard.end());
            }
            wait (25);
        }
    }
private:
    DrPaffettiProcessor& proc;
};

// ============================================================================================
class DrPaffettiProcessor::ScanThread : public juce::Thread
{
public:
    explicit ScanThread (DrPaffettiProcessor& p) : juce::Thread ("Dr Paffetti scan"), proc (p) {}
    void add (const juce::File& d) { const juce::ScopedLock sl (qLock); queue.add (d); notify(); }
    void run() override
    {
        while (! threadShouldExit())
        {
            juce::File next;
            { const juce::ScopedLock sl (qLock); if (! queue.isEmpty()) next = queue.removeAndReturn (0); }
            if (next.isDirectory())
            {
                proc.scanner.scanFolder (next, &cancel);
                // primo kit appena finito di esaminare, se non ce n'è ancora uno
                bool empty;
                { const juce::ScopedLock sl (proc.userLock); empty = proc.userKit.files[drp::KICK].isEmpty() && proc.userKit.files[drp::SNARE].isEmpty(); }
                if (empty && proc.scanner.size() > 0) proc.newUserKit();
            }
            else wait (200);
        }
    }
    std::atomic<bool> cancel { false };
private:
    DrPaffettiProcessor& proc;
    juce::CriticalSection qLock;
    juce::Array<juce::File> queue;
};

// ============================================================================================
juce::AudioProcessorValueTreeState::ParameterLayout DrPaffettiProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; };
    auto addF = [&] (const char* id, const char* name, float lo, float hi, float def, std::function<String (float, int)> txt = nullptr, float skewCentre = -1.0f)
    {
        NormalisableRange<float> r (lo, hi);
        if (skewCentre > 0) r.setSkewForCentre (skewCentre);
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction (txt != nullptr ? txt : pct)));
    };
    StringArray types;
    for (int i = 0; i < NUM_FILL_TYPES; ++i) types.add (fillTypeName (i));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "type", 1 }, "Fill Type", types, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "length", 1 }, "Length", StringArray { "1/2 BAR", "1 BAR", "2 BAR" }, 1));
    addF ("density", "Density", 0, 1, 0.6f);
    addF ("variation", "Variation", 0, 1, 0.4f);
    addF ("build", "Build", 0, 1, 0.6f);
    addF ("fx", "FX", 0, 1, 0.15f);
    addF ("swing", "Swing", 0, 1, 0.0f, [] (float v, int) { return String (roundToInt (50.0f + v * 25.0f)) + "%"; });
    addF ("humanize", "Humanize", 0, 1, 0.25f);
    addF ("snareAmt", "Snare", 0, 1, 0.5f);
    addF ("tomAmt", "Toms", 0, 1, 0.5f);
    addF ("percAmt", "Perc", 0, 1, 0.5f);
    addF ("cymAmt", "Cymbal", 0, 1, 0.5f);
    addF ("kickAmt", "Kick", 0, 1, 0.4f);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "crash1", 1 }, "Crash On 1", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "revCrash", 1 }, "Reverse Crash", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "lock", 1 }, "Pattern Lock", false));

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "kit", 1 }, "Kit", drp::KitLibrary::factoryNames(), 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "color", 1 }, "Character", StringArray { "CLEAN", "TAPE", "SP-12", "VINYL" }, 1));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key",
                                                   StringArray { "OFF", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", StringArray { "MIN", "MAJ" }, 0));
    const char* gNames[NUM_GROUPS] = { "Snare", "Toms", "Cymbals", "Kick" };
    for (int g = 0; g < NUM_GROUPS; ++g)
    {
        String p (groupIds[g]), n (gNames[g]);
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "Tune", 1 }, n + " Tune", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
                   AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " st"; })));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "Decay", 1 }, n + " Decay", NormalisableRange<float> (0.1f, 1.0f), 1.0f,
                   AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 0.995f ? String ("FULL") : String (roundToInt (v * 100.0f)) + "%"; })));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "Punch", 1 }, n + " Punch", NormalisableRange<float> (-1.0f, 1.0f), 0.0f,
                   AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.005f ? "+" : "") + String (roundToInt (v * 100.0f)); })));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "Level", 1 }, n + " Level", NormalisableRange<float> (-30.0f, 6.0f, 0.1f), 0.0f,
                   AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v <= -29.9f ? String ("OFF") : String (v, 1) + " dB"; })));
    }
    addF ("drive", "Drive", 0, 1, 0.0f);
    addF ("room", "Room", 0, 1, 0.1f);
    addF ("sweep", "Sweep", 0, 1, 0.0f);
    addF ("comp", "Comp", 0, 1, 0.35f);
    addF ("tight", "Tight", 0, 1, 0.85f);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "padAuto", 1 }, "Pad Auto", StringArray { "OFF", "4 BAR", "8 BAR", "16 BAR", "32 BAR" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "padOrder", 1 }, "Pad Order", StringArray { "IN FILA", "A CASO" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "padCrash", 1 }, "Pad Crash On 1", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "volume", 1 }, "Volume", NormalisableRange<float> (-30.0f, 6.0f, 0.1f), 0.0f,
               AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "auto", 1 }, "Auto Fill", StringArray { "OFF", "4 BAR", "8 BAR", "16 BAR", "32 BAR" }, 0));
    return l;
}

DrPaffettiProcessor::DrPaffettiProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "DRP", createLayout())
{
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            apvts.addParameterListener (rp->getParameterID(), this);
    auto now = (uint32_t) juce::Time::currentTimeMillis();
    rhythmSeed = (now % 99991u) + 1u; voiceSeed = ((now / 7u) % 99991u) + 1u;
    scanner.load();
    played.loadFromJson (juce::JSON::parse (kitLib.readText ("fills.json")));
    KitLibrary::log ("Fill suonati: " + juce::String (played.size()));
    // pad di partenza: un giro di stili diversi, fill da una battuta con un po' di corpo
    {
        const char* order[NUM_PADS] = { "FUNK", "SOUL", "LATIN", "AFRO", "FUNK", "NOLA", "HIP HOP", "LATIN", "SOUL", "AFRO", "GOSPEL", "FUNK" };
        std::map<juce::String, int> skip;
        for (int p = 0; p < NUM_PADS; ++p)
        {
            int want = skip[order[p]]; skip[order[p]] += 5;
            for (int i = 0; i < played.size(); ++i)
            {
                auto* f = played.get (i);
                if (f->style == order[p] && f->beats == 4 && f->ev.size() >= 8 && want-- <= 0) { padSrc[(size_t) p] = { 1, f->id }; break; }
            }
        }
    }
    renderThread = std::make_unique<RenderThread> (*this);
    renderThread->startThread (juce::Thread::Priority::low);
    scanThread = std::make_unique<ScanThread> (*this);
    scanThread->startThread (juce::Thread::Priority::background);
}

DrPaffettiProcessor::~DrPaffettiProcessor()
{
    scanThread->cancel.store (true);
    scanThread->stopThread (5000);
    renderThread->stopThread (3000);
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            apvts.removeParameterListener (rp->getParameterID(), this);
}

bool DrPaffettiProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void DrPaffettiProcessor::parameterChanged (const juce::String& id, float v)
{
    if (id == "lock")
    {
        if (v > 0.5f) snapshotLock();
        else { const juce::ScopedLock sl (lockLock); hasLockSnapshot = false; }
    }
    if (! isLiveOnly (id)) { markDirty(); padsDirty.store (true); }
}

void DrPaffettiProcessor::snapshotLock()
{
    auto p = currentFillParams();
    const juce::ScopedLock sl (lockLock);
    if (! hasLockSnapshot) { lockedParams = p; hasLockSnapshot = true; }
}

drp::FillParams DrPaffettiProcessor::currentFillParams() const
{
    FillParams p;
    p.type = juce::jlimit (0, NUM_FILL_TYPES - 1, (int) pv ("type"));
    p.lengthBeats = lengthBeats[juce::jlimit (0, 2, (int) pv ("length"))];
    p.density = pv ("density"); p.variation = pv ("variation"); p.build = pv ("build"); p.fx = pv ("fx");
    p.snare = pv ("snareAmt"); p.toms = pv ("tomAmt"); p.perc = pv ("percAmt"); p.cymbal = pv ("cymAmt");
    p.kick = pv ("kickAmt");
    p.crashOn1 = pv ("crash1") > 0.5f; p.revCrash = pv ("revCrash") > 0.5f;
    p.rhythmSeed = rhythmSeed; p.voiceSeed = voiceSeed;
    return p;
}

drp::RenderSettings DrPaffettiProcessor::currentRenderSettings() const
{
    RenderSettings s;
    s.sound.character = s.master.character = juce::jlimit (0, NUM_CHARACTERS - 1, (int) pv ("color"));
    s.sound.keyRoot = (int) pv ("key") - 1;
    s.sound.minor = (int) pv ("scale") == 0;
    for (int g = 0; g < NUM_GROUPS; ++g)
    {
        juce::String p (groupIds[g]);
        auto& gs = s.sound.group[(size_t) g];
        gs.tuneSemis = apvts.getRawParameterValue (p + "Tune")->load();
        gs.decay = apvts.getRawParameterValue (p + "Decay")->load();
        gs.punch = apvts.getRawParameterValue (p + "Punch")->load();
        const float db = apvts.getRawParameterValue (p + "Level")->load();
        gs.gain = db <= -29.9f ? 0.0f : juce::Decibels::decibelsToGain (db);
    }
    s.master.drive = pv ("drive"); s.master.room = pv ("room"); s.master.comp = pv ("comp");
    s.swing = pv ("swing"); s.humanize = pv ("humanize"); s.sweep = pv ("sweep");
    s.groove = 0.0f;   // niente groove prima del fill: si sente solo il fill
    s.bpm = juce::jlimit (40.0, 300.0, hostBpm.load());
    s.sampleRate = sampleRateA.load();
    return s;
}

void DrPaffettiProcessor::renderNow()
{
    auto p = currentFillParams();
    FillParams locked; bool useLock = false;
    {
        const juce::ScopedLock sl (lockLock);
        if (pv ("lock") > 0.5f && hasLockSnapshot) { locked = lockedParams; useLock = true; }
    }
    auto fill = FillGenerator::generate (p, useLock ? &locked : nullptr);
    auto s = currentRenderSettings();
    s.sound.kit = resolveKit();
    auto rf = Renderer::render (fill, s, voiceSeed);
    publish (std::move (rf));
}

drp::KitPtr DrPaffettiProcessor::resolveKit()
{
    static juce::CriticalSection resolveLock;     // generatore e pad possono chiederlo insieme
    const juce::ScopedLock rl (resolveLock);
    const int idx = (int) pv ("kit");
    KitPtr k;
    if (idx == KitLibrary::USER_KIT_INDEX)
    {
        SampleScanner::UserKit uk; bool dirtyNow;
        { const juce::ScopedLock sl (userLock); uk = userKit; dirtyNow = userKitDirty; userKitDirty = false; }
        if (dirtyNow || userKitPtr == nullptr) userKitPtr = kitLib.buildUserKit (uk.files, uk.semis);
        k = userKitPtr;
        // kit vuoto (nessuna cartella esaminata): si sente lo STUDIO intanto
        bool any = false;
        for (int v = 0; v < NUM_SLOTS; ++v) if (! k->slots[(size_t) v].empty()) any = true;
        if (! any) k = kitLib.loadFactory (0);
    }
    else k = kitLib.loadFactory (idx);
    if (k == nullptr) k = lastKit;
    if (k == nullptr) k = std::make_shared<KitData>();   // nessun pacchetto trovato: silenzio, ma niente crash
    lastKit = k;
    return k;
}

void DrPaffettiProcessor::startScan (const juce::File& dir) { scanThread->add (dir); }

void DrPaffettiProcessor::newUserKit()
{
    auto k = scanner.buildRandomKit ((uint32_t) juce::Random::getSystemRandom().nextInt());
    { const juce::ScopedLock sl (userLock); userKit = k; userKitDirty = true; }
    // il parametro si cambia dal thread dei messaggi (la scansione gira in background)
    juce::MessageManager::callAsync ([safe = juce::WeakReference<DrPaffettiProcessor> (this)]
    {
        if (safe == nullptr) return;
        if (auto* p = safe->apvts.getParameter ("kit")) p->setValueNotifyingHost (p->convertTo0to1 ((float) KitLibrary::USER_KIT_INDEX));
        safe->markDirty();
    });
    markDirty();
}

void DrPaffettiProcessor::stepUserSlot (int slot, int dir)
{
    if (slot < 0 || slot >= NUM_SLOTS) return;
    juce::String cur;
    { const juce::ScopedLock sl (userLock); cur = userKit.files[(size_t) slot].isEmpty() ? juce::String() : userKit.files[(size_t) slot][0]; }
    auto next = scanner.nextForSlot (slot, cur, dir);
    if (next.isEmpty()) return;
    setUserSlotFiles (slot, next);
}

void DrPaffettiProcessor::setUserSlotFiles (int slot, const juce::StringArray& files)
{
    { const juce::ScopedLock sl (userLock); userKit.files[(size_t) slot] = files; userKitDirty = true; }
    markDirty();
}

void DrPaffettiProcessor::publish (std::unique_ptr<drp::RenderedFill> rf)
{
    rf->serial = ++serialCounter;
    std::shared_ptr<RenderedFill> sp (rf.release());
    {
        const juce::ScopedLock sl (graveLock);
        graveyard.push_back (sp);
    }
    std::atomic_store (&current, sp);
}

void DrPaffettiProcessor::newFill()
{
    juce::Random r;
    voiceSeed = (uint32_t) r.nextInt (99990) + 1u;
    if (pv ("lock") < 0.5f) rhythmSeed = (uint32_t) r.nextInt (99990) + 1u;
    markDirty();
}

void DrPaffettiProcessor::randomizeAll()
{
    juce::Random r;
    auto set = [this] (const char* id, float v) { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    if (pv ("lock") > 0.5f) set ("lock", 0.0f);
    set ("type", (float) r.nextInt (NUM_FILL_TYPES));
    set ("density", 0.3f + 0.65f * r.nextFloat());
    set ("variation", r.nextFloat());
    set ("build", 0.3f + 0.7f * r.nextFloat());
    set ("fx", r.nextFloat() * 0.5f);
    set ("swing", r.nextFloat() < 0.5f ? 0.0f : r.nextFloat() * 0.6f);
    for (auto id : { "snareAmt", "tomAmt", "percAmt", "cymAmt" }) set (id, 0.25f + 0.6f * r.nextFloat());
    set ("kickAmt", r.nextFloat() * 0.8f);
    set ("revCrash", r.nextFloat() < 0.3f ? 1.0f : 0.0f);
    rhythmSeed = (uint32_t) r.nextInt (99990) + 1u;
    voiceSeed = (uint32_t) r.nextInt (99990) + 1u;
    markDirty();
}

// ============================================================================================
void DrPaffettiProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    if (std::abs (sampleRateA.load() - sampleRate) > 0.5 || getCurrent() == nullptr)
    {
        sampleRateA.store (sampleRate);
        renderNow();          // la prima stampa subito, così il suono c'è dal primo blocco
        renderPads();
    }
    if (getPads() == nullptr) renderPads();
    liveEng.prepare (sampleRate);
    liveMaster.prepare (sampleRate, samplesPerBlock);
    liveBuf.setSize (2, juce::jmax (512, samplesPerBlock));
    audioRf = getCurrent();
    if (audioRf != nullptr) liveEng.setSound (audioRf->sound);
    manualPos = -1;
}

void DrPaffettiProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (buffer.getNumChannels() < 2) return;
    const double sr = getSampleRate() > 0 ? getSampleRate() : sampleRateA.load();

    // nuovo fill stampato?
    auto latest = std::atomic_load (&current);
    if (latest != nullptr && latest != audioRf)
    {
        audioRf = latest;
        liveEng.setSound (audioRf->sound);
    }
    auto* rf = audioRf.get();

    // tempo del progetto
    double bpm = hostBpm.load(), ppq = 0; bool playing = false; double beatsPerBar = 4.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) ppq = *q;
            playing = pos->getIsPlaying();
            if (auto ts = pos->getTimeSignature()) if (ts->numerator > 0 && ts->denominator > 0) beatsPerBar = ts->numerator * 4.0 / ts->denominator;
        }
    bpm = juce::jlimit (40.0, 300.0, bpm);
    if (std::abs (bpm - hostBpm.load()) > 0.005) hostBpm.store (bpm);
    if (rf != nullptr && std::abs (rf->bpm - bpm) > 0.01) { markDirty(); }
    {
        auto latestPads = std::atomic_load (&padBank);
        if (latestPads != nullptr && latestPads != audioPads)
        {
            audioPads = latestPads;
            // un fill da ascoltare appena pronto
            if (audioPads->auditionSerial != lastAuditionPlayed && audioPads->pads[AUDITION_PAD] != nullptr)
            { lastAuditionPlayed = audioPads->auditionSerial; startPlayer (AUDITION_PAD, 0); }
        }
        if (audioPads != nullptr && audioPads->pads[0] != nullptr && std::abs (audioPads->pads[0]->bpm - bpm) > 0.01) padsDirty.store (true);
    }
    hostPlaying.store (playing);
    const double spb = 60.0 / bpm * sr;

    // ---- note MIDI: C0 (24) = suona il fill, le altre = voci singole (mappa General MIDI) ----
    liveBuf.setSize (2, n, false, false, true);
    liveBuf.clear();
    int pos = 0;
    auto renderLive = [&] (int upTo) { if (upTo > pos) { liveEng.render (liveBuf.getWritePointer (0, pos), liveBuf.getWritePointer (1, pos), upTo - pos); pos = upTo; } };
    int manualStartAt = -1;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! m.isNoteOn()) continue;
        const int at = juce::jlimit (0, n, meta.samplePosition);
        renderLive (at);
        if (m.getNoteNumber() == 24) { manualStartAt = at; continue; }
        if (m.getNoteNumber() >= FIRST_PAD_NOTE && m.getNoteNumber() < FIRST_PAD_NOTE + NUM_PADS) { startPlayer (m.getNoteNumber() - FIRST_PAD_NOTE, at); continue; }
        const int v = voiceForNote (m.getNoteNumber());
        if (v >= 0) liveEng.trigger (v, m.getFloatVelocity());
    }
    if (int a = pendingAudition.exchange (-1); a >= 0) liveEng.trigger (a, 0.85f);
    renderLive (n);
    if (rf != nullptr)
    {
        MasterSettings ms = rf->master; ms.volume = 1.0f;
        liveMaster.process (liveBuf, 0, n, ms);
    }
    for (int ch = 0; ch < 2; ++ch) buffer.addFrom (ch, 0, liveBuf, ch, 0, n);

    // ---- riproduzione del fill ----
    float disp = -1.0f;
    if (rf != nullptr && rf->audio.getNumSamples() > 0)
    {
        const auto& A = rf->audio;
        const int alen = A.getNumSamples();
        const double fillBeats = (double) rf->fill.lengthTicks / TPB;
        auto addFrom = [&] (int dstStart, int srcStart, int count)
        {
            if (srcStart < 0) { dstStart -= srcStart; count += srcStart; srcStart = 0; }
            count = juce::jmin (count, alen - srcStart, n - dstStart);
            if (count <= 0) return;
            for (int ch = 0; ch < 2; ++ch) buffer.addFrom (ch, dstStart, A, ch, srcStart, count);
        };

        // AUTO: un fill alla fine di ogni giro di N battute
        const int bars = autoBars[juce::jlimit (0, 4, (int) pv ("auto"))];
        if (playing && bars > 0)
        {
            const double phrase = bars * beatsPerBar;
            const double fsOff = phrase - fillBeats;
            const double k = std::floor ((ppq - fsOff) / phrase);
            const double fs = k * phrase + fsOff;
            const int off0 = (int) std::llround ((ppq - fs) * spb);
            // la coda (crash sull'uno) suona solo se quel fill l'abbiamo davvero fatto partire
            if (off0 >= 0 && off0 < rf->fillSamples) autoStartedFs = fs;
            if (off0 < rf->fillSamples || std::abs (autoStartedFs - fs) < 1e-6) addFrom (0, off0, n);
            const int startNext = (int) std::llround ((fs + phrase - ppq) * spb);
            if (startNext < n) { addFrom (startNext, 0, n - startNext); autoStartedFs = fs + phrase; }
            if (off0 >= 0 && off0 < rf->fillSamples) disp = (float) (off0 / (spb / TPB));
        }

        // nota C0: il fill parte subito
        if (manualStartAt >= 0) { addFrom (manualStartAt, 0, n - manualStartAt); manualPos = n - manualStartAt; }
        else if (manualPos >= 0)
        {
            addFrom (0, manualPos, n);
            manualPos += n;
            if (manualPos >= alen) manualPos = -1;
        }
        if (manualPos >= 0 && manualPos < rf->fillSamples) disp = (float) (manualPos / (spb / TPB));

        // PLAY dal pannello (solo a trasporto fermo): groove + fill in loop
        if (previewOn.load() && ! playing && rf->preview.getNumSamples() > 0)
        {
            const auto& P = rf->preview;
            const int plen = P.getNumSamples();
            int pp = previewPos.load() % plen;
            int done = 0;
            while (done < n)
            {
                const int c = juce::jmin (n - done, plen - pp);
                for (int ch = 0; ch < 2; ++ch) buffer.addFrom (ch, done, P, ch, pp, c);
                done += c; pp = (pp + c) % plen;
            }
            previewPos.store (pp);
            const int inFill = pp - rf->previewFillStart;
            if (inFill >= 0 && inFill < rf->fillSamples) disp = (float) (inFill / (spb / TPB));
        }
    }
    displayTick.store (disp);

    // ---- pad: fill pronti ----
    if (int pp = pendingPadPlay.exchange (-1); pp >= 0) startPlayer (pp, 0);
    if (audioPads != nullptr)
    {
        // AUTO dai pad: alla fine di ogni giro di N battute, in fila o a caso
        const int pbars = padAutoBars[juce::jlimit (0, 4, (int) pv ("padAuto"))];
        if (playing && pbars > 0)
        {
            std::array<int, NUM_PADS> filled {}; int nf = 0;
            for (int p = 0; p < NUM_PADS; ++p) if (audioPads->pads[(size_t) p] != nullptr) filled[(size_t) nf++] = p;
            if (nf > 0)
            {
                const bool rnd = (int) pv ("padOrder") == 1;
                auto choose = [&] (double k) -> int
                {
                    const auto ki = (juce::int64) k;
                    if (! rnd) return filled[(size_t) (((ki % nf) + nf) % nf)];
                    uint32_t h = (uint32_t) (ki * 2654435761u) ^ 0x9e3779b9u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
                    return filled[(size_t) (h % (uint32_t) nf)];
                };
                const double phrase = pbars * beatsPerBar;
                const double k = std::floor (ppq / phrase);
                for (double kk : { k - 1.0, k })
                {
                    const int pad = choose (kk);
                    const auto& prf = audioPads->pads[(size_t) pad];
                    const double fb = (double) prf->fill.lengthTicks / TPB;
                    const double fs = kk * phrase + phrase - fb;
                    const int off0 = (int) std::llround ((ppq - fs) * spb);
                    const int alen = prf->audio.getNumSamples();
                    if (off0 >= alen || off0 + n <= 0) continue;
                    // la coda di un fill si sente solo se quel fill è partito davvero
                    if (off0 >= 0 && off0 < prf->fillSamples) padAutoStartedK = kk;
                    if (off0 >= prf->fillSamples && std::abs (padAutoStartedK - kk) > 0.5) continue;
                    if (off0 < 0) padAutoStartedK = kk;
                    const int src0 = juce::jmax (0, off0), dst0 = juce::jmax (0, -off0);
                    const int cnt = juce::jmin (n - dst0, alen - src0);
                    for (int ch = 0; ch < 2 && cnt > 0; ++ch) buffer.addFrom (ch, dst0, prf->audio, ch, src0, cnt);
                    if (off0 + n > 0 && off0 < prf->fillSamples) { playingPad.store (pad); padProgress.store ((float) juce::jmax (0, off0) / (float) prf->fillSamples); }
                }
            }
        }
        // pad suonati da nota o dal pannello
        bool any = false;
        for (auto& pl : players)
        {
            if (pl.pad < 0) continue;
            const auto& prf = audioPads->pads[(size_t) pl.pad];
            if (prf == nullptr) { pl.pad = -1; continue; }
            const int alen = prf->audio.getNumSamples();
            const int dst0 = pl.pos < 0 ? -pl.pos : 0, src0 = juce::jmax (0, pl.pos);
            const int cnt = juce::jmin (n - dst0, alen - src0);
            for (int ch = 0; ch < 2 && cnt > 0; ++ch) buffer.addFrom (ch, dst0, prf->audio, ch, src0, cnt);
            if (src0 < prf->fillSamples) { playingPad.store (pl.pad); padProgress.store ((float) src0 / (float) prf->fillSamples); any = true; }
            pl.pos += n;
            if (pl.pos >= alen) pl.pad = -1;
        }
        if (! any && ! (playing && (int) pv ("padAuto") > 0)) playingPad.store (-1);
    }

    // ---- volume e protezione ----
    const float target = juce::Decibels::decibelsToGain (pv ("volume"));
    float pk = 0.0f;
    auto* L = buffer.getWritePointer (0); auto* R = buffer.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        smoothedGain += (target - smoothedGain) * 0.002f;
        float l = L[i] * smoothedGain, r = R[i] * smoothedGain;
        if (std::abs (l) > 0.9f) l = std::copysign (0.9f + 0.1f * std::tanh ((std::abs (l) - 0.9f) * 10.0f), l);
        if (std::abs (r) > 0.9f) r = std::copysign (0.9f + 0.1f * std::tanh ((std::abs (r) - 0.9f) * 10.0f), r);
        L[i] = l; R[i] = r;
        pk = juce::jmax (pk, std::abs (l), std::abs (r));
    }
    level.store (juce::jmax (pk, level.load() * 0.85f));
}

// ============================================================================================
juce::File DrPaffettiProcessor::exportFolder()
{
    auto f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
#if JUCE_MAC
                 .getChildFile ("Application Support")
#endif
                 .getChildFile ("Black Loops").getChildFile ("Dr Paffetti").getChildFile ("Fill esportati");
    f.createDirectory();
    return f;
}

juce::String DrPaffettiProcessor::fillDescription() const
{
    auto rf = getCurrent();
    juce::String t = fillTypeName ((int) pv ("type"));
    const int beats = rf != nullptr ? rf->fill.lengthTicks / TPB : 4;
    juce::String len = beats == 2 ? "half bar" : beats == 4 ? "1 bar" : "2 bar";
    return "Dr Paffetti " + t + " " + len + " " + juce::String (juce::roundToInt (rf != nullptr ? rf->bpm : 124.0)) + "bpm "
           + juce::String ((int) (rhythmSeed % 1000)) + "-" + juce::String ((int) (voiceSeed % 1000));
}

juce::File DrPaffettiProcessor::writeAudioFrom (const drp::RenderedFill& rf, const juce::String& name)
{
    auto file = exportFolder().getNonexistentChildFile (juce::File::createLegalFileName (name), ".wav", false);
    juce::AudioBuffer<float> out (rf.audio);
    out.applyGain (juce::Decibels::decibelsToGain (pv ("volume")));
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (file.createOutputStream());
    if (os == nullptr) return {};
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), rf.sampleRate, 2, 24, {}, 0));
    if (w == nullptr) return {};
    os.release();
    w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
    w.reset();
    return file;
}

juce::File DrPaffettiProcessor::writeMidiFrom (const drp::RenderedFill& rf, const juce::String& name)
{
    if (rf.timed.empty()) return {};
    const int ppqn = 960;
    const double spb = 60.0 / rf.bpm * rf.sampleRate;
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / rf.bpm)), 0);
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
    for (auto& te : rf.timed)
    {
        double beats = te.samplePos / spb;
        if (te.ev.voice == REVCRASH) beats = juce::jmax (0.0, beats - rf.revCrashSamples / spb);
        const double t = beats * ppqn;
        const int note = gmNote (te.ev.voice);
        const auto vel = (juce::uint8) juce::jlimit (1, 127, juce::roundToInt (te.ev.vel * 127.0f));
        seq.addEvent (juce::MidiMessage::noteOn (10, note, vel), t);
        seq.addEvent (juce::MidiMessage::noteOff (10, note), t + ppqn / 8.0);
    }
    seq.updateMatchedPairs();
    juce::MidiFile mf; mf.setTicksPerQuarterNote (ppqn);
    mf.addTrack (seq);
    auto file = exportFolder().getNonexistentChildFile (juce::File::createLegalFileName (name), ".mid", false);
    juce::FileOutputStream os (file);
    if (! os.openedOk()) return {};
    mf.writeTo (os);
    return file;
}

juce::File DrPaffettiProcessor::writeAudioFile() { auto rf = getCurrent(); return rf != nullptr ? writeAudioFrom (*rf, fillDescription()) : juce::File(); }
juce::File DrPaffettiProcessor::writeMidiFile()  { auto rf = getCurrent(); return rf != nullptr ? writeMidiFrom (*rf, fillDescription()) : juce::File(); }

juce::File DrPaffettiProcessor::writePadAudio (int pad)
{
    auto b = getPads();
    if (b == nullptr || b->pads[(size_t) pad] == nullptr) return {};
    return writeAudioFrom (*b->pads[(size_t) pad], "Dr Paffetti " + b->names[(size_t) pad] + " " + juce::String (juce::roundToInt (b->pads[(size_t) pad]->bpm)) + "bpm");
}

juce::File DrPaffettiProcessor::writePadMidi (int pad)
{
    auto b = getPads();
    if (b == nullptr || b->pads[(size_t) pad] == nullptr) return {};
    return writeMidiFrom (*b->pads[(size_t) pad], "Dr Paffetti " + b->names[(size_t) pad] + " " + juce::String (juce::roundToInt (b->pads[(size_t) pad]->bpm)) + "bpm");
}

// ============================================================================================
void DrPaffettiProcessor::startPlayer (int pad, int offset)
{
    // libero, altrimenti il più avanti
    Player* best = nullptr;
    for (auto& p : players) if (p.pad < 0) { best = &p; break; }
    if (best == nullptr) { best = &players[0]; for (auto& p : players) if (p.pos > best->pos) best = &p; }
    best->pad = pad; best->pos = -offset;
}

void DrPaffettiProcessor::setPad (int pad, PadSource src)
{
    if (pad < 0 || pad > NUM_PADS) return;
    { const juce::ScopedLock sl (padLock); padSrc[(size_t) pad] = src; }
    padsDirty.store (true);
}

void DrPaffettiProcessor::auditionSource (PadSource src)
{
    { const juce::ScopedLock sl (padLock); padSrc[AUDITION_PAD] = src; }
    ++auditionCounter;
    padsDirty.store (true);
}

void DrPaffettiProcessor::renderPads()
{
    auto bank = std::make_shared<PadBank>();
    bank->auditionSerial = auditionCounter.load();
    std::array<PadSource, NUM_PADS + 1> src;
    { const juce::ScopedLock sl (padLock); src = padSrc; }
    auto s = currentRenderSettings();
    s.sound.kit = resolveKit();
    s.makePreview = false;
    const float tight = pv ("tight");
    const bool crash = pv ("padCrash") > 0.5f;
    for (int p = 0; p <= NUM_PADS; ++p)
    {
        const auto& ps = src[(size_t) p];
        if (ps.type == 1)
        {
            const int idx = played.indexOf (ps.ref);
            if (idx < 0) continue;
            const auto& pf = *played.get (idx);
            auto rf = Renderer::render (PlayedFillLibrary::toFill (pf, tight, crash, crash), s, 1);
            bank->pads[(size_t) p] = std::shared_ptr<RenderedFill> (rf.release());
            bank->names[(size_t) p] = pf.displayName();
        }
        else if (ps.type == 2)
        {
            auto it = wavCache.find (ps.ref);
            std::shared_ptr<AudioFill> af = it != wavCache.end() ? it->second : AudioFills::load (kitLib, ps.ref);
            if (af == nullptr) continue;
            wavCache[ps.ref] = af;
            auto rf = std::make_shared<RenderedFill>();
            rf->bpm = s.bpm; rf->sampleRate = s.sampleRate; rf->sound = s.sound;
            AudioFills::render (*af, s.bpm, s.sampleRate, rf->audio, rf->fillSamples);
            rf->fill.lengthTicks = juce::jmax (1, juce::roundToInt (af->beats * TPB));
            // anche i tuoi fill passano dal colore, drive e compressore
            MasterChain mc; mc.prepare (s.sampleRate, 512);
            for (int x = 0; x < rf->audio.getNumSamples(); x += 512) mc.process (rf->audio, x, juce::jmin (512, rf->audio.getNumSamples() - x), s.master);
            Renderer::softLimit (rf->audio);
            rf->peak = rf->audio.getMagnitude (0, rf->audio.getNumSamples());
            bank->pads[(size_t) p] = rf;
            bank->names[(size_t) p] = af->name;
        }
    }
    {
        const juce::ScopedLock sl (graveLock);
        padGraveyard.push_back (bank);
    }
    std::atomic_store (&padBank, bank);
}

// ============================================================================================
void DrPaffettiProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("rhythmSeed", (int) rhythmSeed, nullptr);
    state.setProperty ("voiceSeed", (int) voiceSeed, nullptr);
    {
        const juce::ScopedLock sl (lockLock);
        state.setProperty ("hasLock", hasLockSnapshot, nullptr);
        state.setProperty ("lkType", lockedParams.type, nullptr);
        state.setProperty ("lkLen", lockedParams.lengthBeats, nullptr);
        state.setProperty ("lkDens", lockedParams.density, nullptr);
        state.setProperty ("lkVar", lockedParams.variation, nullptr);
        state.setProperty ("lkSeed", (int) lockedParams.rhythmSeed, nullptr);
    }
    {
        const juce::ScopedLock sl (userLock);
        juce::ValueTree uk ("USERKIT");
        for (int v = 0; v < NUM_SLOTS; ++v)
        {
            juce::ValueTree sv ("SLOT");
            sv.setProperty ("id", slotId (v), nullptr);
            sv.setProperty ("semis", userKit.semis[(size_t) v], nullptr);
            sv.setProperty ("files", userKit.files[(size_t) v].joinIntoString ("\n"), nullptr);
            uk.appendChild (sv, nullptr);
        }
        state.removeChild (state.getChildWithName ("USERKIT"), nullptr);
        state.appendChild (uk, nullptr);
    }
    {
        const juce::ScopedLock sl (padLock);
        juce::ValueTree pads ("PADS");
        for (int p = 0; p < NUM_PADS; ++p)
        {
            juce::ValueTree pv1 ("PAD");
            pv1.setProperty ("type", padSrc[(size_t) p].type, nullptr);
            pv1.setProperty ("ref", padSrc[(size_t) p].ref, nullptr);
            pads.appendChild (pv1, nullptr);
        }
        state.removeChild (state.getChildWithName ("PADS"), nullptr);
        state.appendChild (pads, nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void DrPaffettiProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto state = juce::ValueTree::fromXml (*xml);
    rhythmSeed = (uint32_t) (int) state.getProperty ("rhythmSeed", (int) rhythmSeed);
    voiceSeed = (uint32_t) (int) state.getProperty ("voiceSeed", (int) voiceSeed);
    {
        const juce::ScopedLock sl (lockLock);
        hasLockSnapshot = state.getProperty ("hasLock", false);
        lockedParams = currentFillParams();
        lockedParams.type = state.getProperty ("lkType", 0);
        lockedParams.lengthBeats = state.getProperty ("lkLen", 4);
        lockedParams.density = state.getProperty ("lkDens", 0.6f);
        lockedParams.variation = state.getProperty ("lkVar", 0.4f);
        lockedParams.rhythmSeed = (uint32_t) (int) state.getProperty ("lkSeed", 1);
    }
    if (auto uk = state.getChildWithName ("USERKIT"); uk.isValid())
    {
        const juce::ScopedLock sl (userLock);
        for (auto sv : uk)
            for (int v = 0; v < NUM_SLOTS; ++v)
                if (sv.getProperty ("id").toString() == slotId (v))
                {
                    userKit.semis[(size_t) v] = (float) (double) sv.getProperty ("semis", 0.0);
                    userKit.files[(size_t) v] = juce::StringArray::fromLines (sv.getProperty ("files").toString());
                    userKit.files[(size_t) v].removeEmptyStrings();
                }
        userKitDirty = true;
    }
    if (auto pads = state.getChildWithName ("PADS"); pads.isValid())
    {
        const juce::ScopedLock sl (padLock);
        for (int p = 0; p < NUM_PADS && p < pads.getNumChildren(); ++p)
            padSrc[(size_t) p] = { (int) pads.getChild (p).getProperty ("type", 0), pads.getChild (p).getProperty ("ref").toString() };
    }
    apvts.replaceState (state);
    markDirty();
    padsDirty.store (true);
}

juce::AudioProcessorEditor* DrPaffettiProcessor::createEditor() { return new DrPaffettiEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DrPaffettiProcessor(); }
