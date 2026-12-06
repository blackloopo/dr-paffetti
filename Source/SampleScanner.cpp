#include "SampleScanner.h"
#include "AudioFills.h"
#include <juce_dsp/juce_dsp.h>
#include <random>
#include <map>
#include <set>

namespace drp
{
const char* catName (int c)
{
    static const char* n[] = { "KICK", "SNARE", "CLAP", "RIM", "TOM", "CONGA", "BONGO", "HAT", "OPEN HAT", "RIDE", "CRASH", "SHAKER", "PERC", "FILL", "?" };
    return (c >= 0 && c < NUM_CATS) ? n[c] : "?";
}

SampleScanner::SampleScanner (KitLibrary& lib) : kits (lib) {}

juce::File SampleScanner::libraryFile()
{
    auto f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
#if JUCE_MAC
                 .getChildFile ("Application Support")
#endif
                 .getChildFile ("Black Loops").getChildFile ("Dr Paffetti");
    f.createDirectory();
    return f.getChildFile ("libreria.json");
}

// ------------------------------------------------------------------------------ nomi
static juce::StringArray tokens (const juce::String& s)
{
    // separa su simboli, cambio lettere/numeri e maiuscole in mezzo (ClosedHat -> closed hat)
    juce::StringArray out;
    juce::String cur;
    auto flush = [&] { if (cur.isNotEmpty()) out.add (cur.toLowerCase()); cur.clear(); };
    juce::juce_wchar prev = 0;
    for (auto c : s)
    {
        const bool alpha = juce::CharacterFunctions::isLetter (c), digit = juce::CharacterFunctions::isDigit (c);
        if (! alpha && ! digit) { flush(); prev = c; continue; }
        const bool prevAlpha = juce::CharacterFunctions::isLetter (prev), prevDigit = juce::CharacterFunctions::isDigit (prev);
        if ((alpha && prevDigit) || (digit && prevAlpha)
            || (alpha && prevAlpha && juce::CharacterFunctions::isUpperCase (c) && juce::CharacterFunctions::isLowerCase (prev)))
            flush();
        cur += c;
        prev = c;
    }
    flush();
    return out;
}

static int classifyTokens (const juce::StringArray& t, const juce::String& joined)
{
    auto has = [&] (std::initializer_list<const char*> words) { for (auto w : words) if (t.contains (w)) return true; return false; };
    auto contains = [&] (std::initializer_list<const char*> words) { for (auto w : words) if (joined.contains (w)) return true; return false; };
    const bool hatWord = has ({ "hat", "hats", "hh", "hihat", "hihats", "hhat" }) || contains ({ "hihat", "hi hat", "hi-hat" });
    if (has ({ "oh", "ohh", "openhat", "hho", "ophat", "ohat" }) || (has ({ "open", "opened", "op" }) && hatWord)) return SC_OH;
    if (has ({ "ch", "chh", "closedhat", "hhc", "pedal", "chat" }) || hatWord) return SC_CH;
    if (has ({ "ride", "rides", "rd" })) return SC_RIDE;
    if (has ({ "crash", "crashes", "cym", "cymbal", "cymbals", "cy", "splash", "china", "crsh" })) return SC_CRASH;
    if (has ({ "clap", "claps", "clp", "cp", "handclap", "handclaps" })) return SC_CLAP;
    if (has ({ "rim", "rims", "rimshot", "rs", "sidestick", "stick", "xstick", "clave", "claves", "crossstick" })) return SC_RIM;
    if (has ({ "snare", "snares", "snr", "sd", "sn", "rullante", "snar" })) return SC_SNARE;
    if (has ({ "kick", "kicks", "kik", "kck", "bd", "bassdrum", "cassa", "kd" }) || contains ({ "bass drum", "bassdrum" })) return SC_KICK;
    if (has ({ "tom", "toms", "floor", "floortom", "lt", "mt", "ht", "rototom", "hitom", "lotom", "midtom" })) return SC_TOM;
    if (has ({ "conga", "congas", "tumba", "quinto", "cga", "lc", "hc", "mc" })) return SC_CONGA;
    if (has ({ "bongo", "bongos", "bgo" })) return SC_BONGO;
    if (has ({ "shaker", "shakers", "shake", "shk", "maraca", "maracas", "cabasa", "tamb", "tambourine", "tamborine", "tambo" })) return SC_SHAKER;
    if (has ({ "perc", "percs", "percussion", "cowbell", "cb", "block", "woodblock", "agogo", "timbale", "timbales", "triangle", "guiro", "snap", "snaps" })) return SC_PERC;
    return SC_UNKNOWN;
}

int SampleScanner::classifyByName (const juce::String& fullPath)
{
    juce::File f (fullPath);
    // prima il nome del file, poi le due cartelle sopra
    const auto name = f.getFileNameWithoutExtension();
    int c = classifyTokens (tokens (name), name.toLowerCase());
    if (c != SC_UNKNOWN) return c;
    auto dir = f.getParentDirectory();
    for (int i = 0; i < 2 && dir.exists(); ++i, dir = dir.getParentDirectory())
    {
        const auto dn = dir.getFileName();
        c = classifyTokens (tokens (dn), dn.toLowerCase());
        if (c != SC_UNKNOWN) return c;
    }
    return SC_UNKNOWN;
}

static bool looksLikeFill (const juce::String& path)
{
    juce::File f (path);
    auto t = tokens (f.getFileNameWithoutExtension() + " " + f.getParentDirectory().getFileName() + " " + f.getParentDirectory().getParentDirectory().getFileName());
    for (auto w : { "fill", "fills", "roll", "rolls", "transition", "transitions", "turnaround", "pickup", "drumfill", "drumfills", "tomfill", "snareroll", "build", "buildup", "builds" })
        if (t.contains (w)) return true;
    return false;
}

static bool looksLikeLoop (const juce::String& path)
{
    juce::File f (path);
    auto t = tokens (f.getFileNameWithoutExtension() + " " + f.getParentDirectory().getFileName());
    for (auto w : { "loop", "loops", "bpm", "fill", "fills", "break", "breaks", "groove", "grooves", "beat", "beats", "top", "tops" })
        if (t.contains (w)) return true;
    return false;
}

// ------------------------------------------------------------------------------ ascolto
void SampleScanner::analyse (ScannedSample& s)
{
    auto smp = kits.loadFile (juce::File (s.path), 2.0);
    if (smp == nullptr) { s.cat = SC_UNKNOWN; return; }
    const auto& d = smp->data;
    const double sr = smp->sampleRate;
    const int n = d.getNumSamples();
    std::vector<float> x ((size_t) n);
    for (int i = 0; i < n; ++i) { float v = 0; for (int c = 0; c < d.getNumChannels(); ++c) v += d.getSample (c, i); x[(size_t) i] = v / (float) d.getNumChannels(); }
    float pk = 0; for (auto v : x) pk = juce::jmax (pk, std::abs (v));
    // durata (fino a -40 dB) contando anche la lunghezza vera del file
    std::unique_ptr<juce::AudioFormatReader> r (kits.formats.createReaderFor (juce::File (s.path)));
    const double fileLen = r != nullptr ? (double) r->lengthInSamples / r->sampleRate : n / sr;
    int last = 0;
    for (int i = n - 1; i >= 0; --i) if (std::abs (x[(size_t) i]) > pk * 0.01f) { last = i; break; }
    s.duration = (float) (last >= n - (int) (0.05 * sr) ? fileLen : last / sr);
    // spettro dei primi ~85 ms
    constexpr int order = 12, N = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> buf ((size_t) N * 2, 0.0f);
    for (int i = 0; i < N && i < n; ++i) buf[(size_t) i] = x[(size_t) i] * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (N - 1)));
    fft.performFrequencyOnlyForwardTransform (buf.data());
    double tot = 0, wsum = 0, lowE = 0, highE = 0, logSum = 0; int cnt = 0;
    for (int k = 1; k < N / 2; ++k)
    {
        const double f = k * sr / N, p = (double) buf[(size_t) k] * buf[(size_t) k];
        tot += p; wsum += p * f;
        if (f < 150) lowE += p;
        if (f > 5000) highE += p;
        if (f > 200 && f < 16000) { logSum += std::log (p + 1e-12); ++cnt; }
    }
    if (tot <= 0) { s.cat = SC_UNKNOWN; return; }
    s.centroid = (float) (wsum / tot);
    s.low = (float) (lowE / tot); s.high = (float) (highE / tot);
    double arith = 0; for (int k = 1; k < N / 2; ++k) { const double f = k * sr / N; if (f > 200 && f < 16000) arith += (double) buf[(size_t) k] * buf[(size_t) k]; }
    arith /= juce::jmax (1, cnt);
    s.flatness = cnt > 0 ? (float) (std::exp (logSum / cnt) / (arith + 1e-12)) : 0.0f;
    s.pitch = KitLibrary::estimatePitch (*smp);
    // scoppi nei primi 50 ms (i clap ne hanno 3-4): inviluppo della parte acuta, picchi separati da cali netti
    {
        std::vector<float> hp ((size_t) juce::jmin (n, (int) (0.05 * sr)));
        float prevX = 0, y = 0; const float a = std::exp (-2.0f * juce::MathConstants<float>::pi * 900.0f / (float) sr);
        for (size_t i = 0; i < hp.size(); ++i) { y = a * (y + x[i] - prevX); prevX = x[i]; hp[i] = std::abs (y); }
        const int w = juce::jmax (1, (int) (0.001 * sr));
        std::vector<float> env;
        for (size_t i = 0; i + (size_t) w <= hp.size(); i += (size_t) w) { float m = 0; for (int j = 0; j < w; ++j) m = juce::jmax (m, hp[i + (size_t) j]); env.push_back (m); }
        float emax = 0; for (auto v : env) emax = juce::jmax (emax, v);
        s.bursts = 0;
        bool armed = true; float lastPeak = 0;
        for (size_t i = 1; i + 1 < env.size(); ++i)
        {
            if (armed && env[i] >= env[i - 1] && env[i] >= env[i + 1] && env[i] > emax * 0.3f) { ++s.bursts; armed = false; lastPeak = env[i]; }
            else if (! armed && env[i] < lastPeak * 0.45f) armed = true;
        }
    }
}

int SampleScanner::classifyBySound (const ScannedSample& s)
{
    // cassa: quasi tutta l'energia sotto i 150 Hz
    if (s.low > 0.42f && s.centroid < 1100 && s.duration < 2.5f) return SC_KICK;
    // piatti lunghi
    if (s.duration > 1.5f && s.low < 0.05f && s.centroid > 1500)
        return (s.flatness < 0.06f && s.centroid > 4000) ? SC_RIDE : SC_CRASH;
    // charleston
    if (s.high > 0.5f || s.centroid > 6500)
    {
        if (s.duration < 0.3f) return SC_CH;
        if (s.duration < 1.5f) return SC_OH;
        return SC_CRASH;
    }
    // clap: più scoppi ravvicinati
    if (s.bursts >= 3 && s.duration < 1.2f && s.centroid > 700) return SC_CLAP;
    // pelli intonate senza cordiera: tom, conga, bongo
    if (s.high < 0.008f && s.centroid < 1500 && s.duration > 0.12f)
    {
        if (s.centroid < 380) return SC_TOM;
        return (s.centroid > 440 || s.duration < 0.3f) ? SC_BONGO : SC_CONGA;
    }
    // rullante: corpo + cordiera (energia acuta)
    if (s.high >= 0.008f && s.centroid > 350 && s.duration > 0.1f) return SC_SNARE;
    if (s.duration < 0.15f) return s.centroid > 3000 ? SC_SHAKER : SC_RIM;
    return SC_PERC;
}

// ------------------------------------------------------------------------------ libreria
void SampleScanner::scanFolder (const juce::File& dir, std::atomic<bool>* cancel)
{
    if (! dir.isDirectory()) return;
    scanning.store (true);
    juce::Array<juce::File> files;
    for (const auto& e : juce::RangedDirectoryIterator (dir, true, "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.WAV;*.AIF;*.AIFF", juce::File::findFiles))
    {
        const auto& f = e.getFile();
        if (f.getFullPathName().contains ("__MACOSX") || f.getFileName().startsWith (".")) continue;
        if (e.getFileSize() > 30 * 1024 * 1024) continue;
        files.add (f);
        if (files.size() >= 30000) break;
    }
    progressTotal.store (files.size()); progressDone.store (0);
    std::vector<ScannedSample> found;
    std::set<juce::String> known;
    {
        const juce::ScopedLock sl (lock);
        for (auto& it : items) known.insert (it.path);
    }
    for (auto& f : files)
    {
        if (cancel != nullptr && cancel->load()) break;
        ++progressDone;
        const auto path = f.getFullPathName();
        if (known.count (path)) continue;
        if (looksLikeFill (path))
        {
            // fill WAV: si misura solo la durata e si stima il tempo
            std::unique_ptr<juce::AudioFormatReader> r (kits.formats.createReaderFor (f));
            if (r == nullptr) continue;
            const double dur = (double) r->lengthInSamples / r->sampleRate;
            if (dur < 0.4 || dur > 20.0) continue;
            ScannedSample s; s.path = path; s.folder = f.getParentDirectory().getFullPathName();
            s.cat = SC_FILL; s.byName = true; s.duration = (float) dur;
            double bpm, beats; AudioFills::estimateTempo (f.getFileNameWithoutExtension(), dur, bpm, beats);
            s.bpm = (float) bpm; s.beats = (float) beats;
            found.push_back (s);
            continue;
        }
        if (looksLikeLoop (path)) continue;
        ScannedSample s; s.path = path; s.folder = f.getParentDirectory().getFullPathName();
        const int byName = classifyByName (path);
        analyse (s);
        if (s.duration > 6.0f) continue;                   // troppo lungo per un one-shot
        if (byName != SC_UNKNOWN) { s.cat = byName; s.byName = true; }
        else if (s.centroid > 0) s.cat = classifyBySound (s);
        if (s.cat == SC_UNKNOWN) continue;
        found.push_back (s);
    }
    {
        const juce::ScopedLock sl (lock);
        for (auto& s : found) items.push_back (s);
        if (! scannedFolders.contains (dir.getFullPathName())) scannedFolders.add (dir.getFullPathName());
    }
    save();
    scanning.store (false);
}

void SampleScanner::removeFolder (const juce::String& dir)
{
    const juce::ScopedLock sl (lock);
    items.erase (std::remove_if (items.begin(), items.end(), [&] (auto& s) { return s.path.startsWith (dir); }), items.end());
    scannedFolders.removeString (dir);
}

juce::StringArray SampleScanner::folders() const { const juce::ScopedLock sl (lock); return scannedFolders; }
int SampleScanner::size() const { const juce::ScopedLock sl (lock); return (int) items.size(); }
std::vector<ScannedSample> SampleScanner::snapshot() const { const juce::ScopedLock sl (lock); return items; }
std::array<int, NUM_CATS> SampleScanner::counts() const
{
    std::array<int, NUM_CATS> c {};
    const juce::ScopedLock sl (lock);
    for (auto& s : items) ++c[(size_t) s.cat];
    return c;
}

std::vector<ScannedSample> SampleScanner::audioFills() const
{
    std::vector<ScannedSample> out;
    const juce::ScopedLock sl (lock);
    for (auto& s : items) if (s.cat == SC_FILL) out.push_back (s);
    std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.path < b.path; });
    return out;
}

void SampleScanner::save() const
{
    juce::Array<juce::var> arr;
    juce::StringArray dirs;
    {
        const juce::ScopedLock sl (lock);
        for (auto& s : items)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("p", s.path); o->setProperty ("c", s.cat); o->setProperty ("n", s.byName);
            o->setProperty ("d", s.duration); o->setProperty ("f", s.pitch); o->setProperty ("x", s.centroid);
            if (s.cat == SC_FILL) { o->setProperty ("bpm", s.bpm); o->setProperty ("beats", s.beats); }
            arr.add (juce::var (o));
        }
        dirs = scannedFolders;
    }
    auto* root = new juce::DynamicObject();
    root->setProperty ("version", 1);
    juce::Array<juce::var> d; for (auto& s : dirs) d.add (s);
    root->setProperty ("folders", d);
    root->setProperty ("samples", arr);
    libraryFile().replaceWithText (juce::JSON::toString (juce::var (root), true));
}

void SampleScanner::load()
{
    auto j = juce::JSON::parse (libraryFile());
    const juce::ScopedLock sl (lock);
    items.clear(); scannedFolders.clear();
    if (auto* d = j.getProperty ("folders", {}).getArray()) for (auto& v : *d) scannedFolders.add (v.toString());
    if (auto* a = j.getProperty ("samples", {}).getArray())
        for (auto& v : *a)
        {
            ScannedSample s;
            s.path = v.getProperty ("p", {}).toString(); s.cat = (int) v.getProperty ("c", (int) SC_UNKNOWN);
            s.byName = v.getProperty ("n", false); s.duration = (float) (double) v.getProperty ("d", 0.0);
            s.pitch = (float) (double) v.getProperty ("f", 0.0); s.centroid = (float) (double) v.getProperty ("x", 0.0);
            s.bpm = (float) (double) v.getProperty ("bpm", 0.0); s.beats = (float) (double) v.getProperty ("beats", 0.0);
            s.folder = juce::File (s.path).getParentDirectory().getFullPathName();
            items.push_back (s);
        }
}

// ------------------------------------------------------------------------------ kit
int SampleScanner::catForSlot (int slot)
{
    switch (slot)
    {
        case KICK: return SC_KICK; case SNARE: return SC_SNARE; case CLAP: return SC_CLAP; case RIM: return SC_RIM;
        case TOM_L: case TOM_M: case TOM_H: return SC_TOM;
        case CONGA_L: case CONGA_H: return SC_CONGA; case BONGO: return SC_BONGO;
        case CH: return SC_CH; case OH: return SC_OH; case RIDE: return SC_RIDE; case CRASH: return SC_CRASH; case SHAKER: return SC_SHAKER;
        default: return SC_PERC;
    }
}

static std::vector<int> fallbacks (int cat)
{
    switch (cat)
    {
        case SC_CLAP: return { SC_CLAP, SC_SNARE };
        case SC_RIM: return { SC_RIM, SC_PERC, SC_SNARE };
        case SC_TOM: return { SC_TOM, SC_CONGA, SC_PERC };
        case SC_CONGA: return { SC_CONGA, SC_BONGO, SC_TOM, SC_PERC };
        case SC_BONGO: return { SC_BONGO, SC_CONGA, SC_PERC };
        case SC_OH: return { SC_OH, SC_CH };
        case SC_RIDE: return { SC_RIDE, SC_CRASH, SC_OH };
        case SC_CRASH: return { SC_CRASH, SC_RIDE, SC_OH };
        case SC_SHAKER: return { SC_SHAKER, SC_PERC, SC_CH };
        default: return { cat };
    }
}

static juce::String stemOf (const juce::String& name)
{
    // nome senza numeri e simboli finali: "Snare 03" -> "snare"
    auto s = name.toLowerCase();
    while (s.isNotEmpty() && (juce::CharacterFunctions::isDigit (s.getLastCharacter()) || juce::String (" _-.()v").containsChar (s.getLastCharacter())))
        s = s.dropLastCharacters (1);
    return s;
}

juce::StringArray SampleScanner::variationsOf (const ScannedSample& s, const std::vector<ScannedSample>& all) const
{
    juce::StringArray v; v.add (s.path);
    const auto st = stemOf (juce::File (s.path).getFileNameWithoutExtension());
    if (st.length() < 3 || st == "sample" || st == "audio" || st == "untitled" || st == "one shot" || st == "oneshot") return v;
    for (auto& o : all)
        if (o.path != s.path && o.folder == s.folder && o.cat == s.cat && stemOf (juce::File (o.path).getFileNameWithoutExtension()) == st
            // devono anche suonare simili (stessa lunghezza e stesso colore, più o meno)
            && std::abs (o.duration - s.duration) <= 0.3f * juce::jmax (0.05f, s.duration)
            && std::abs (o.centroid - s.centroid) <= 0.25f * juce::jmax (50.0f, s.centroid))
        {
            v.add (o.path);
            if (v.size() >= 4) break;
        }
    return v;
}

SampleScanner::UserKit SampleScanner::buildRandomKit (uint32_t seed) const
{
    UserKit k;
    auto all = snapshot();
    if (all.empty()) return k;
    std::mt19937 rng (seed);
    // cartella "base": quella con più tipi diversi di suono (un kit vero sta di solito in una cartella)
    std::map<juce::String, std::set<int>> catsPerFolder;
    std::map<juce::String, juce::String> parentOf;
    all.erase (std::remove_if (all.begin(), all.end(), [] (auto& s) { return s.cat == SC_FILL; }), all.end());
    if (all.empty()) return k;
    for (auto& s : all) { catsPerFolder[s.folder].insert (s.cat); parentOf[s.folder] = juce::File (s.folder).getParentDirectory().getFullPathName(); }
    std::vector<std::pair<int, juce::String>> ranked;
    for (auto& [f, cs] : catsPerFolder) ranked.push_back ({ (int) cs.size(), f });
    std::sort (ranked.begin(), ranked.end(), [] (auto& a, auto& b) { return a.first > b.first; });
    const int top = juce::jmin ((int) ranked.size(), juce::jmax (3, (int) ranked.size() / 4));
    const juce::String base = ranked[(size_t) (rng() % (uint32_t) top)].second;
    const juce::String baseParent = parentOf[base];

    auto pool = [&] (int cat, const std::set<juce::String>& avoid) -> std::vector<const ScannedSample*>
    {
        for (int c : fallbacks (cat))
        {
            std::vector<const ScannedSample*> same, sibling, any;
            for (auto& s : all)
            {
                if (s.cat != c || avoid.count (s.path)) continue;
                if (s.folder == base) same.push_back (&s);
                else if (parentOf[s.folder] == baseParent) sibling.push_back (&s);
                else any.push_back (&s);
            }
            if (! same.empty()) return same;
            if (! sibling.empty()) return sibling;
            if (! any.empty()) return any;
        }
        return {};
    };
    std::set<juce::String> used;
    auto pick = [&] (int slot)
    {
        auto p = pool (catForSlot (slot), used);
        if (p.empty()) return;
        const auto* s = p[(size_t) (rng() % (uint32_t) p.size())];
        k.files[(size_t) slot] = variationsOf (*s, all);
        used.insert (s->path);
    };
    for (int slot : { KICK, SNARE, CLAP, RIM, CH, OH, RIDE, CRASH, SHAKER, BONGO }) pick (slot);

    // tom e conga: si ordinano per altezza (basso -> alto)
    auto pitched = [&] (int cat, std::initializer_list<int> slots, std::initializer_list<float> spread)
    {
        auto p = pool (cat, used);
        if (p.empty()) return;
        std::shuffle (p.begin(), p.end(), rng);
        std::vector<const ScannedSample*> chosen (p.begin(), p.begin() + juce::jmin ((size_t) slots.size(), p.size()));
        auto key = [] (const ScannedSample* s) { return s->pitch > 0 ? s->pitch : s->centroid * 0.1f; };
        std::sort (chosen.begin(), chosen.end(), [&] (auto* a, auto* b) { return key (a) < key (b); });
        std::vector<int> sl (slots); std::vector<float> sp (spread);
        for (size_t i = 0; i < sl.size(); ++i)
        {
            if (chosen.size() >= sl.size()) { k.files[(size_t) sl[i]] = variationsOf (*chosen[i], all); continue; }
            // meno suoni che slot: lo stesso suono accordato più alto
            const auto* s = chosen[juce::jmin (i * chosen.size() / sl.size(), chosen.size() - 1)];
            k.files[(size_t) sl[i]] = variationsOf (*s, all);
            k.semis[(size_t) sl[i]] = sp[i];
        }
        for (auto* s : chosen) used.insert (s->path);
    };
    pitched (SC_TOM, { TOM_L, TOM_M, TOM_H }, { -4.0f, 0.0f, 4.0f });
    pitched (SC_CONGA, { CONGA_L, CONGA_H }, { -3.0f, 3.0f });
    return k;
}

juce::StringArray SampleScanner::nextForSlot (int slot, const juce::String& current, int dir) const
{
    auto all = snapshot();
    std::vector<const ScannedSample*> cands;
    for (int c : fallbacks (catForSlot (slot)))
    {
        for (auto& s : all) if (s.cat == c) cands.push_back (&s);
        if (! cands.empty()) break;
    }
    if (cands.empty()) return {};
    std::sort (cands.begin(), cands.end(), [] (auto* a, auto* b) { return a->path < b->path; });
    int idx = -1;
    for (int i = 0; i < (int) cands.size(); ++i) if (cands[(size_t) i]->path == current) { idx = i; break; }
    // salta le variazioni dello stesso suono
    const auto curStem = stemOf (juce::File (current).getFileNameWithoutExtension());
    const auto curFolder = juce::File (current).getParentDirectory().getFullPathName();
    int i = idx;
    for (int guard = 0; guard < (int) cands.size(); ++guard)
    {
        i = (i + dir + (int) cands.size()) % (int) cands.size();
        if (idx < 0) break;
        const auto* s = cands[(size_t) i];
        if (! (s->folder == curFolder && stemOf (juce::File (s->path).getFileNameWithoutExtension()) == curStem)) break;
    }
    return variationsOf (*cands[(size_t) juce::jmax (0, i)], all);
}
} // namespace drp
