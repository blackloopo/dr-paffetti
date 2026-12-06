// Demo: fill suonati da batteristi veri (Groove MIDI Dataset) sui kit veri, con groove house intorno.
#include "../Source/Renderer.h"
#include "../Source/Kits.h"
#include <iostream>
using namespace drp;

int main (int argc, char** argv)
{

    KitLibrary lib;
    auto j = juce::JSON::parse (juce::File (argv[1]));
    auto* fills = j.getProperty ("fills", {}).getArray();
    const double sr = 48000, bpm = 122;
    struct Pick { const char* style; int beats; int kit; int color; float drive; };
    const Pick picks[] = {
        { "FUNK", 4, 0, CH_VINYL, 0.25f }, { "SOUL", 4, 1, CH_TAPE, 0.2f }, { "LATIN", 4, 0, CH_SP12, 0.15f },
        { "AFRO", 4, 4, CH_VINYL, 0.2f },  { "FUNK", 8, 2, CH_TAPE, 0.3f },  { "HIP HOP", 4, 3, CH_SP12, 0.35f },
        { "NOLA", 4, 1, CH_VINYL, 0.2f },  { "GOSPEL", 4, 0, CH_TAPE, 0.2f }, { "FUNK", 4, 6, CH_VINYL, 0.3f },
        { "AFRO", 2, 2, CH_TAPE, 0.2f },   { "LATIN", 4, 4, CH_TAPE, 0.25f }, { "SOUL", 4, 0, CH_SP12, 0.2f },
        { "FUNK", 4, 1, CH_TAPE, 0.2f },   { "HIP HOP", 4, 0, CH_VINYL, 0.3f }, { "AFRO", 4, 2, CH_SP12, 0.2f },
        { "LATIN", 8, 1, CH_VINYL, 0.2f }, { "FUNK", 4, 3, CH_TAPE, 0.3f },  { "SOUL", 4, 2, CH_VINYL, 0.2f },
        { "NOLA", 4, 0, CH_SP12, 0.2f },   { "FUNK", 4, 0, CH_TAPE, 0.25f } };
    juce::AudioBuffer<float> out (2, (int) (sr * 300)); out.clear();
    int pos = 0, n = 0;
    std::map<juce::String, int> used;
    for (auto& pk : picks)
    {
        // il prossimo fill di quello stile e lunghezza, con un po' di corpo (almeno 8 colpi)
        const juce::var* chosen = nullptr; int skip = used[pk.style];
        for (auto& f : *fills)
            if (f.getProperty ("style", {}).toString() == pk.style && (int) f.getProperty ("beats", 0) == pk.beats
                && f.getProperty ("ev", {}).getArray()->size() >= (pk.beats == 2 ? 4 : 8))
            { if (skip-- <= 0) { chosen = &f; break; } }
        if (chosen == nullptr) continue;
        used[pk.style] += 7;   // salta avanti: fill di batteristi diversi
        Fill fill; fill.lengthTicks = pk.beats * TPB;
        // TIGHT: avvicina i colpi alla griglia (sedicesimi con lo swing del batterista, oppure terzine)
        const float tight = argc > 3 ? (float) juce::String (argv[3]).getDoubleValue() : 0.9f;
        std::vector<double> bs;
        for (auto& e : *chosen->getProperty ("ev", {}).getArray()) bs.push_back ((double) e[0]);
        double sw = 0; int nsw = 0, e16 = 0, e12 = 0; double err16 = 0, err12 = 0;
        for (double b : bs)
        {
            const double q = std::round (b * 4) / 4; err16 += std::abs (b - q); err12 += std::abs (b - std::round (b * 3) / 3);
            const double d = b * 4 - std::floor (b * 4);   // posizione dentro il sedicesimo... misura il ritardo dei sedicesimi dispari
            const int k = (int) std::round (b * 4);
            if (k % 2 == 1) { sw += b * 4 - k; ++nsw; }
            juce::ignoreUnused (d, e16, e12);
        }
        const bool triplets = err12 < err16 * 0.75;
        const double swing = nsw > 2 ? juce::jlimit (0.0, 0.33, sw / nsw) : 0.0;   // in frazioni di sedicesimo
        auto grid = [&] (double b)
        {
            if (triplets) return std::round (b * 3) / 3;
            const int k = (int) std::round ((b - (std::fmod (std::floor (b * 4), 2.0) == 1.0 ? swing / 4 : 0.0)) * 4);
            return k / 4.0 + ((k % 2 == 1) ? swing / 4 : 0.0);
        };
        for (auto& e : *chosen->getProperty ("ev", {}).getArray())
        {
            FillEvent fe; fe.beat = (float) (double) e[0]; fe.voice = (int) e[1]; fe.vel = (float) (double) e[2];
            fe.beat = (float) juce::jmax (0.0, (double) fe.beat + (grid (fe.beat) - fe.beat) * tight);
            fe.tick = juce::jlimit (0, fill.lengthTicks - 1, (int) std::round (fe.beat * TPB));
            fill.events.push_back (fe);
        }
        FillEvent cr; cr.tick = fill.lengthTicks; cr.voice = CRASH; cr.vel = 0.85f; cr.post = true; fill.events.push_back (cr);
        FillEvent kk = cr; kk.voice = KICK; kk.vel = 0.9f; fill.events.push_back (kk);
        RenderSettings s; s.bpm = bpm; s.sampleRate = sr; s.groove = 0.8f; s.swing = 0.1f;
        s.sound.kit = lib.loadFactory (pk.kit);
        s.sound.character = s.master.character = pk.color; s.master.drive = pk.drive; s.master.comp = 0.45f; s.master.room = 0.15f;
        auto rf = Renderer::render (fill, s, 1);
        // solo il fill (con la coda del crash), poi una pausa
        const int len = juce::jmin (rf->audio.getNumSamples(), rf->fillSamples + (int) (sr * 1.6));
        for (int ch = 0; ch < 2; ++ch) out.addFrom (ch, pos, rf->audio, ch, 0, len);
        out.applyGainRamp (pos + len - (int) (sr * 0.4), (int) (sr * 0.4), 1.0f, 0.0f);
        pos += len + (int) (sr * 0.7);
        static const char* colors[] = { "CLEAN", "TAPE", "SP-12", "VINYL" };
        std::cout << ++n << ". " << chosen->getProperty ("style", {}).toString() << " ("
                  << chosen->getProperty ("sub", {}).toString() << ", " << chosen->getProperty ("drummer", {}).toString() << ")  "
                  << pk.beats / 4.0 << " battute  kit " << s.sound.kit->name << "  " << colors[pk.color] << "  picco " << rf->peak << "\n";
    }
    out.setSize (2, pos + (int) sr, true, true);
    Renderer::softLimit (out);
    juce::File f (argv[2]); f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0)); os.release();
    w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
    return 0;
}
