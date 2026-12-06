#include "Kits.h"

namespace drp
{
const juce::StringArray& KitLibrary::factoryIds()
{
    static juce::StringArray a { "studio", "blackpearl", "redzep", "tr808", "linn", "cr78", "drumtraks", "cr8000", "rz1", "tr505" };
    return a;
}
const juce::StringArray& KitLibrary::factoryNames()
{
    static juce::StringArray a { "STUDIO", "BLACK PEARL", "RED ZEP", "TR-808", "LINNDRUM", "CR-78", "DRUMTRAKS", "CR-8000", "RZ-1", "TR-505", "MY KIT" };
    return a;
}

void KitLibrary::log (const juce::String& line)
{
    static juce::CriticalSection cs;
    const juce::ScopedLock sl (cs);
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
#if JUCE_MAC
                   .getChildFile ("Application Support")
#endif
                   .getChildFile ("Black Loops").getChildFile ("Dr Paffetti");
    dir.createDirectory();
    auto f = dir.getChildFile ("registro.txt");
    if (f.getSize() > 200000) f.deleteFile();
    f.appendText (juce::Time::getCurrentTime().toString (true, true) + "  " + line + "\n");
}

KitLibrary::KitLibrary()
{
    formats.registerBasicFormats();
    juce::StringArray fm; for (auto* af : formats) fm.add (af->getFormatName());
    log ("Dr Paffetti " + juce::String (JucePlugin_VersionString) + " avvio. Formati audio: " + fm.joinIntoString (", "));
    locate();
    log (hasPack() ? "Kit trovati: " + location : "KIT NON TROVATI");
}

// Samples.drppak: "DRPPAK1\n" + lunghezza indice (8 byte) + indice JSON + dati FLAC uno dopo l'altro
void KitLibrary::locate()
{
    juce::Array<juce::File> cands;
    auto env = juce::SystemStats::getEnvironmentVariable ("DRP_PACK", {});
    if (env.isNotEmpty()) cands.add (juce::File (env));
    // il bundle del plugin (.vst3 / .component): Contents/Resources/Samples.drppak
    for (auto start : { juce::File::getSpecialLocation (juce::File::currentExecutableFile),
                        juce::File::getSpecialLocation (juce::File::currentApplicationFile) })
    {
        auto f = start;
        cands.add (f.getChildFile ("Contents").getChildFile ("Resources").getChildFile ("Samples.drppak"));
        for (int i = 0; i < 6; ++i)
        {
            f = f.getParentDirectory();
            cands.add (f.getChildFile ("Resources").getChildFile ("Samples.drppak"));
            cands.add (f.getChildFile ("Samples.drppak"));
        }
    }
    // posizioni standard dei plugin (se il percorso del bundle non si riesce a sapere)
    for (auto base : { juce::File ("/Library/Audio/Plug-Ins"), juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins") })
    {
        cands.add (base.getChildFile ("VST3/Dr Paffetti.vst3/Contents/Resources/Samples.drppak"));
        cands.add (base.getChildFile ("Components/Dr Paffetti.component/Contents/Resources/Samples.drppak"));
    }
    log ("Eseguibile: " + juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName()
         + " | applicazione: " + juce::File::getSpecialLocation (juce::File::currentApplicationFile).getFullPathName());
    for (auto base : { juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory),
                       juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory) })
        cands.add (base.getChildFile ("Application Support/Black Loops/Dr Paffetti/Samples.drppak"));

    for (auto& c : cands)
    {
        if (! c.existsAsFile()) continue;
        juce::FileInputStream in (c);
        char magic[8] = {};
        if (in.openedOk() && in.read (magic, 8) == 8 && juce::String (magic, 7) == "DRPPAK1")
        {
            auto len = (juce::int64) in.readInt64();
            juce::MemoryBlock mb;
            in.readIntoMemoryBlock (mb, (ssize_t) len);
            kitsJson = juce::JSON::parse (mb.toString());
            dataStart = 16 + len;
            packFile = c; location = c.getFullPathName();
            if (auto* idx = kitsJson.getProperty ("files", {}).getDynamicObject())
                for (auto& p : idx->getProperties())
                    offsets[p.name.toString()] = { (juce::int64) p.value[0], (juce::int64) p.value[1] };
            return;
        }
    }
    // in sviluppo: cartella Samples con kits.json
    auto dir = juce::SystemStats::getEnvironmentVariable ("DRP_SAMPLES", {});
    if (dir.isNotEmpty() && juce::File (dir).getChildFile ("kits.json").existsAsFile())
    {
        folder = juce::File (dir);
        kitsJson = juce::JSON::parse (folder.getChildFile ("kits.json"));
        location = folder.getFullPathName();
    }
}

SamplePtr KitLibrary::decode (std::unique_ptr<juce::InputStream> in, const juce::String& name, double maxSeconds)
{
    if (in == nullptr) return nullptr;
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (std::move (in)));
    if (r == nullptr || r->lengthInSamples <= 0) return nullptr;
    const int ch = juce::jlimit (1, 2, (int) r->numChannels);
    const int len = (int) juce::jmin (r->lengthInSamples, (juce::int64) (maxSeconds * r->sampleRate));
    auto s = std::make_shared<Sample>();
    s->sampleRate = r->sampleRate;
    s->name = name;
    s->data.setSize (ch, len);
    r->read (&s->data, 0, len, 0, true, ch > 1);
    return s;
}

SamplePtr KitLibrary::loadPacked (const juce::String& name)
{
    if (packFile.existsAsFile())
    {
        auto it = offsets.find (name);
        if (it == offsets.end()) return nullptr;
        auto fis = std::make_unique<juce::FileInputStream> (packFile);
        if (! fis->openedOk()) return nullptr;
        // il FLAC si legge tutto in memoria (più sicuro con tutti i lettori audio)
        fis->setPosition (dataStart + it->second.first);
        juce::MemoryBlock mb;
        if (fis->readIntoMemoryBlock (mb, (ssize_t) it->second.second) != (size_t) it->second.second) return nullptr;
        auto s = decode (std::make_unique<juce::MemoryInputStream> (std::move (mb)), name, 8.0);
        if (s == nullptr) log ("Non riesco a leggere " + name);
        return s;
    }
    if (folder.isDirectory())
        return decode (folder.getChildFile (name).createInputStream(), name, 8.0);
    return nullptr;
}

juce::String KitLibrary::readText (const juce::String& name)
{
    if (packFile.existsAsFile())
    {
        auto it = offsets.find (name);
        if (it == offsets.end()) return {};
        juce::FileInputStream in (packFile);
        if (! in.openedOk()) return {};
        in.setPosition (dataStart + it->second.first);
        juce::MemoryBlock mb;
        in.readIntoMemoryBlock (mb, (ssize_t) it->second.second);
        return mb.toString();
    }
    if (folder.isDirectory()) return folder.getChildFile (name).loadFileAsString();
    return {};
}

SamplePtr KitLibrary::loadFile (const juce::File& f, double maxSeconds)
{
    auto s = decode (f.createInputStream(), f.getFileNameWithoutExtension(), maxSeconds);
    if (s == nullptr) return nullptr;
    // via il silenzio iniziale (molti one-shot hanno un attimo di vuoto prima del colpo)
    auto* m = const_cast<Sample*> (s.get());
    const int n = m->data.getNumSamples();
    float pk = m->data.getMagnitude (0, n);
    if (pk < 1e-5f) return nullptr;
    int on = 0;
    for (; on < n; ++on)
    {
        float a = 0;
        for (int c = 0; c < m->data.getNumChannels(); ++c) a = juce::jmax (a, std::abs (m->data.getSample (c, on)));
        if (a > pk * 0.02f) break;
    }
    on = juce::jmax (0, on - (int) (m->sampleRate * 0.001));
    if (on > 0 && on < n - 64)
    {
        juce::AudioBuffer<float> t (m->data.getNumChannels(), n - on);
        for (int c = 0; c < t.getNumChannels(); ++c) t.copyFrom (c, 0, m->data, c, on, n - on);
        m->data = std::move (t);
    }
    // livello: i tuoi file possono essere molto diversi tra loro, si portano tutti intorno a -4 dB
    const float g = 0.63f / juce::jmax (1e-4f, m->data.getMagnitude (0, m->data.getNumSamples()));
    m->data.applyGain (g);
    const int fo = juce::jmin (m->data.getNumSamples(), (int) (m->sampleRate * 0.01));
    m->data.applyGainRamp (m->data.getNumSamples() - fo, fo, 1.0f, 0.0f);
    return s;
}

float KitLibrary::estimatePitch (const Sample& s)
{
    // autocorrelazione su un pezzo dopo l'attacco (40..400 ms), cerca 45..900 Hz
    const double sr = s.sampleRate;
    const int a = (int) (0.04 * sr), b = juce::jmin (s.data.getNumSamples(), (int) (0.4 * sr));
    if (b - a < (int) (0.05 * sr)) return 0.0f;
    std::vector<float> x ((size_t) (b - a));
    for (int i = a; i < b; ++i)
    {
        float v = 0;
        for (int c = 0; c < s.data.getNumChannels(); ++c) v += s.data.getSample (c, i);
        x[(size_t) (i - a)] = v;
    }
    const int minLag = (int) (sr / 900.0), maxLag = juce::jmin ((int) (sr / 45.0), (int) x.size() / 2);
    double e0 = 0; for (auto v : x) e0 += (double) v * v;
    if (e0 < 1e-9) return 0.0f;
    double best = 0; int bestLag = 0;
    for (int lag = minLag; lag < maxLag; ++lag)
    {
        double acc = 0;
        for (size_t i = 0; i + (size_t) lag < x.size(); ++i) acc += (double) x[i] * x[i + (size_t) lag];
        acc /= e0;
        if (acc > best) { best = acc; bestLag = lag; }
    }
    return best > 0.45 && bestLag > 0 ? (float) (sr / bestLag) : 0.0f;
}

void KitLibrary::finishKit (KitData& k)
{
    for (int v : { TOM_L, TOM_M, TOM_H, CONGA_L, CONGA_H, BONGO })
    {
        auto& sl = k.slots[(size_t) v];
        if (! sl.empty() && ! sl.layers.back().empty()) sl.pitchHz = estimatePitch (*sl.layers.back()[0]);
    }
    // crash al contrario dal crash più forte: girato, con una salita in fondo e la fine pulita
    auto& cr = k.slots[CRASH];
    if (! cr.empty() && ! cr.layers.back().empty())
    {
        const auto& src = *cr.layers.back()[0];
        const int n = src.data.getNumSamples();
        int end = n;
        const float pk = src.data.getMagnitude (0, n);
        while (end > (int) (src.sampleRate * 0.3) && src.data.getMagnitude (end - 256 > 0 ? end - 256 : 0, juce::jmin (256, end)) < pk * 0.004f) end -= 256;
        end = juce::jmin (end, (int) (src.sampleRate * 2.2));
        auto r = std::make_shared<Sample>();
        r->sampleRate = src.sampleRate;
        r->name = "reverse crash";
        r->data.setSize (2, end);
        for (int i = 0; i < end; ++i)
        {
            const int s = end - 1 - i;
            const float fadeIn = juce::jmin (1.0f, (float) i / (float) (src.sampleRate * 0.08));
            const float swell = 0.6f + 0.4f * (float) i / (float) end;
            for (int c = 0; c < 2; ++c)
                r->data.setSample (c, i, src.data.getSample (juce::jmin (c, src.data.getNumChannels() - 1), s) * fadeIn * swell);
        }
        const int f = juce::jmin (end, (int) (src.sampleRate * 0.004));
        r->data.applyGainRamp (end - f, f, 1.0f, 0.0f);
        k.slots[REVCRASH].layers = { { r } };
        k.slots[REVCRASH].label = "REV CRASH";
    }
}

KitPtr KitLibrary::loadFactory (int index)
{
    std::lock_guard<std::mutex> lk (mutex);
    if (index < 0 || index >= factoryIds().size()) return nullptr;
    if (auto it = cache.find (index); it != cache.end()) return it->second;
    auto* kits = kitsJson.getProperty ("kits", {}).getArray();
    if (kits == nullptr) return nullptr;
    const auto id = factoryIds()[index];
    for (auto& kj : *kits)
    {
        if (kj.getProperty ("id", {}).toString() != id) continue;
        auto k = std::make_shared<KitData>();
        k->id = id; k->name = kj.getProperty ("name", {}).toString();
        k->kind = kj.getProperty ("kind", {}).toString(); k->credit = kj.getProperty ("credit", {}).toString();
        auto slotsJ = kj.getProperty ("slots", {});
        for (int v = 0; v < NUM_SLOTS; ++v)
        {
            auto& sl = k->slots[(size_t) v];
            sl.semis = (float) (double) kj.getProperty ("semis", {}).getProperty (slotId (v), 0.0);
            sl.label = kj.getProperty ("labels", {}).getProperty (slotId (v), {}).toString();
            if (auto* layers = slotsJ.getProperty (slotId (v), {}).getArray())
                for (auto& lj : *layers)
                {
                    std::vector<SamplePtr> lay;
                    if (auto* files = lj.getArray())
                        for (auto& fj : *files)
                            if (auto s = loadPacked (fj.toString())) lay.push_back (s);
                    if (! lay.empty()) sl.layers.push_back (std::move (lay));
                }
        }
        finishKit (*k);
        int filled = 0; for (auto& sl : k->slots) if (! sl.empty()) ++filled;
        log ("Kit caricato: " + k->name + " (" + juce::String (filled) + " suoni)");
        // al massimo 3 kit in memoria
        if (cache.size() >= 3) cache.erase (cache.begin());
        cache[index] = k;
        return k;
    }
    return nullptr;
}

KitPtr KitLibrary::buildUserKit (const std::array<juce::StringArray, NUM_SLOTS>& files, const std::array<float, NUM_SLOTS>& semis)
{
    auto k = std::make_shared<KitData>();
    k->id = "user"; k->name = "MY KIT"; k->kind = "user"; k->credit = "i tuoi campioni";
    for (int v = 0; v < NUM_SLOTS; ++v)
    {
        std::vector<SamplePtr> lay;
        for (auto& p : files[(size_t) v])
            if (auto s = loadFile (juce::File (p))) lay.push_back (s);
        if (! lay.empty())
        {
            k->slots[(size_t) v].layers.push_back (std::move (lay));
            k->slots[(size_t) v].semis = semis[(size_t) v];
            k->slots[(size_t) v].label = juce::File (files[(size_t) v][0]).getFileNameWithoutExtension();
        }
    }
    finishKit (*k);
    return k;
}
} // namespace drp
