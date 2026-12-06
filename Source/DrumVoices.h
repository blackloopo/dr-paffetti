#pragma once
// Dr. Paffetti – motore a campioni: kit acustici e drum machine registrate, o i tuoi one-shot.
// Livelli di velocity, variazioni (round robin), choke del charleston, accordatura, decay, punch.
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <array>
#include <vector>
#include <memory>

namespace drp
{
enum Voice
{
    KICK = 0, SNARE, CLAP, RIM, TOM_L, TOM_M, TOM_H, CONGA_L, CONGA_H, BONGO,
    CH, OH, RIDE, CRASH, SHAKER, REVCRASH, NUM_VOICES
};
constexpr int NUM_SLOTS = REVCRASH;   // gli slot con campioni (il crash al contrario si ricava dal crash)

enum Group { G_SNARE = 0, G_TOMS, G_CYM, G_KICK, NUM_GROUPS };
enum Character { CH_CLEAN = 0, CH_TAPE, CH_SP12, CH_VINYL, NUM_CHARACTERS };

inline Group groupOf (int v)
{
    switch (v)
    {
        case SNARE: case CLAP: case RIM: return G_SNARE;
        case TOM_L: case TOM_M: case TOM_H: case CONGA_L: case CONGA_H: case BONGO: return G_TOMS;
        case KICK: return G_KICK;
        default: return G_CYM;
    }
}

inline const char* voiceName (int v)
{
    static const char* n[] = { "KICK", "SNARE", "CLAP", "RIM", "TOM L", "TOM M", "TOM H", "CONGA L", "CONGA H", "BONGO",
                               "HAT", "OPEN HAT", "RIDE", "CRASH", "SHAKER", "REV CRASH" };
    return (v >= 0 && v < NUM_VOICES) ? n[v] : "?";
}
inline const char* slotId (int v)
{
    static const char* n[] = { "KICK", "SNARE", "CLAP", "RIM", "TOM_L", "TOM_M", "TOM_H", "CONGA_L", "CONGA_H", "BONGO",
                               "CH", "OH", "RIDE", "CRASH", "SHAKER", "REVCRASH" };
    return (v >= 0 && v < NUM_VOICES) ? n[v] : "?";
}

// nota General MIDI di ogni voce (uguale a una Drum Rack di Ableton)
inline int gmNote (int v)
{
    static const int n[] = { 36, 38, 39, 37, 41, 45, 48, 64, 63, 60, 42, 46, 51, 49, 70, 55 };
    return n[v];
}
inline int voiceForNote (int note)
{
    switch (note)
    {
        case 35: case 36: return KICK;
        case 38: case 40: return SNARE;
        case 39: return CLAP;
        case 37: return RIM;
        case 41: case 43: return TOM_L;
        case 45: case 47: return TOM_M;
        case 48: case 50: return TOM_H;
        case 64: return CONGA_L;
        case 62: case 63: return CONGA_H;
        case 60: case 61: return BONGO;
        case 42: case 44: return CH;
        case 46: return OH;
        case 51: case 53: case 59: return RIDE;
        case 49: case 52: case 57: return CRASH;
        case 69: case 70: case 82: case 54: return SHAKER;
        case 55: return REVCRASH;
        default: return -1;
    }
}

// --------------------------------------------------------------------------------------------
struct Sample
{
    juce::AudioBuffer<float> data;   // 1 o 2 canali
    double sampleRate = 48000.0;
    juce::String name;               // per i tuoi campioni: nome del file
};
using SamplePtr = std::shared_ptr<const Sample>;

struct KitSlot
{
    std::vector<std::vector<SamplePtr>> layers;   // dal più piano al più forte; ogni livello ha le sue variazioni
    float semis = 0.0f;                           // intonazione di base dello slot
    float pitchHz = 0.0f;                         // altezza stimata (per accordare sulla tonalità), 0 = non intonato
    juce::String label;                           // nome mostrato (es. "COWBELL")
    bool empty() const { return layers.empty(); }
};

struct KitData
{
    juce::String id, name, kind, credit;          // kind: acoustic / machine / user
    std::array<KitSlot, NUM_VOICES> slots;        // REVCRASH viene ricavato dal crash
    bool isAcoustic() const { return kind == "acoustic"; }
};
using KitPtr = std::shared_ptr<const KitData>;

// impostazioni di un gruppo di suoni (dalla sezione SOUND del pannello)
struct GroupSettings
{
    float tuneSemis = 0.0f;   // -12..+12
    float decay     = 1.0f;   // 0.1..1 (1 = il campione intero)
    float punch     = 0.0f;   // -1 (attacco morbido) .. +1 (transiente in evidenza)
    float gain      = 1.0f;   // lineare
};

struct SoundSettings
{
    KitPtr kit;
    int character = CH_CLEAN;
    std::array<GroupSettings, NUM_GROUPS> group;
    int keyRoot = -1;         // -1 = non accordato, 0..11 = Do..Si
    bool minor = true;
};

// --------------------------------------------------------------------------------------------
struct Rng
{
    uint32_t s = 0x12345678u;
    void seed (uint32_t v) { s = v ? v : 0x9e3779b9u; }
    inline uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    inline float bipolar() { return (float) (int32_t) next() * (1.0f / 2147483648.0f); }
    inline float uni() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }
};

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    void set (int type, double sr, double f, double q, double gainDb = 0.0)
    {
        f = juce::jlimit (10.0, sr * 0.45, f);
        const double w = juce::MathConstants<double>::twoPi * f / sr, c = std::cos (w), s = std::sin (w), al = s / (2.0 * q);
        double B0, B1, B2, A0 = 1 + al, A1 = -2 * c, A2 = 1 - al;
        if (type == 0)      { B0 = (1 - c) / 2; B1 = 1 - c; B2 = (1 - c) / 2; }        // passa-basso
        else if (type == 1) { B0 = (1 + c) / 2; B1 = -(1 + c); B2 = (1 + c) / 2; }     // passa-alto
        else if (type == 2) { B0 = al; B1 = 0; B2 = -al; }                              // passa-banda
        else                                                                            // shelf basso (3)
        {
            const double A = std::pow (10.0, gainDb / 40.0), sq = 2.0 * std::sqrt (A) * al;
            B0 = A * ((A + 1) - (A - 1) * c + sq); B1 = 2 * A * ((A - 1) - (A + 1) * c); B2 = A * ((A + 1) - (A - 1) * c - sq);
            A0 = (A + 1) + (A - 1) * c + sq; A1 = -2 * ((A - 1) + (A + 1) * c); A2 = (A + 1) + (A - 1) * c - sq;
        }
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0); a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }
    inline float process (float x)
    {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

inline float t60coef (double sr, double t) { return (float) std::pow (0.001, 1.0 / (juce::jmax (0.002, t) * sr)); }

// semitoni per portare un suono intonato sulla nota della scala più vicina
inline float keyOffsetFor (float pitchHz, int slot, int keyRoot, bool minor)
{
    if (keyRoot < 0 || pitchHz <= 20.0f) return 0.0f;
    int degree = 0;
    const int mi[3] = { 0, 5, 10 }, ma[3] = { 0, 4, 9 };
    switch (slot)
    {
        case TOM_L: case KICK: case SNARE: degree = 0; break;
        case TOM_M: degree = minor ? mi[1] : ma[1]; break;
        case TOM_H: degree = minor ? mi[2] : ma[2]; break;
        case CONGA_L: degree = 7; break;
        case CONGA_H: degree = minor ? 3 : 4; break;
        case BONGO: degree = 7; break;
        default: return 0.0f;
    }
    const float natural = 69.0f + 12.0f * std::log2 (pitchHz / 440.0f);
    const int pc = (keyRoot + degree) % 12;
    float best = 0, bestDist = 1e9f;
    for (int oct = 0; oct < 11; ++oct)
    {
        const float cand = (float) (pc + 12 * oct), d = std::abs (cand - natural);
        if (d < bestDist) { bestDist = d; best = cand - natural; }
    }
    return juce::jlimit (-5.0f, 5.0f, best);
}

// --------------------------------------------------------------------------------------------
// Una voce che suona un campione
class DrumVoice
{
public:
    bool active = false;
    int type = -1;
    int age = 0;

    void prepare (double sampleRate) { sr = sampleRate; }

    void start (int v, const SamplePtr& s, float gain, float semis, const GroupSettings& g, float pan)
    {
        sample = s;
        if (sample == nullptr || sample->data.getNumSamples() < 2) { active = false; return; }
        type = v; active = true; age = 0; choke = -1; chokeGain = 1.0f; skipFade = 0;
        pos = 0.0;
        step = sample->sampleRate / sr * std::pow (2.0, (double) semis / 12.0);
        amp = gain * g.gain;
        const double lenSec = sample->data.getNumSamples() / sample->sampleRate / std::pow (2.0, (double) semis / 12.0);
        // DECAY: sotto 1 il suono viene accorciato con una discesa morbida
        envCoef = g.decay < 0.995f ? t60coef (sr, juce::jmax (0.03, lenSec * g.decay * 0.9)) : 1.0f;
        env = 1.0f;
        attackSamples = g.punch < 0 ? (int) (sr * 0.02 * -g.punch) : 0;
        boost = g.punch > 0 ? g.punch * 1.4f : 0.0f;
        boostCoef = t60coef (sr, 0.035);
        const float p = juce::jlimit (-1.0f, 1.0f, pan);
        panL = std::cos ((p + 1.0f) * juce::MathConstants<float>::pi * 0.25f) * 1.4142f;
        panR = std::sin ((p + 1.0f) * juce::MathConstants<float>::pi * 0.25f) * 1.4142f;
        stereoSrc = sample->data.getNumChannels() > 1;
        if (stereoSrc) { panL = juce::jmin (1.0f, panL); panR = juce::jmin (1.0f, panR); }
    }

    // salta l'inizio (crash al contrario che parte prima del fill)
    void skip (int n)
    {
        if (n <= 0 || ! active) return;
        pos += step * n; skipFade = (int) (sr * 0.03); skipFadeLen = skipFade;
        if (pos >= sample->data.getNumSamples() - 1) active = false;
    }
    void chokeNow() { if (active && choke < 0) choke = (int) (sr * 0.012); }

    void render (float* L, float* R, int n)
    {
        if (! active) return;
        const int len = sample->data.getNumSamples();
        const float* d0 = sample->data.getReadPointer (0);
        const float* d1 = sample->data.getReadPointer (stereoSrc ? 1 : 0);
        for (int i = 0; i < n; ++i)
        {
            const int i0 = (int) pos;
            if (i0 >= len - 1) { active = false; break; }
            const float fr = (float) (pos - i0);
            // interpolazione Hermite a 4 punti
            auto herm = [&] (const float* d) -> float
            {
                const float xm1 = d[juce::jmax (0, i0 - 1)], x0 = d[i0], x1 = d[i0 + 1], x2 = d[juce::jmin (len - 1, i0 + 2)];
                const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
                return ((c3 * fr + c2) * fr + c1) * fr + x0;
            };
            float l = herm (d0), r = stereoSrc ? herm (d1) : l;
            float g = amp * env;
            env *= envCoef;
            if (attackSamples > 0 && age < attackSamples) g *= (float) age / (float) attackSamples;
            if (boost > 0.0005f) { g *= 1.0f + boost; boost *= boostCoef; }
            if (skipFade > 0) { g *= 1.0f - (float) skipFade / (float) skipFadeLen; --skipFade; }
            if (choke >= 0)
            {
                chokeGain *= 0.993f;
                if (--choke <= 0 || chokeGain < 0.001f) { active = false; }
                g *= chokeGain;
            }
            L[i] += l * g * panL; R[i] += r * g * panR;
            pos += step;
            ++age;
            if (env < 0.0003f) { active = false; break; }
        }
    }

private:
    double sr = 48000, pos = 0, step = 1;
    SamplePtr sample;
    float amp = 1, env = 1, envCoef = 1, boost = 0, boostCoef = 0.99f, chokeGain = 1, panL = 1, panR = 1;
    int attackSamples = 0, choke = -1, skipFade = 0, skipFadeLen = 1;
    bool stereoSrc = false;
};

// --------------------------------------------------------------------------------------------
// Uscita: drive, carattere (CLEAN / TAPE / SP-12), stanza
struct MasterSettings
{
    float drive = 0.0f, room = 0.1f, volume = 1.0f;
    float comp = 0.35f;       // compressore "da disco": schiaccia e incolla i colpi
    int character = CH_CLEAN;
};

class MasterChain
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        juce::ignoreUnused (maxBlock);
        reverb.setSampleRate (sr);
        lpL.set (0, sr, 12500, 0.7); lpR.set (0, sr, 12500, 0.7);
        tlpL.set (0, sr, 14000, 0.6); tlpR.set (0, sr, 14000, 0.6);
        tlsL.set (3, sr, 110, 0.7, 2.0); tlsR.set (3, sr, 110, 0.7, 2.0);
        vhpL.set (1, sr, 45, 0.7); vhpR.set (1, sr, 45, 0.7);
        vlpL.set (0, sr, 10500, 0.6); vlpR.set (0, sr, 10500, 0.6);
        vlp2L.set (0, sr, 10500, 0.6); vlp2R.set (0, sr, 10500, 0.6);
        att = (float) std::exp (-1.0 / (0.004 * sr)); rel = (float) std::exp (-1.0 / (0.13 * sr));
        noiseRel = (float) std::exp (-1.0 / (0.35 * sr));
        reset();
    }
    void reset()
    {
        reverb.reset();
        for (auto* b : { &lpL, &lpR, &tlpL, &tlpR, &tlsL, &tlsR, &vhpL, &vhpR, &vlpL, &vlpR, &vlp2L, &vlp2R }) b->reset();
        holdL = holdR = 0; holdCount = 0; envDb = 0; noiseEnv = 0; crackle.seed (777);
    }

    void process (juce::AudioBuffer<float>& buf, int start, int n, const MasterSettings& m)
    {
        if (n <= 0) return;
        auto* L = buf.getWritePointer (0, start);
        auto* R = buf.getWritePointer (1, start);
        const int ch = m.character;
        // DRIVE: saturazione vera (si sente già a metà corsa), il volume resta più o meno uguale
        const float pre = 1.0f + m.drive * 9.0f + (ch == CH_TAPE ? 1.2f : 0.0f) + (ch == CH_VINYL ? 0.6f : 0.0f);
        const float post = 1.0f / std::pow (pre, 0.72f);
        // compressore: soglia che scende con COMP, rapporto alto, attacco veloce
        const float thDb = -6.0f - 22.0f * m.comp, ratio = 2.0f + 6.0f * m.comp, makeupDb = 9.0f * m.comp * (1.0f - 1.0f / ratio);
        const float levels = 2048.0f;                          // 12 bit
        const int holdLen = juce::jmax (1, (int) std::round (sr / 26040.0));
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            if (ch == CH_SP12)
            {
                if (holdCount <= 0) { holdL = std::round (l * levels) / levels; holdR = std::round (r * levels) / levels; holdCount = holdLen; }
                --holdCount;
                l = lpL.process (holdL); r = lpR.process (holdR);
            }
            else if (ch == CH_TAPE)
            {
                l = tlpL.process (tlsL.process (l)); r = tlpR.process (tlsR.process (r));
            }
            else if (ch == CH_VINYL)
            {
                // campionato da un disco: banda stretta, immagine più stretta, fruscio e qualche crepitio
                l = vlp2L.process (vlpL.process (vhpL.process (l))); r = vlp2R.process (vlpR.process (vhpR.process (r)));
                const float mid = 0.5f * (l + r), side = 0.5f * (l - r) * 0.6f;
                l = mid + side; r = mid - side;
                // fruscio e crepitio solo sotto i colpi (non fissi in sottofondo)
                const float in = std::abs (l) + std::abs (r);
                noiseEnv = in > noiseEnv ? in : noiseEnv * noiseRel;
                const float gate = juce::jmin (1.0f, noiseEnv * 12.0f);
                float noise = crackle.bipolar() * 0.0012f;
                if (crackle.next() % 6000 == 0) noise += crackle.bipolar() * 0.05f;
                l += noise * gate; r += noise * gate;
            }
            if (pre > 1.01f)
            {
                l = std::tanh ((l + 0.06f * l * l) * pre) * post;
                r = std::tanh ((r + 0.06f * r * r) * pre) * post;
            }
            if (m.comp > 0.01f)
            {
                const float lev = juce::jmax (std::abs (l), std::abs (r)) + 1e-6f;
                const float db = juce::Decibels::gainToDecibels (lev);
                const float over = juce::jmax (0.0f, db - thDb);
                const float target = over * (1.0f - 1.0f / ratio);
                envDb = target > envDb ? att * envDb + (1.0f - att) * target : rel * envDb + (1.0f - rel) * target;
                const float g = juce::Decibels::decibelsToGain (makeupDb - envDb);
                l *= g; r *= g;
            }
            l *= m.volume; r *= m.volume;
            L[i] = l; R[i] = r;
        }
        // la stanza dopo il compressore (come un riverbero sul bus)
        if (m.room > 0.001f)
        {
            juce::Reverb::Parameters p;
            p.roomSize = 0.3f + 0.3f * m.room; p.damping = 0.55f; p.width = 0.9f;
            p.wetLevel = 0.12f * m.room; p.dryLevel = 0.5f; p.freezeMode = 0.0f;
            reverb.setParameters (p);
            reverb.processStereo (L, R, n);
        }
    }

private:
    double sr = 48000;
    juce::Reverb reverb;
    Biquad lpL, lpR, tlpL, tlpR, tlsL, tlsR, vhpL, vhpR, vlpL, vlpR, vlp2L, vlp2R;
    float holdL = 0, holdR = 0; int holdCount = 0;
    float envDb = 0, att = 0.99f, rel = 0.999f;
    float noiseEnv = 0, noiseRel = 0.9999f;
    Rng crackle;
};

// --------------------------------------------------------------------------------------------
// Insieme di voci: suona dal vivo (note MIDI) e "stampa" i fill
class DrumEngine
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& v : voices) v.prepare (sr);
    }

    void setSound (const SoundSettings& s) { sound = s; }
    const SoundSettings& getSound() const { return sound; }

    // lunghezza (campioni all'uscita) del crash al contrario, per farlo finire sul colpo
    int reverseCrashLength() const
    {
        if (sound.kit == nullptr) return 0;
        const auto& sl = sound.kit->slots[REVCRASH];
        if (sl.empty() || sl.layers[0].empty()) return 0;
        const auto& s = sl.layers[0][0];
        return (int) (s->data.getNumSamples() * sr / s->sampleRate);
    }

    DrumVoice* trigger (int v, float vel, float semis = 0.0f)
    {
        if (v < 0 || v >= NUM_VOICES || sound.kit == nullptr) return nullptr;
        const auto& slot = sound.kit->slots[(size_t) v];
        if (slot.empty()) return nullptr;
        vel = juce::jlimit (0.02f, 1.0f, vel);
        // livello di velocity
        const int nl = (int) slot.layers.size();
        int li = juce::jlimit (0, nl - 1, (int) (vel * (float) nl - 0.0001f));
        const auto& layer = slot.layers[(size_t) li];
        if (layer.empty()) return nullptr;
        // variazione: a giro, mai la stessa due volte di fila
        auto& rr = rrCounter[(size_t) v];
        int ri = (int) (rr % (uint32_t) layer.size());
        if (layer.size() > 2) ri = (int) ((rr + (rng.next() % 2)) % (uint32_t) layer.size());
        if (layer.size() > 1 && ri == lastRR[(size_t) v]) ri = (ri + 1) % (int) layer.size();
        lastRR[(size_t) v] = ri; ++rr;
        // dinamica dentro al livello: più livelli = meno bisogno di abbassare
        float gain;
        if (nl >= 3) { const float lo = (float) li / (float) nl, hi = (float) (li + 1) / (float) nl; gain = 0.72f + 0.28f * juce::jlimit (0.0f, 1.0f, (vel - lo) / (hi - lo)); }
        else if (nl == 2) gain = 0.45f + 0.55f * vel;
        else gain = 0.3f + 0.7f * std::pow (vel, 1.3f);

        if (v == CH || v == OH)
            for (auto& d : voices) if (d.active && d.type == OH) d.chokeNow();

        DrumVoice* best = nullptr;
        for (auto& d : voices) if (! d.active) { best = &d; break; }
        if (best == nullptr) { best = &voices[0]; for (auto& d : voices) if (d.age > best->age) best = &d; }
        const auto& g = sound.group[(size_t) groupOf (v == REVCRASH ? CRASH : v)];
        const float st = slot.semis + g.tuneSemis + semis + keyOffsetFor (slot.pitchHz, v, sound.keyRoot, sound.minor);
        best->start (v, layer[(size_t) ri], gain, st, g, panFor (v, layer[(size_t) ri]));
        return best;
    }

    void render (float* L, float* R, int n) { for (auto& v : voices) if (v.active) v.render (L, R, n); }
    void allOff() { for (auto& v : voices) v.active = false; }

private:
    double sr = 48000;
    SoundSettings sound;
    std::array<DrumVoice, 48> voices;
    std::array<uint32_t, NUM_VOICES> rrCounter {};
    std::array<int, NUM_VOICES> lastRR {};
    Rng rng;

    static float panFor (int v, const SamplePtr& s)
    {
        if (s != nullptr && s->data.getNumChannels() > 1) return 0.0f;   // i campioni stereo hanno già la loro immagine
        switch (v)
        {
            case TOM_L: return 0.28f; case TOM_M: return 0.05f; case TOM_H: return -0.2f;
            case CONGA_L: return 0.22f; case CONGA_H: return -0.18f; case BONGO: return 0.3f;
            case CH: case OH: return -0.15f; case RIDE: return 0.2f; case SHAKER: return 0.25f; case RIM: return -0.08f;
            default: return 0.0f;
        }
    }
};
} // namespace drp
