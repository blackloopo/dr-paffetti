// Host di prova: carica il VST3 compilato come farebbe una DAW
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>

struct PH : juce::AudioPlayHead
{
    double bpm = 128, ppq = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    { PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing); return p; }
};

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::String path = argv[1];
    juce::File out (argc > 2 ? argv[2] : "/tmp");
    juce::VST3PluginFormat fmt;
    juce::OwnedArray<juce::PluginDescription> descs;
    fmt.findAllTypesForFile (descs, path);
    if (descs.isEmpty()) { std::cout << "ERRORE: plugin non trovato\n"; return 1; }
    auto& d = *descs[0];
    std::cout << "Trovato: " << d.name << " | " << d.manufacturerName << " | strumento=" << d.isInstrument
              << " | uscite=" << d.numOutputChannels << " | categoria=" << d.category << "\n";
    juce::String err;
    auto inst = fmt.createInstanceFromDescription (d, 48000, 512, err);
    if (inst == nullptr) { std::cout << "ERRORE creazione: " << err << "\n"; return 1; }
    std::cout << "Parametri: " << inst->getParameters().size() << "\n";
    PH ph; inst->setPlayHead (&ph);
    inst->setPlayConfigDetails (0, 2, 48000, 512);
    inst->prepareToPlay (48000, 512);
    // automatico ogni 4 battute
    for (auto* p : inst->getParameters())
        if (p->getName (64) == "Auto Fill") p->setValueNotifyingHost (0.25f);
    juce::Thread::sleep (400);
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
    const double spb = 60.0 / ph.bpm * 48000.0;
    float peak = 0; int blocks = (int) (spb * 4 * 8 / 512), sound = 0; bool nan = false;
    juce::AudioBuffer<float> rec (2, blocks * 512);
    for (int b = 0; b < blocks; ++b)
    {
        ph.ppq = b * 512 / spb;
        midi.clear();
        if (b == 10) midi.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 120), 5);
        buf.clear(); inst->processBlock (buf, midi);
        const float pk = buf.getMagnitude (0, 512);
        if (! std::isfinite (pk)) nan = true;
        peak = juce::jmax (peak, pk); if (pk > 0.001f) ++sound;
        for (int ch = 0; ch < 2; ++ch) rec.copyFrom (ch, b * 512, buf, ch, 0, 512);
    }
    std::cout << "Audio: picco " << peak << ", blocchi con suono " << sound << "/" << blocks << (nan ? " NaN!" : "") << "\n";
    if (peak < 0.01f) { std::cout << "SILENZIO: il plugin non suona\n"; return 2; }
    {
        juce::WavAudioFormat w; auto f = out.getChildFile ("host_8bar.wav"); f.deleteFile();
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
        std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), 48000, 2, 24, {}, 0)); os.release();
        wr->writeFromAudioSampleBuffer (rec, 0, rec.getNumSamples());
    }
    // interfaccia
    std::unique_ptr<juce::AudioProcessorEditor> ed (inst->createEditorIfNeeded());
    if (ed == nullptr) { std::cout << "ERRORE: nessuna interfaccia\n"; return 1; }
    std::cout << "Interfaccia: " << ed->getWidth() << "x" << ed->getHeight() << "\n";
    juce::MessageManager::getInstance()->runDispatchLoopUntil (1500);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds());
    // quanta parte della finestra è nera (il problema della "finestra nera")
    int black = 0, tot = 0;
    for (int y = 0; y < img.getHeight(); y += 4) for (int x = 0; x < img.getWidth(); x += 4)
    { auto c = img.getPixelAt (x, y); ++tot; if (c.getBrightness() < 0.03f) ++black; }
    std::cout << "Pixel neri nella finestra: " << (100.0 * black / juce::jmax (1, tot)) << "%\n";
    { auto f = out.getChildFile ("host_gui.png"); f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat png; png.writeImageToStream (img, os); }
    ed.reset();
    // stato
    juce::MemoryBlock mb; inst->getStateInformation (mb);
    inst->setStateInformation (mb.getData(), (int) mb.getSize());
    std::cout << "Stato: " << mb.getSize() << " byte, ricaricato\n";
    inst->releaseResources();
    inst.reset();
    std::cout << "HOST OK\n";
    return 0;
}
