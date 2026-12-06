#pragma once
#include "DrumVoices.h"
#include <vector>
#include <random>

namespace drp
{
constexpr int TPB = 8;   // tick per quarto (griglia a 32esimi)

enum FillType
{
    FT_SNARE_ROLL = 0, FT_CLAP_ROLL, FT_TOM_RUN, FT_TOM_CLIMB, FT_TRIBAL, FT_HAT_BURST,
    FT_RIDE_SWELL, FT_HOUSE_GHOST, FT_STUTTER, FT_REVERSE, FT_DROP, FT_MIX, NUM_FILL_TYPES
};

inline const char* fillTypeName (int t)
{
    static const char* n[] = { "SNARE ROLL", "CLAP ROLL", "TOM RUN", "TOM CLIMB", "TRIBAL", "HAT BURST",
                               "RIDE SWELL", "HOUSE GHOST", "STUTTER", "REVERSE", "DROP", "MIX" };
    return (t >= 0 && t < NUM_FILL_TYPES) ? n[t] : "?";
}

struct FillEvent
{
    int tick = 0;            // posizione in 32esimi dall'inizio del fill
    int voice = SNARE;
    float vel = 0.8f;
    float semis = 0.0f;      // intonazione extra
    float offsetMs = 0.0f;   // spostamento fisso (flam)
    bool post = false;       // fuori dagli effetti stutter/reverse (crash sull'uno, crash al contrario)
    float beat = -1.0f;      // posizione esatta in battiti (fill suonati da un batterista: tempo umano vero)
};

struct FxOp
{
    enum Kind { STUTTER, REVERSE } kind = STUTTER;
    int startTick = 0, endTick = 0;
    int sliceTicks = 2;      // per lo stutter: lunghezza della fetta ripetuta
    int sourceTick = -1;     // da dove si prende la fetta (-1 = inizio della zona)
    bool pitchUp = false;    // lo stutter sale di intonazione
};

struct Fill
{
    int lengthTicks = 4 * TPB;
    std::vector<FillEvent> events;
    std::vector<FxOp> fx;
};

struct FillParams
{
    int type = FT_SNARE_ROLL;
    int lengthBeats = 4;     // 2, 4 o 8
    float density = 0.6f, variation = 0.4f, build = 0.6f, fx = 0.2f;
    float snare = 0.5f, toms = 0.5f, perc = 0.5f, cymbal = 0.5f;   // 0.5 = come previsto dal tipo
    float kick = 0.4f;       // cassa dentro il fill (come un batterista)
    bool crashOn1 = true, revCrash = false;
    uint32_t rhythmSeed = 1, voiceSeed = 1;
};

class FillGenerator
{
public:
    // genera il fill. Se "lockedRhythm" non è nullo, il ritmo base resta quello (Pattern Lock)
    static Fill generate (const FillParams& p, const FillParams* lockedRhythm = nullptr);

private:
    struct Ctx;
    static void core (Ctx&, int type, int start, int len);
    static void snareRoll (Ctx&, int start, int len, int voice);
    static void tomRun (Ctx&, int start, int len, bool up);
    static void tribal (Ctx&, int start, int len);
    static void hatBurst (Ctx&, int start, int len);
    static void rideSwell (Ctx&, int start, int len);
    static void houseGhost (Ctx&, int start, int len);
    static void stutter (Ctx&, int start, int len);
    static void reverse (Ctx&, int start, int len);
    static void drop (Ctx&, int start, int len);
};
} // namespace drp
