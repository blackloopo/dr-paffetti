// Banco di prova: kit veri, fill, riconoscimento dei one-shot, plugin offline, interfaccia.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <iostream>

using namespace drp;

struct FakePlayHead : juce::AudioPlayHead
{
    double bpm = 124, ppq = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing);
        p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 }); return p;
    }
};

static void setP (DrPaffettiProcessor& p, const char* id, float v)
{
    if (auto* prm = p.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

static void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
{
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
    os.release();
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

static void snapshot (juce::Component& c, const juce::File& f)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat png; png.writeImageToStream (img, os);
}

static void pump (int n = 6) { for (int i = 0; i < n; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (40); }

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::File outDir (argc > 1 ? argv[1] : "/tmp/drp_test");
    outDir.createDirectory();
    const double sr = 48000;
    bool bad = false;
    KitLibrary lib;
    std::cout << "Pacchetto: " << lib.packLocation() << "\n";
    if (! lib.hasPack()) { std::cout << "PROBLEMA: kit non trovati\n"; return 1; }

    // ---------- 1. ogni kit: ogni suono a 3 dinamiche ----------
    for (int k = 0; k < KitLibrary::USER_KIT_INDEX; ++k)
    {
        auto kit = lib.loadFactory (k);
        if (kit == nullptr) { std::cout << "PROBLEMA kit " << k << "\n"; bad = true; continue; }
        SoundSettings ss; ss.kit = kit;
        juce::String desc;
        int missing = 0;
        for (int v = 0; v < NUM_VOICES; ++v)
        {
            if (kit->slots[(size_t) v].empty()) { ++missing; continue; }
            int nf = 0; for (auto& l : kit->slots[(size_t) v].layers) nf += (int) l.size();
            if (v <= SNARE || v == CH) desc << voiceName (v) << " " << (int) kit->slots[(size_t) v].layers.size() << "x" << nf / (int) kit->slots[(size_t) v].layers.size() << "  ";
        }
        if (missing > 0) { std::cout << "  PROBLEMA: " << kit->name << " slot vuoti " << missing << "\n"; bad = true; }
        const int per = (int) (sr * 0.55);
        juce::AudioBuffer<float> b (2, per * NUM_SLOTS * 3); b.clear();
        DrumEngine e; e.prepare (sr); e.setSound (ss);
        float maxPk = 0;
        for (int v = 0; v < NUM_SLOTS; ++v)
            for (int vi = 0; vi < 3; ++vi)
            {
                const int at = (v * 3 + vi) * per;
                e.allOff();
                e.trigger (v, 0.3f + 0.35f * (float) vi);
                e.render (b.getWritePointer (0, at), b.getWritePointer (1, at), per);
            }
        maxPk = b.getMagnitude (0, b.getNumSamples());
        writeWav (outDir.getChildFile ("kit_" + kit->id + ".wav"), b, sr);
        std::cout << "  " << kit->name.paddedRight (' ', 12) << " picco " << juce::String (maxPk, 2) << "  " << desc
                  << " pitch tom L/M/H " << juce::roundToInt (kit->slots[TOM_L].pitchHz) << "/" << juce::roundToInt (kit->slots[TOM_M].pitchHz) << "/" << juce::roundToInt (kit->slots[TOM_H].pitchHz) << " Hz\n";
        if (! std::isfinite (maxPk) || maxPk < 0.1f || maxPk > 1.0f) bad = true;
    }

    // ---------- 2. fill: ogni tipo con un kit acustico e una drum machine ----------
    {
        juce::AudioBuffer<float> demo (2, (int) (sr * 200)); demo.clear();
        int demoPos = 0, count = 0;
        const int demoKits[NUM_FILL_TYPES] = { 0, 3, 1, 2, 0, 4, 1, 6, 3, 0, 7, 2 };
        for (int t = 0; t < NUM_FILL_TYPES; ++t)
            for (int lb : { 2, 4, 8 })
            {
                FillParams p; p.type = t; p.lengthBeats = lb; p.rhythmSeed = 2027u + (uint32_t) t; p.voiceSeed = 99u + (uint32_t) t;
                p.density = 0.65f; p.variation = 0.5f; p.kick = 0.5f;
                auto f = FillGenerator::generate (p);
                RenderSettings s; s.bpm = 124; s.sampleRate = sr; s.swing = 0.15f; s.master.room = 0.12f;
                s.sound.kit = lib.loadFactory (demoKits[t]);
                auto rf = Renderer::render (f, s, 7);
                const float pk = rf->peak;
                int nonPost = 0; for (auto& e : f.events) if (! e.post) ++nonPost;
                if (! std::isfinite (pk) || pk < 0.05f || pk > 1.2f || (nonPost == 0 && t != FT_DROP))
                { std::cout << "  PROBLEMA " << fillTypeName (t) << " " << lb << ": picco " << pk << "\n"; bad = true; }
                if (lb == 4)
                {
                    std::cout << "  " << juce::String (fillTypeName (t)).paddedRight (' ', 12) << " (" << s.sound.kit->name << ") " << f.events.size()
                              << " colpi, picco " << juce::String (pk, 2) << "\n";
                    if (demoPos + rf->preview.getNumSamples() < demo.getNumSamples())
                    {
                        for (int ch = 0; ch < 2; ++ch) demo.addFrom (ch, demoPos, rf->preview, ch, 0, rf->preview.getNumSamples());
                        demoPos += rf->preview.getNumSamples();
                    }
                }
                ++count;
            }
        demo.setSize (2, demoPos + (int) sr, true, true);
        writeWav (outDir.getChildFile ("demo_fill.wav"), demo, sr);
        std::cout << "Fill stampati: " << count << "\n";
    }

    // ---------- 2b. demo dei 10 kit: groove + un fill per kit ----------
    {
        juce::AudioBuffer<float> demo (2, (int) (sr * 120)); demo.clear();
        int pos = 0;
        const int types[10] = { FT_TOM_RUN, FT_SNARE_ROLL, FT_TOM_CLIMB, FT_CLAP_ROLL, FT_TOM_RUN, FT_TRIBAL, FT_HOUSE_GHOST, FT_TOM_RUN, FT_HAT_BURST, FT_MIX };
        for (int k = 0; k < KitLibrary::USER_KIT_INDEX; ++k)
        {
            FillParams p; p.type = types[k]; p.lengthBeats = 4; p.rhythmSeed = 31u + (uint32_t) k; p.voiceSeed = 7u; p.density = 0.7f; p.kick = 0.45f;
            RenderSettings s; s.bpm = 122; s.sampleRate = sr; s.swing = 0.12f; s.master.room = 0.12f; s.groove = 0.7f;
            s.sound.kit = lib.loadFactory (k);
            auto rf = Renderer::render (FillGenerator::generate (p), s, 5);
            for (int rep = 0; rep < 2 && pos + rf->preview.getNumSamples() < demo.getNumSamples(); ++rep)
            {
                for (int ch = 0; ch < 2; ++ch) demo.addFrom (ch, pos, rf->preview, ch, 0, rf->preview.getNumSamples());
                pos += rf->preview.getNumSamples();
            }
            std::cout << "  demo kit " << s.sound.kit->name << " (" << fillTypeName (types[k]) << ")\n";
        }
        demo.setSize (2, pos + (int) sr, true, true);
        writeWav (outDir.getChildFile ("demo_kit.wav"), demo, sr);
    }

    // ---------- 3. riconoscimento dei one-shot ----------
    {
        auto lib2 = juce::File ("/tmp/drp_oneshots");
        lib2.deleteRecursively(); lib2.createDirectory();
        struct T { int kit, slot; const char* rel; int expect; };
        // nomi tipici delle librerie, e file senza nome utile (riconosciuti ascoltandoli)
        const T tests[] = {
            { 3, KICK, "808 Kit/BD_808_01.wav", SC_KICK }, { 3, SNARE, "808 Kit/SD 808 tight.wav", SC_SNARE },
            { 3, CLAP, "808 Kit/CP_808.wav", SC_CLAP }, { 3, CH, "808 Kit/HHC 01.wav", SC_CH }, { 3, OH, "808 Kit/OpenHat_808.wav", SC_OH },
            { 4, KICK, "Linn/Kicks/LinnKick.wav", SC_KICK }, { 4, TOM_L, "Linn/Toms/LinnTomLow.wav", SC_TOM },
            { 4, CRASH, "Linn/Cymbals/Crash Linn.wav", SC_CRASH }, { 4, RIDE, "Linn/Cymbals/Ride.wav", SC_RIDE },
            { 0, KICK, "Live Drums/Kick Room 03.wav", SC_KICK }, { 0, SNARE, "Live Drums/Snr Ludwig ghost.wav", SC_SNARE },
            { 0, CONGA_H, "Perc/Conga Hi.wav", SC_CONGA }, { 0, SHAKER, "Perc/Shaker 2.wav", SC_SHAKER },
            { 1, RIM, "Acoustic/Sidestick_02.wav", SC_RIM }, { 1, TOM_H, "Acoustic/Rack Tom 12.wav", SC_TOM },
            // nessun indizio nel nome: deve ascoltarli
            { 0, KICK, "Misc/sample_001.wav", SC_KICK }, { 3, CH, "Misc/sample_002.wav", SC_CH },
            { 0, CRASH, "Misc/sample_003.wav", SC_CRASH }, { 1, SNARE, "Misc/sample_004.wav", SC_SNARE },
            { 4, TOM_M, "Misc/sample_005.wav", SC_TOM }, { 3, KICK, "Misc/sample_006.wav", SC_KICK },
            { 2, OH, "Misc/sample_007.wav", SC_OH }, { 3, CLAP, "Misc/sample_008.wav", SC_CLAP },
            { 0, BONGO, "Misc/sample_009.wav", SC_BONGO }, { 1, KICK, "Misc/sample_010.wav", SC_KICK },
        };
        for (auto& t : tests)
        {
            auto kit = lib.loadFactory (t.kit);
            const auto& lay = kit->slots[(size_t) t.slot].layers.back();
            auto f = lib2.getChildFile (t.rel);
            f.getParentDirectory().createDirectory();
            juce::AudioBuffer<float> b (lay[0]->data);
            if (b.getNumChannels() == 1) { b.setSize (2, b.getNumSamples(), true); b.copyFrom (1, 0, b, 0, 0, b.getNumSamples()); }
            writeWav (f, b, lay[0]->sampleRate);
        }
        // un loop (va scartato)
        { juce::AudioBuffer<float> b (2, (int) (sr * 4)); b.clear(); for (int i = 0; i < b.getNumSamples(); i += 12000) b.setSample (0, i, 0.8f); writeWav (lib2.getChildFile ("Loops/Drum Loop 124bpm.wav"), b, sr); }

        SampleScanner sc (lib);
        sc.scanFolder (lib2);
        auto items = sc.snapshot();
        int ok = 0, n = 0;
        for (auto& t : tests)
        {
            auto path = lib2.getChildFile (t.rel).getFullPathName();
            int got = -1; bool byName = false;
            for (auto& it : items) if (it.path == path) { got = it.cat; byName = it.byName; }
            ++n; if (got == t.expect) ++ok;
            for (auto& it : items) if (it.path == path && ! it.byName)
                std::cout << "      dur " << it.duration << " centr " << (int) it.centroid << " low " << it.low << " high " << it.high << " flat " << it.flatness << " pitch " << (int) it.pitch << " bursts " << it.bursts << "\n";
            std::cout << "  " << juce::String (t.rel).paddedRight (' ', 34) << " -> " << juce::String (got >= 0 ? catName (got) : "(scartato)").paddedRight (' ', 9)
                      << (byName ? " [nome]" : " [ascolto]") << (got == t.expect ? "" : "   <-- atteso " + juce::String (catName (t.expect))) << "\n";
        }
        bool loopSkipped = true; for (auto& it : items) if (it.path.contains ("Loop")) loopSkipped = false;
        std::cout << "Riconoscimento: " << ok << "/" << n << " giusti, loop scartato: " << (loopSkipped ? "SI" : "NO") << "\n";
        if (ok < n - 3 || ! loopSkipped) bad = true;

        // kit costruito dai one-shot
        auto uk = sc.buildRandomKit (12345);
        int filled = 0; for (auto& f : uk.files) if (! f.isEmpty()) ++filled;
        std::cout << "Kit dai tuoi campioni: " << filled << "/" << NUM_SLOTS << " slot pieni\n";
        for (int v : { KICK, SNARE, TOM_L, TOM_M, TOM_H, CH })
            std::cout << "    " << juce::String (voiceName (v)).paddedRight (' ', 6) << " " << (uk.files[(size_t) v].isEmpty() ? juce::String ("-") : juce::File (uk.files[(size_t) v][0]).getFileName())
                      << "  " << juce::String (uk.semis[(size_t) v], 1) << " st\n";
        auto ukit = lib.buildUserKit (uk.files, uk.semis);
        FillParams p; p.type = FT_TOM_RUN;
        RenderSettings s; s.sampleRate = sr; s.sound.kit = ukit;
        auto rf = Renderer::render (FillGenerator::generate (p), s, 3);
        std::cout << "  fill col kit dei tuoi campioni: picco " << rf->peak << "\n";
        if (filled < 10 || rf->peak < 0.05f) bad = true;
    }

    // ---------- 4. il plugin vero: AUTO, nota C0, note GM ----------
    auto proc = std::make_unique<DrPaffettiProcessor>();
    FakePlayHead ph; proc->setPlayHead (&ph);
    proc->setPlayConfigDetails (0, 2, sr, 256);
    proc->prepareToPlay (sr, 256);
    setP (*proc, "type", FT_TOM_RUN); setP (*proc, "auto", 1); setP (*proc, "revCrash", 1); setP (*proc, "kit", 1);
    proc->renderNow();
    {
        const int block = 256;
        const double spb = 60.0 / ph.bpm * sr;
        const int total = (int) (spb * 4 * 9);
        juce::AudioBuffer<float> out (2, total); out.clear();
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        float maxPk = 0;
        for (int pos = 0; pos + block <= total; pos += block)
        {
            ph.ppq = pos / spb;
            midi.clear();
            if ((int) (8 * spb) >= pos && (int) (8 * spb) < pos + block) midi.addEvent (juce::MidiMessage::noteOn (1, 24, (juce::uint8) 100), (int) (8 * spb) - pos);
            if ((int) (4 * spb) >= pos && (int) (4 * spb) < pos + block) midi.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 110), (int) (4 * spb) - pos);
            proc->processBlock (buf, midi);
            for (int ch = 0; ch < 2; ++ch) out.copyFrom (ch, pos, buf, ch, 0, block);
            const float pk = buf.getMagnitude (0, block);
            maxPk = juce::jmax (maxPk, pk);
            if (! std::isfinite (pk)) bad = true;
        }
        writeWav (outDir.getChildFile ("plugin_auto_4bar.wav"), out, sr);
        auto energy = [&] (double b0, double b1) { return out.getRMSLevel (0, (int) (b0 * spb), (int) ((b1 - b0) * spb)); };
        std::cout << "Plugin: picco " << maxPk << "\n";
        std::cout << "  battuta 1 (vuota) " << energy (0.1, 3.9) << " | 2 (rullante GM) " << energy (4, 7.9) << " | 3 (nota C0) " << energy (8.05, 11.9)
                  << " | 4 (AUTO) " << energy (12.05, 15.9) << " | 6 (vuota) " << energy (21, 23.9) << "\n";
        if (energy (12.05, 15.9) < 0.01f || energy (8.05, 11.9) < 0.01f || energy (4, 7.9) < 0.001f || energy (0.1, 3.9) > 0.001f) { std::cout << "  PROBLEMA riproduzione\n"; bad = true; }
    }

    // ---------- 5. export ----------
    {
        auto mid = proc->writeMidiFile(), wav = proc->writeAudioFile();
        std::cout << "MIDI " << mid.getSize() << " byte, WAV " << wav.getSize() << " byte\n";
        if (mid.getSize() < 50 || wav.getSize() < 1000) bad = true;
    }

    // ---------- 6. kit dei tuoi campioni dentro il plugin + stato ----------
    {
        proc->startScan (juce::File ("/tmp/drp_oneshots"));
        for (int i = 0; i < 100 && (proc->scanner.size() == 0 || proc->scanner.scanning.load()); ++i) pump (2);
        pump (10);
        proc->newUserKit();
        pump (4);
        proc->renderNow();
        auto rf = proc->getCurrent();
        std::cout << "MY KIT nel plugin: " << (rf->sound.kit != nullptr ? rf->sound.kit->name : juce::String ("?")) << ", picco fill " << rf->peak << "\n";
        if (rf->sound.kit == nullptr || rf->sound.kit->kind != "user") bad = true;
        juce::MemoryBlock mb; proc->getStateInformation (mb);
        auto p2 = std::make_unique<DrPaffettiProcessor>();
        p2->setStateInformation (mb.getData(), (int) mb.getSize());
        const bool same = p2->getUserKit().files[KICK] == proc->getUserKit().files[KICK] && p2->rhythmSeed == proc->rhythmSeed
                          && (int) p2->apvts.getRawParameterValue ("kit")->load() == KitLibrary::USER_KIT_INDEX;
        std::cout << "Stato ricaricato (anche MY KIT): " << (same ? "SI" : "NO") << "\n";
        if (! same) bad = true;
    }

    // ---------- 6b. fill pronti e pad ----------
    {
        std::cout << "Fill suonati nella libreria: " << proc->played.size() << "\n";
        if (proc->played.size() < 200 || proc->played.size() % 100 == 17 || proc->played.size() == 17) bad = true;
        setP (*proc, "kit", 0);
        proc->renderPads();
        auto bank = proc->getPads();
        int filled = 0; for (int p = 0; p < NUM_PADS; ++p) if (bank->pads[(size_t) p] != nullptr) ++filled;
        std::cout << "Pad pieni: " << filled << "/" << NUM_PADS << "  pad 1: " << bank->names[0] << "\n";
        if (filled != NUM_PADS) bad = true;
        // nota del pad 3 (D-1 = 14) e AUTO dai pad ogni 4 battute
        setP (*proc, "auto", 0); setP (*proc, "padAuto", 1); setP (*proc, "padOrder", 0);
        const int block = 256; const double spb = 60.0 / ph.bpm * sr;
        const int total = (int) (spb * 4 * 10);
        juce::AudioBuffer<float> out (2, total); out.clear(); juce::AudioBuffer<float> buf (2, block); juce::MidiBuffer midi;
        for (int pos = 0; pos + block <= total; pos += block)
        {
            ph.ppq = pos / spb; midi.clear();
            if ((int) (4 * spb) >= pos && (int) (4 * spb) < pos + block) midi.addEvent (juce::MidiMessage::noteOn (1, 14, (juce::uint8) 100), (int) (4 * spb) - pos);
            proc->processBlock (buf, midi);
            for (int ch = 0; ch < 2; ++ch) out.copyFrom (ch, pos, buf, ch, 0, block);
        }
        writeWav (outDir.getChildFile ("plugin_pad.wav"), out, sr);
        auto energy = [&] (double b0, double b1) { return out.getRMSLevel (0, (int) (b0 * spb), (int) ((b1 - b0) * spb)); };
        std::cout << "  battuta 1 " << energy (0.1, 3.9) << " | 2 (nota pad 3) " << energy (4.05, 7.9) << " | 3 " << energy (9, 11.9)
                  << " | 4 (AUTO pad) " << energy (12.05, 15.9) << " | 8 (AUTO pad) " << energy (28.05, 31.9) << "\n";
        if (energy (4.05, 7.9) < 0.01f || energy (12.05, 15.9) < 0.01f || energy (28.05, 31.9) < 0.01f || energy (9, 11.9) > energy (4.05, 7.9) * 0.8f) { std::cout << "  PROBLEMA pad\n"; bad = true; }
        setP (*proc, "padAuto", 0);
        // export di un pad
        auto pw = proc->writePadAudio (0), pm = proc->writePadMidi (0);
        std::cout << "  export pad: WAV " << pw.getSize() << " byte, MIDI " << pm.getSize() << " byte\n";
        if (pw.getSize() < 1000 || pm.getSize() < 50) bad = true;

        // un tuo fill WAV: si stampa il pad 1 a 124 BPM come se fosse un file tuo, poi lo si mette a 120
        auto fdir = juce::File ("/tmp/drp_fills"); fdir.deleteRecursively();
        {
            RenderSettings s; s.bpm = 124; s.sampleRate = sr; s.makePreview = false; s.sound.kit = lib.loadFactory (1);
            auto pf = proc->played.get (proc->played.indexOf (proc->getPad (0).ref));
            auto rf = Renderer::render (PlayedFillLibrary::toFill (*pf, 0.9f, false, false), s, 1);
            juce::AudioBuffer<float> b (2, rf->fillSamples); for (int ch = 0; ch < 2; ++ch) b.copyFrom (ch, 0, rf->audio, ch, 0, rf->fillSamples);
            writeWav (fdir.getChildFile ("Drum Fills/Tom Fill 124bpm.wav"), b, sr);
            writeWav (fdir.getChildFile ("Drum Fills/Snare Roll 03.wav"), b, sr);     // senza BPM nel nome: tempo dalla durata
        }
        SampleScanner sc (lib); sc.scanFolder (fdir);
        auto af = sc.audioFills();
        for (auto& a : af) std::cout << "  tuo fill: " << juce::File (a.path).getFileName() << " -> " << a.bpm << " BPM, " << a.beats << " battiti\n";
        if (af.size() != 2) bad = true;
        auto f = AudioFills::load (lib, af.empty() ? juce::String() : af[0].path);
        if (f != nullptr)
        {
            juce::AudioBuffer<float> o; int fs = 0;
            AudioFills::render (*f, 120.0, sr, o, fs);
            std::cout << "  messo a 120 BPM: " << f->onsets.size() << " colpi trovati, lunghezza fill " << juce::String (fs / sr, 3) << " s (atteso " << juce::String (4 * 60.0 / 120.0, 3) << ")\n";
            writeWav (outDir.getChildFile ("tuo_fill_a_120.wav"), o, sr);
            if (std::abs (fs / sr - 2.0) > 0.01 || f->onsets.size() < 4) bad = true;
        }
        // pad con un tuo fill + stato salvato
        proc->setPad (5, { 2, af.empty() ? juce::String() : af[0].path });
        proc->renderPads();
        juce::MemoryBlock mb; proc->getStateInformation (mb);
        auto p3 = std::make_unique<DrPaffettiProcessor>();
        p3->setStateInformation (mb.getData(), (int) mb.getSize());
        const bool same = p3->getPad (5).type == 2 && p3->getPad (0).ref == proc->getPad (0).ref;
        std::cout << "Pad salvati nel progetto: " << (same ? "SI" : "NO") << "\n";
        if (! same) bad = true;
    }

    // ---------- 7. interfaccia ----------
    {
        setP (*proc, "kit", 0);
        proc->renderNow();
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
        ed->setSize (MainPanel::W, MainPanel::H);
        pump();
        proc->selectedPad.store (5);
        pump();
        snapshot (*ed, outDir.getChildFile ("gui_fill.png"));
        proc->selectedPad.store (0); proc->playPad (0);
        if (auto* dp = dynamic_cast<DrPaffettiEditor*> (ed.get()))
            for (auto* c : dp->getRoot().getChildren())
                if (auto* b = dynamic_cast<PixelButton*> (c); b != nullptr && b->getButtonText() == "GENERATORE") b->triggerClick();
        pump();
        snapshot (*ed, outDir.getChildFile ("gui_studio.png"));
        setP (*proc, "type", FT_TRIBAL); setP (*proc, "kit", 3); setP (*proc, "color", 2);
        proc->renderNow();
        pump();
        snapshot (*ed, outDir.getChildFile ("gui_808.png"));
        // pannello MY SAMPLES
        if (auto* dp = dynamic_cast<DrPaffettiEditor*> (ed.get()))
            for (auto* c : dp->getPanel().getChildren())
                if (auto* b = dynamic_cast<PixelButton*> (c); b != nullptr && b->getButtonText() == "MY SAMPLES") b->triggerClick();
        pump();
        snapshot (*ed, outDir.getChildFile ("gui_samples.png"));
    }

    std::cout << (bad ? "ESITO: CI SONO PROBLEMI\n" : "ESITO: TUTTO OK\n");
    return bad ? 1 : 0;
}
