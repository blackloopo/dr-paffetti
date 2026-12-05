#include "FillGenerator.h"
#include <algorithm>

namespace drp
{
struct FillGenerator::Ctx
{
    const FillParams& p;     // ritmo (eventualmente quello bloccato)
    int total;
    Fill& out;
    Rng r;

    Ctx (const FillParams& rp, int t, Fill& o) : p (rp), total (t), out (o) { r.seed (rp.rhythmSeed * 7919u + (uint32_t) rp.type * 31u + 11u); }

    float uni() { return r.uni(); }
    int pick (int n) { return (int) (r.next() % (uint32_t) juce::jmax (1, n)); }
    bool chance (float pr) { return r.uni() < pr; }

    // crescendo lungo tutto il fill
    float ramp (int tick) const
    {
        const float x = juce::jlimit (0.0f, 1.0f, (float) tick / (float) juce::jmax (1, total));
        return 1.0f - p.build * 0.58f * (1.0f - x);
    }
    void add (int tick, int voice, float vel, float semis = 0.0f, float offsetMs = 0.0f)
    {
        if (tick < 0 || tick >= total) return;
        FillEvent e; e.tick = tick; e.voice = voice; e.vel = juce::jlimit (0.05f, 1.0f, vel * ramp (tick));
        e.semis = semis; e.offsetMs = offsetMs;
        out.events.push_back (e);
    }
};

// ------------------------------------------------------------------------------------------
void FillGenerator::snareRoll (Ctx& c, int start, int len, int voice)
{
    if (len <= 0) return;
    const int beats = juce::jmax (1, len / TPB);
    const float d = c.p.density, v = c.p.variation;
    for (int b = 0; b < beats; ++b)
    {
        const float prog = ((float) b + 0.5f) / (float) beats;
        float lv = prog * 3.0f * (0.55f + 0.45f * d) + d * 0.9f - 0.35f + v * (c.uni() - 0.5f) * 0.9f;
        int step = lv < 0.6f ? 8 : lv < 1.45f ? 4 : lv < 2.35f ? 2 : 1;
        if (voice == CLAP && step == 1 && d < 0.85f) step = 2;
        const int b0 = start + b * TPB;
        if (step == 8)
        {
            // un colpo solo nel quarto, a volte in levare
            c.add (b0 + (c.chance (0.35f + 0.3f * v) ? 4 : 0), voice, 0.78f);
            continue;
        }
        for (int t = 0; t < TPB; t += step)
        {
            const bool onBeat = t == 0, on8 = (t % 4) == 0;
            if (! onBeat && c.chance ((1.0f - d) * 0.35f * (1.0f - prog))) continue;
            float vel = onBeat ? 0.9f : on8 ? 0.8f : (step == 1 ? 0.62f : 0.7f);
            vel += (c.uni() - 0.5f) * 0.12f * v;
            c.add (b0 + t, voice, vel);
            if (on8 && v > 0.5f && c.chance (0.14f * v))
                c.add (b0 + t, voice, vel * 0.5f, 0.0f, -16.0f);   // flam
        }
    }
}

void FillGenerator::tomRun (Ctx& c, int start, int len, bool up)
{
    if (len <= 0) return;
    int tomLen = len <= 16 ? juce::jmax (4, len / 2) : 16;
    tomLen = juce::jmin (tomLen, len);
    // prima parte: rullante più leggero
    if (len - tomLen > 0)
    {
        FillParams soft = c.p; soft.density = c.p.density * 0.7f;
        Ctx c2 (soft, c.total, c.out); c2.r = c.r;
        snareRoll (c2, start, len - tomLen, SNARE);
        c.r = c2.r;
    }
    const int s0 = start + len - tomLen;
    const bool fast = c.p.density > 0.78f;
    const int n = tomLen / 2;                    // sedicesimi
    const int mode = c.p.variation < 0.3f ? 0 : c.pick (3);
    static const int seq[3] = { TOM_H, TOM_M, TOM_L };
    for (int k = 0; k < n; ++k)
    {
        int idx;
        if (mode == 1)        idx = (k >= n - 2) ? 2 : (k % 4 == 0 ? 0 : (k % 4 == 1 ? 1 : 2));   // H M L L ripetuto
        else                  idx = juce::jmin (2, k * 3 / juce::jmax (1, n));
        if (up) idx = 2 - idx;
        const int tick = s0 + k * 2;
        const float acc = (k == 0 || (k > 0 && (k * 3 / n) != ((k - 1) * 3 / n))) ? 0.95f : 0.78f;
        if (mode == 2 && (k % 2) == 1 && k < n - 2)
            c.add (tick, SNARE, 0.7f);
        else
            c.add (tick, seq[idx], acc);
        // ultimo quarto più fitto: 32esimi
        if (fast && k >= n - 4 && k < n - 1)
            c.add (tick + 1, seq[idx], 0.68f);
    }
}

void FillGenerator::tribal (Ctx& c, int start, int len)
{
    if (len <= 0) return;
    const float d = c.p.density, v = c.p.variation;
    const int motifLen = (v > 0.6f && len >= 16) ? 16 : 8;
    static const float w16[4] = { 0.5f, 0.78f, 0.62f, 0.88f };
    struct Hit { int t; int voice; float vel; };
    std::vector<Hit> motif;
    const int pool[6] = { CONGA_H, CONGA_L, BONGO, TOM_M, TOM_L, RIM };
    for (int t = 0; t < motifLen; t += 2)
    {
        const int pos16 = (t / 2) % 4;
        if (! c.chance (d * w16[pos16] * 1.15f)) continue;
        int voice = (pos16 % 2 == 0) ? pool[c.pick (2) == 0 ? 0 : 2] : pool[1 + c.pick (2) * 2 + (c.chance (0.3f) ? 1 : 0)];
        if (voice == RIM && c.chance (0.5f)) voice = CONGA_H;
        motif.push_back ({ t, voice, pos16 == 3 || pos16 == 1 ? 0.82f : 0.6f });
    }
    if (motif.empty()) motif.push_back ({ 6, CONGA_L, 0.8f });
    const bool flourish = len >= 16;
    const int bodyEnd = flourish ? len - 8 : len;
    for (int base = 0; base < bodyEnd; base += motifLen)
        for (auto& h : motif)
        {
            const int t = base + h.t;
            if (t >= bodyEnd) continue;
            if (c.chance (v * 0.22f)) continue;                     // mutazione: tolto
            int voice = h.voice;
            if (c.chance (v * 0.2f)) voice = pool[c.pick (5)];      // mutazione: cambio
            c.add (start + t, voice, h.vel + (c.uni() - 0.5f) * 0.1f);
        }
    if (flourish)
    {
        const int s0 = start + len - 8;
        const int f[4] = { TOM_M, CONGA_H, TOM_L, TOM_L };
        for (int k = 0; k < 4; ++k) c.add (s0 + k * 2, f[k], k == 3 ? 0.95f : 0.82f);
        if (d > 0.6f) c.add (s0 + 7, CONGA_L, 0.7f);
    }
}

void FillGenerator::hatBurst (Ctx& c, int start, int len)
{
    const float d = c.p.density;
    for (int t = 0; t < len; t += 2)
    {
        const float prog = (float) t / (float) juce::jmax (1, len);
        const int in8 = t % 4, inBeat = t % TPB;
        if (t >= len - 4) break;
        if (inBeat == 4) { c.add (start + t, OH, 0.82f); continue; }
        if (c.chance (0.35f + 0.6f * d)) c.add (start + t, CH, in8 == 0 ? 0.72f : 0.55f);
        if (prog > 0.5f && c.chance (d * (prog - 0.3f))) c.add (start + t + 1, CH, 0.5f);   // ratchet a 32esimi
    }
    c.add (start + len - 4, OH, 0.95f);
    if (d > 0.5f) c.add (start + len - 2, OH, 0.8f);
}

void FillGenerator::rideSwell (Ctx& c, int start, int len)
{
    const float d = c.p.density;
    const int switchAt = (int) ((float) len * (0.75f - 0.4f * d)) / 2 * 2;
    for (int t = 0; t < len; t += 2)
    {
        const bool sixteenth = t >= switchAt;
        if (! sixteenth && (t % 4) != 0) continue;
        const bool beat = (t % TPB) == 0;
        c.add (start + t, RIDE, beat ? 0.92f : 0.66f, beat && c.p.variation > 0.4f ? 0.0f : 0.0f);
        if (d > 0.72f && t >= len - 4) c.add (start + t + 1, RIDE, 0.6f);
    }
}

void FillGenerator::houseGhost (Ctx& c, int start, int len)
{
    static const int tmpl[3][8] = { { 3, 6, 10, 12, 13, 14, 15, -1 }, { 2, 5, 8, 11, 13, 15, -1, -1 }, { 1, 4, 6, 9, 12, 14, 15, -1 } };
    const int ti = c.pick (3);
    const int n16 = len / 2;
    for (int k = 0; k < n16; ++k)
    {
        // il modello è di una battuta (16 sedicesimi) e si allinea alla fine del fill
        const int idx = (k + 16 * 8 - n16) % 16;
        bool accent = false;
        for (int a : tmpl[ti]) if (a == idx) accent = true;
        const int tick = start + k * 2;
        if (accent)
        {
            c.add (tick, SNARE, 0.9f);
            if (c.chance (c.p.variation * 0.6f)) c.add (tick, CLAP, 0.7f);
        }
        else if (c.chance (c.p.density * 0.55f))
            c.add (tick, SNARE, 0.3f + c.uni() * 0.15f);
    }
}

void FillGenerator::stutter (Ctx& c, int start, int len)
{
    // motivo di un quarto: cassa, charleston, clap, poi ripetuto a fette sempre più corte
    c.add (start, KICK, 0.9f);
    c.add (start + 2, CH, 0.6f);
    c.add (start + 4, c.chance (0.5f) ? CLAP : SNARE, 0.85f);
    c.add (start + 4, OH, 0.55f);
    c.add (start + 6, CH, 0.55f);
    if (c.p.variation > 0.5f) c.add (start + 6, TOM_M, 0.6f);
    FxOp a, b, e;
    a.kind = b.kind = e.kind = FxOp::STUTTER;
    const bool up = c.p.variation > 0.55f;
    const int h = len / 2, q = len * 3 / 4;
    a.startTick = start;      a.endTick = start + h; a.sliceTicks = len >= 32 ? 8 : 4;
    b.startTick = start + h;  b.endTick = start + q; b.sliceTicks = 2;
    e.startTick = start + q;  e.endTick = start + len; e.sliceTicks = c.p.density > 0.5f ? 1 : 2;
    for (auto* o : { &a, &b, &e }) { o->pitchUp = up; o->sourceTick = start; c.out.fx.push_back (*o); }
}

void FillGenerator::reverse (Ctx& c, int start, int len)
{
    const int rl = juce::jmin (len, 16);
    if (len > rl)
    {
        FillParams soft = c.p; soft.density = c.p.density * 0.5f;
        Ctx c2 (soft, c.total, c.out); c2.r = c.r;
        houseGhost (c2, start, len - rl);
        c.r = c2.r;
    }
    const int s0 = start + len - rl;
    // i colpi messi all'inizio della zona diventano "risucchi" che finiscono verso la fine
    c.add (s0, CLAP, 0.95f);
    c.add (s0, SNARE, 0.8f);
    c.add (s0, OH, 0.7f);
    const int deltas[5] = { 2, 4, 6, 8, 12 };
    const int voices[5] = { TOM_H, SNARE, TOM_M, CLAP, TOM_L };
    for (int k = 0; k < 5; ++k)
        if (deltas[k] < rl && c.chance (0.3f + 0.6f * c.p.density)) c.add (s0 + deltas[k], voices[k], 0.75f);
    FxOp r; r.kind = FxOp::REVERSE; r.startTick = s0; r.endTick = start + len;
    c.out.fx.push_back (r);
}

void FillGenerator::drop (Ctx& c, int start, int len)
{
    const float d = c.p.density;
    c.add (start + len - 4, CLAP, 0.9f);
    c.add (start + len - 4, OH, 0.6f);
    if (c.chance (0.4f + 0.5f * d)) c.add (start + len - 2, SNARE, 0.75f);
    if (len >= 16 && c.chance (d)) c.add (start + len - 10, RIM, 0.6f);
    if (len >= 32 && c.chance (d)) c.add (start + len / 2 + 4, CLAP, 0.7f);
    FillEvent rc; rc.tick = len; rc.voice = REVCRASH; rc.vel = 0.85f; rc.post = true;
    c.out.events.push_back (rc);
}

void FillGenerator::core (Ctx& c, int type, int start, int len)
{
    switch (type)
    {
        case FT_SNARE_ROLL: snareRoll (c, start, len, SNARE); break;
        case FT_CLAP_ROLL:  snareRoll (c, start, len, CLAP); break;
        case FT_TOM_RUN:    tomRun (c, start, len, false); break;
        case FT_TOM_CLIMB:  tomRun (c, start, len, true); break;
        case FT_TRIBAL:     tribal (c, start, len); break;
        case FT_HAT_BURST:  hatBurst (c, start, len); break;
        case FT_RIDE_SWELL: rideSwell (c, start, len); break;
        case FT_HOUSE_GHOST: houseGhost (c, start, len); break;
        case FT_STUTTER:    stutter (c, start, len); break;
        case FT_REVERSE:    reverse (c, start, len); break;
        case FT_DROP:       drop (c, start, len); break;
        case FT_MIX:
        {
            static const int a[4] = { FT_TRIBAL, FT_HAT_BURST, FT_HOUSE_GHOST, FT_RIDE_SWELL };
            static const int b[4] = { FT_SNARE_ROLL, FT_CLAP_ROLL, FT_TOM_RUN, FT_STUTTER };
            const int h = (len / 2) / 2 * 2;
            core (c, a[c.pick (4)], start, h);
            core (c, b[c.pick (4)], start + h, len - h);
            break;
        }
        default: break;
    }
}

// ------------------------------------------------------------------------------------------
Fill FillGenerator::generate (const FillParams& p, const FillParams* lockedRhythm)
{
    const FillParams& rp = lockedRhythm != nullptr ? *lockedRhythm : p;
    Fill f;
    f.lengthTicks = juce::jlimit (2, 8, rp.lengthBeats) * TPB;
    FillParams rhythm = rp; rhythm.build = p.build;     // il crescendo resta sempre regolabile
    Ctx c (rhythm, f.lengthTicks, f);
    core (c, rp.type, 0, f.lengthTicks);

    // ---------- strati: SNARE / TOMS / PERC / CYMBAL ----------
    Rng vr; vr.seed (p.voiceSeed * 2246822519u + 3u);
    auto amountFor = [&p] (int voice) -> float
    {
        switch (voice)
        {
            case SNARE: case CLAP: return p.snare;
            case TOM_L: case TOM_M: case TOM_H: return p.toms;
            case CONGA_L: case CONGA_H: case BONGO: case SHAKER: case RIM: return p.perc;
            case CH: case OH: case RIDE: return p.cymbal;
            default: return 0.5f;
        }
    };
    std::vector<FillEvent> kept;
    for (auto e : f.events)
    {
        const float a = amountFor (e.voice);
        if (e.voice == KICK || e.post) { kept.push_back (e); continue; }
        if (a < 0.5f && vr.uni() > a * 2.0f) continue;
        e.vel = juce::jlimit (0.05f, 1.0f, e.vel * (a < 0.5f ? 0.7f + 0.6f * a : 1.0f + 0.3f * (a - 0.5f)));
        kept.push_back (e);
    }
    f.events.swap (kept);

    auto occupied = [&f] (int tick, int voice)
    {
        for (auto& e : f.events) if (e.tick == tick && e.voice == voice) return true;
        return false;
    };
    const int L = f.lengthTicks;
    for (int t = 0; t < L; t += 2)
    {
        const float prog = (float) t / (float) L;
        const float pos = 0.5f + 0.7f * prog;
        const float dens = 0.18f + 0.35f * p.density;
        // rullante / clap
        if (p.snare > 0.5f && vr.uni() < (p.snare - 0.5f) * 2.0f * dens * pos)
        {
            int v = vr.uni() < 0.3f ? CLAP : SNARE;
            if (! occupied (t, v)) c.add (t, v, 0.5f + 0.3f * vr.uni());
        }
        // tom: alti all'inizio, bassi alla fine
        if (p.toms > 0.5f && vr.uni() < (p.toms - 0.5f) * 2.0f * dens * pos)
        {
            int v = prog < 0.34f ? TOM_H : prog < 0.67f ? TOM_M : TOM_L;
            if (! occupied (t, v)) c.add (t, v, 0.62f + 0.25f * vr.uni());
        }
        // percussioni
        if (p.perc > 0.5f && vr.uni() < (p.perc - 0.5f) * 2.0f * dens * 1.1f)
        {
            static const int pv[5] = { CONGA_H, CONGA_L, BONGO, SHAKER, RIM };
            int v = pv[vr.next() % 5];
            if (v == SHAKER && (t % 4) == 0) v = CONGA_H;
            if (! occupied (t, v)) c.add (t, v, 0.45f + 0.25f * vr.uni());
        }
        // piatti
        if (p.cymbal > 0.5f && vr.uni() < (p.cymbal - 0.5f) * 2.0f * (0.3f + 0.45f * p.density))
        {
            int v = (t % TPB) == 4 ? OH : (t % TPB) == 0 ? RIDE : CH;
            if (! occupied (t, v)) c.add (t, v, v == CH ? 0.5f : 0.68f);
        }
    }

    // ---------- cassa: sui quarti, sotto i tom, più fitta verso la fine ----------
    if (p.kick > 0.02f)
    {
        for (int t = TPB; t < L; t += 2)
        {
            const float prog = (float) t / (float) L;
            float pr = 0.0f;
            if (t % TPB == 0) pr = p.kick * 0.95f;                                   // sul quarto
            else if (t % 4 == 0) pr = juce::jmax (0.0f, p.kick - 0.45f) * 1.3f * (0.4f + prog);   // in levare
            else pr = juce::jmax (0.0f, p.kick - 0.7f) * 1.5f * prog * p.density;    // sedicesimi (doppia cassa)
            // con i tom la cassa li accompagna
            bool tomHere = false;
            for (auto& e : f.events) if (e.tick == t && groupOf (e.voice) == G_TOMS) tomHere = true;
            if (tomHere) pr = juce::jmin (1.0f, pr + p.kick * 0.35f);
            if (vr.uni() < pr && ! occupied (t, KICK)) c.add (t, KICK, t % TPB == 0 ? 0.88f : 0.7f);
        }
    }

    // ---------- FX extra sull'ultimo quarto ----------
    const bool hasFx = ! f.fx.empty();
    if (! hasFx && L >= 16 && vr.uni() < p.fx)
    {
        FxOp o;
        if (vr.uni() < 0.55f) { o.kind = FxOp::STUTTER; o.startTick = L - 8; o.endTick = L; o.sliceTicks = vr.uni() < 0.5f ? 2 : 1; o.pitchUp = vr.uni() < 0.5f; }
        else                  { o.kind = FxOp::REVERSE; o.startTick = L - 4; o.endTick = L; }
        f.fx.push_back (o);
    }

    // ---------- crash ----------
    if (p.crashOn1)
    {
        FillEvent e; e.tick = L; e.voice = CRASH; e.vel = 0.9f; e.post = true; f.events.push_back (e);
        // il batterista chiude il fill con cassa + crash insieme
        if (p.kick > 0.15f) { FillEvent k; k.tick = L; k.voice = KICK; k.vel = 0.92f; k.post = true; f.events.push_back (k); }
    }
    bool hasRev = false;
    for (auto& e : f.events) if (e.voice == REVCRASH) hasRev = true;
    if (p.revCrash && ! hasRev) { FillEvent e; e.tick = L; e.voice = REVCRASH; e.vel = 0.85f; e.post = true; f.events.push_back (e); }

    // ordina e toglie i doppioni (stessa voce, stesso tick, stesso flam)
    std::stable_sort (f.events.begin(), f.events.end(), [] (const FillEvent& a, const FillEvent& b)
                      { return a.tick != b.tick ? a.tick < b.tick : a.voice < b.voice; });
    std::vector<FillEvent> uniq;
    for (auto& e : f.events)
    {
        if (! uniq.empty() && uniq.back().tick == e.tick && uniq.back().voice == e.voice && uniq.back().offsetMs == e.offsetMs)
        { uniq.back().vel = juce::jmax (uniq.back().vel, e.vel); continue; }
        uniq.push_back (e);
    }
    f.events.swap (uniq);
    return f;
}
} // namespace drp
