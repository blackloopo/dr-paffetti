#!/usr/bin/env python3
# Prepara i kit di Dr. Paffetti dai campioni originali (licenze libere, vedi CREDITS.txt).
# Uscita: Samples/<KIT>/<SLOT>_v<livello>_r<variazione>.flac (48 kHz, 24 bit) + Samples/kits.json
import os, sys, json, glob, re
import numpy as np, soundfile as sf
from scipy.signal import resample_poly

SRC = sys.argv[1] if len(sys.argv) > 1 else '/home/claude/kits_src'
OUT = sys.argv[2] if len(sys.argv) > 2 else 'Samples'
SR = 48000
VIRT = f'{SRC}/sfzinstruments_virtuosity_drums/Samples'
AVL = f'{SRC}/oramics_sampled/DRUMS/avl-drumkits-1.1'
DM = f'{SRC}/oramics_sampled/DM'
SM = f'{SRC}/smpldsnds_drum-machines'

SLOTS = ['KICK', 'SNARE', 'CLAP', 'RIM', 'TOM_L', 'TOM_M', 'TOM_H', 'CONGA_L', 'CONGA_H', 'BONGO',
         'CH', 'OH', 'RIDE', 'CRASH', 'SHAKER']
# lunghezza massima (s) e picco di riferimento (dBFS) del livello più forte
MAXLEN = dict(KICK=1.6, SNARE=1.6, CLAP=1.4, RIM=0.8, TOM_L=2.6, TOM_M=2.4, TOM_H=2.2, CONGA_L=1.4, CONGA_H=1.2,
              BONGO=1.0, CH=0.7, OH=2.2, RIDE=4.5, CRASH=4.8, SHAKER=0.9)
PEAK = dict(KICK=-2.5, SNARE=-3.5, CLAP=-4.5, RIM=-7, TOM_L=-4, TOM_M=-4, TOM_H=-4.5, CONGA_L=-6, CONGA_H=-6,
            BONGO=-7, CH=-10, OH=-8.5, RIDE=-10, CRASH=-7, SHAKER=-11)

def load(path):
    x, sr = sf.read(path, always_2d=True, dtype='float64')
    if sr != SR:
        from math import gcd
        g = gcd(SR, sr)
        x = resample_poly(x, SR // g, sr // g, axis=0)
    return x

def stereo(x):
    return np.repeat(x, 2, axis=1) if x.shape[1] == 1 else x[:, :2]

def mix(parts):
    """parts = [(path, gain)] stessi colpi da microfoni diversi (allineati)"""
    sigs = [stereo(load(p)) * g for p, g in parts]
    n = max(len(s) for s in sigs)
    out = np.zeros((n, 2))
    for s in sigs: out[:len(s)] += s
    return out

def trim(x, slot):
    mono = np.abs(x).max(axis=1)
    pk = mono.max() + 1e-12
    on = np.argmax(mono > pk * 0.02)
    start = max(0, on - int(0.0015 * SR))
    x = x[start:]
    mono = mono[start:]
    # fine: dove resta sotto -60 dB dal picco
    above = np.where(mono > pk * 0.001)[0]
    end = min(len(x), (above[-1] if len(above) else len(x)) + int(0.02 * SR), int(MAXLEN[slot] * SR))
    x = x[:end].copy()
    f = min(len(x), int(0.03 * SR))
    x[-f:] *= np.linspace(1, 0, f)[:, None] ** 2
    fi = min(len(x), 24)
    x[:fi] *= np.linspace(0, 1, fi)[:, None]
    return x

def avl(name):
    # AVL: file -1..-5, ordinati per forza reale (misurata)
    return [[f'{AVL}/{name}-{i}.wav'] for i in range(1, 6)]

def sortLayers(layers):
    def loud(group):
        x = load(group[0][0] if isinstance(group[0], tuple) else group[0])
        return np.sqrt((x[:int(0.05 * SR)] ** 2).mean())
    return sorted(layers, key=loud)

kits = []

def addKit(kid, name, kind, credit, slots, semis=None, labels=None):
    kits.append(dict(id=kid, name=name, kind=kind, credit=credit, slots=slots, semis=semis or {}, labels=labels or {}))

# ---------------------------------------------------------------- acustici
def virtLayers(mic_gains, art, folder, layers, rrmax, pairs=False):
    """Virtuosity: mix di microfoni. Ritorna [[ [(path,g)...] variazione... ] livello...]"""
    out = []
    base = f'{VIRT}/{list(mic_gains)[0]}/{folder}'
    files = glob.glob(f'{base}/*_{art}_vl*.flac')
    vls = sorted(set(int(re.search(r'_vl(\d+)', f).group(1)) for f in files))
    if pairs:
        # coppie di livelli vicini (il secondo fa da variazione) tra quelli scaricati
        layers, used = [], set()
        for v in vls:
            if v in used: continue
            layers.append(v); used.update({v, v + 1})
    else:
        layers = [v for v in layers if v in vls]
    for vl in layers:
        group = []
        cands = [vl, vl + 1] if pairs else [vl]
        for v in cands:
            for rr in range(1, rrmax + 1):
                suf = f'_vl{v}_rr{rr}' if not pairs else f'_vl{v}'
                if pairs and rr > 1: break
                parts = []
                for mic, g in mic_gains.items():
                    p = f'{VIRT}/{mic}/{folder}/{mic}_{art}{suf}.flac'
                    if not os.path.exists(p) and rr == 1:
                        p = f'{VIRT}/{mic}/{folder}/{mic}_{art}_vl{v}.flac'   # colpi senza variazioni
                    if os.path.exists(p): parts.append((p, g))
                if len(parts) == len(mic_gains): group.append(parts)
        if group: out.append(group)
    return out

KICKMIX = {'kickmic': 1.0, 'oh': 0.32, 'room': 0.22}
SNAREMIX = {'snaremic': 1.0, 'oh': 0.5, 'room': 0.28}
TOMMIX = {'oh': 1.0, 'room': 0.42, 'snaremic': 0.18}
HATMIX = {'oh': 1.0, 'snaremic': 0.28, 'room': 0.18}
CYMMIX = {'oh': 1.0, 'room': 0.35}

def percMid(prefix, maxn=8):
    fs = sorted(glob.glob(f'{VIRT}/perc/mid/*/{prefix}*'))
    return [[f] for f in fs[:maxn]]

def percLayers(prefix, n=8):
    # le percussioni Virtuosity: variazioni dello stesso colpo -> 2 livelli per forza misurata
    fs = sorted(glob.glob(f'{VIRT}/perc/mid/*/{prefix}*'))[:n]
    if not fs: return []
    fs = sorted(fs, key=lambda f: np.sqrt((load(f)[:2400] ** 2).mean()))
    h = len(fs) // 2
    return [[(f, 1.0) for f in fs[:h]], [(f, 1.0) for f in fs[h:]]] if h else [[(fs[0], 1.0)]]

def wrapRR(groups):  # da [[path]] a [[[(path,1)]]]
    return [[[(p, 1.0)] for p in g] for g in groups]

def percSlot(prefix, n=8):
    L = percLayers(prefix, n)
    return [[[x] for x in grp] for grp in L]

handclap = wrapRR(avl('39-HandClap'))
shaker = [[[x] for x in grp] for grp in percLayers('LShaker', 14)]
congaL = percSlot('Tumba_24_HitN', 16)
congaH = percSlot('Conga_22_HitN', 16)
bongo = percSlot('BongoH_Hit1', 16)

addKit('studio', 'STUDIO', 'acoustic', 'Virtuosity Drums (Versilian Studios, CC0)', {
    'KICK':  virtLayers(KICKMIX, 'kick_snoff', 'kick', [1, 2, 3, 4], 3),
    'SNARE': virtLayers(SNAREMIX, 'snare_center', 'snare', [1, 7, 13, 19, 25, 31, 35], 1, pairs=True),
    'CLAP':  handclap,
    'RIM':   virtLayers(SNAREMIX, 'snare_crossstick', 'snare', [1, 6, 11, 16], 1),
    'TOM_L': virtLayers(TOMMIX, 'ltom_center', 'ltom', [1, 4, 8, 12, 15], 1, pairs=True),
    'TOM_M': virtLayers(TOMMIX, 'htom_center', 'htom', [1, 4, 8, 12, 15], 1, pairs=True),
    'TOM_H': virtLayers(TOMMIX, 'htom_center', 'htom', [1, 4, 8, 12, 15], 1, pairs=True),
    'CONGA_L': congaL, 'CONGA_H': congaH, 'BONGO': bongo,
    'CH':    virtLayers(HATMIX, 'hh_closed', 'hh', [1, 2, 3, 4], 3),
    'OH':    virtLayers(HATMIX, 'hh_open', 'hh', [1, 2, 3, 4], 2),
    'RIDE':  virtLayers(CYMMIX, 'ride_ride', 'ride', [1, 2, 3], 3),
    'CRASH': virtLayers(CYMMIX, 'crash_crash', 'crash', [1, 2, 3], 3),
    'SHAKER': shaker,
}, semis={'TOM_M': -4.0, 'TOM_H': 1.0}, labels={})

def avlSlot(name): return wrapRR(avl(name))
addKit('blackpearl', 'BLACK PEARL', 'acoustic', 'AVL Drumkits – Black Pearl (Glen MacArthur, CC BY-SA 4.0)', {
    'KICK': avlSlot('36-Pearl22Kick'), 'SNARE': avlSlot('38-PearlSnare'), 'CLAP': handclap, 'RIM': avlSlot('37-SideStick'),
    'TOM_L': avlSlot('41-Pearl16FloorTom'), 'TOM_M': avlSlot('47-Pearl13Tom2'), 'TOM_H': avlSlot('45-Pearl12Tom'),
    'CONGA_L': congaL, 'CONGA_H': congaH, 'BONGO': bongo,
    'CH': avlSlot('42-SabianRockHatClosed'), 'OH': avlSlot('46-SabianRockHatSemiOpen'),
    'RIDE': avlSlot('51-SabianAAX20Ride'), 'CRASH': avlSlot('49-SabianAA16Crash'), 'SHAKER': avlSlot('64-Maraca'),
})
addKit('redzep', 'RED ZEP', 'acoustic', 'AVL Drumkits – Red Zeppelin (Glen MacArthur, CC-BY-SA 4.0)', {
    'KICK': avlSlot('36-Ludwig26Kick'), 'SNARE': avlSlot('38-PorkpieSnare'), 'CLAP': handclap, 'RIM': avlSlot('37-Sidestick2'),
    'TOM_L': avlSlot('43-Ludwig18FloorTom'), 'TOM_M': avlSlot('41-Ludwig16FloorTom'), 'TOM_H': avlSlot('45-Ludwig14Tom'),
    'CONGA_L': congaL, 'CONGA_H': congaH, 'BONGO': bongo,
    'CH': avlSlot('42-SabianRockHatClosed'), 'OH': avlSlot('46-SabianRockHatSemiOpen'),
    'RIDE': avlSlot('51-ZildjianA24Ride'), 'CRASH': avlSlot('49-ZildjianA20Crash'), 'SHAKER': avlSlot('54-Tambourine'),
})

# ---------------------------------------------------------------- drum machine registrate
def one(*paths):  # un livello, eventuali variazioni
    return [[[(p, 1.0)] for p in paths]]
def two(soft, loud):  # due livelli (normale, accento)
    return [[[(soft, 1.0)]], [[(loud, 1.0)]]]

T8 = f'{SM}/TR-808'
addKit('tr808', 'TR-808', 'machine', 'Roland TR-808 – Michael Fischer / Technopolis sample set (free)', {
    'KICK': one(f'{T8}/kick/bd2550.ogg'), 'SNARE': one(f'{T8}/snare/sd2575.ogg'), 'CLAP': one(f'{T8}/clap/cp.ogg'),
    'RIM': one(f'{T8}/rimshot/rs.ogg'), 'TOM_L': one(f'{T8}/tom-low/lt50.ogg'), 'TOM_M': one(f'{T8}/mid-tom/mt50.ogg'),
    'TOM_H': one(f'{T8}/tom-hi/ht50.ogg'), 'CONGA_L': one(f'{T8}/conga-low/lc50.ogg'), 'CONGA_H': one(f'{T8}/conga-hi/hc50.ogg'),
    'BONGO': one(f'{T8}/conga-mid/mc75.ogg'), 'CH': one(f'{T8}/hihat-close/ch.ogg'), 'OH': one(f'{T8}/hihat-open/oh50.ogg'),
    'RIDE': one(f'{T8}/cymbal/cy5025.ogg'), 'CRASH': one(f'{T8}/cymbal/cy5075.ogg'), 'SHAKER': one(f'{T8}/maraca/ma.ogg'),
})
LM = f'{DM}/LM-2/samples'
addKit('linn', 'LINNDRUM', 'machine', 'LinnDrum LM-2 (public domain, via oramics/sampled)', {
    'KICK': one(f'{LM}/kick.wav'), 'SNARE': one(f'{LM}/snare-m.wav'), 'CLAP': one(f'{LM}/clap.wav'), 'RIM': one(f'{LM}/stick-m.wav'),
    'TOM_L': one(f'{LM}/tom-l.wav'), 'TOM_M': one(f'{LM}/tom-m.wav'), 'TOM_H': one(f'{LM}/tom-h.wav'),
    'CONGA_L': one(f'{LM}/conga-l.wav'), 'CONGA_H': one(f'{LM}/conga-h.wav'), 'BONGO': one(f'{LM}/conga-hh.wav'),
    'CH': [[[(f'{LM}/hihat-closed-short.wav', 1.0)], [(f'{LM}/hihat-closed.wav', 1.0)]]], 'OH': one(f'{LM}/hihat-open.wav'),
    'RIDE': one(f'{LM}/ride.wav'), 'CRASH': one(f'{LM}/crash.wav'), 'SHAKER': one(f'{LM}/cabasa.wav'),
})
CR = f'{DM}/CR-78/samples'
addKit('cr78', 'CR-78', 'machine', 'Roland CR-78 (public domain, via oramics/sampled)', {
    'KICK': two(f'{CR}/kick.wav', f'{CR}/kick-accent.wav'), 'SNARE': two(f'{CR}/snare.wav', f'{CR}/snare-accent.wav'),
    'CLAP': one(f'{T8}/clap/cp.ogg'), 'RIM': one(f'{CR}/rim.wav'),
    'TOM_L': one(f'{CR}/conga-l.wav'), 'TOM_M': one(f'{CR}/bongo-l.wav'), 'TOM_H': one(f'{CR}/bongo-h.wav'),
    'CONGA_L': one(f'{CR}/conga-l.wav'), 'CONGA_H': one(f'{CR}/bongo-l.wav'), 'BONGO': one(f'{CR}/bongo-h.wav'),
    'CH': two(f'{CR}/hihat.wav', f'{CR}/hihat-accent.wav'), 'OH': one(f'{CR}/hihat-metal.wav'),
    'RIDE': one(f'{CR}/cymbal.wav'), 'CRASH': one(f'{CR}/cymbal.wav'), 'SHAKER': one(f'{CR}/tamb-short.wav'),
}, semis={'TOM_L': -5.0, 'TOM_M': -5.0, 'TOM_H': -4.0}, labels={'CLAP': 'CLAP 808'})
DT = f'{SM}/Sequential-Circuits-Drumtraks'
addKit('drumtraks', 'DRUMTRAKS', 'machine', 'Sequential Circuits Drumtraks (public domain, via smpldsnds)', {
    'KICK': one(f'{DT}/DT_Kick.ogg'), 'SNARE': one(f'{DT}/DT_Snare.ogg'), 'CLAP': one(f'{DT}/DT_Clap.ogg'), 'RIM': one(f'{DT}/DT_Rimshot.ogg'),
    'TOM_L': one(f'{DT}/DT_Tom02.ogg'), 'TOM_M': one(f'{DT}/DT_Tom02.ogg'), 'TOM_H': one(f'{DT}/DT_Tom01.ogg'),
    'CONGA_L': one(f'{LM}/conga-l.wav'), 'CONGA_H': one(f'{LM}/conga-h.wav'), 'BONGO': one(f'{LM}/conga-hh.wav'),
    'CH': one(f'{DT}/DT_Closedhat.ogg'), 'OH': one(f'{DT}/DT_Openhat.ogg'), 'RIDE': one(f'{DT}/DT_Ride.ogg'),
    'CRASH': one(f'{DT}/DT_Crash.ogg'), 'SHAKER': one(f'{DT}/DT_Cabasa.ogg'),
}, semis={'TOM_L': -4.0}, labels={})
C8 = f'{SM}/Roland-CR-8000'
addKit('cr8000', 'CR-8000', 'machine', 'Roland CR-8000 (public domain, via smpldsnds)', {
    'KICK': one(f'{C8}/kick.ogg'), 'SNARE': one(f'{C8}/snare.ogg'), 'CLAP': one(f'{C8}/clap.ogg'), 'RIM': one(f'{C8}/rimshot.ogg'),
    'TOM_L': one(f'{C8}/tom-low.ogg'), 'TOM_M': one(f'{C8}/tom-low.ogg'), 'TOM_H': one(f'{C8}/tom-high.ogg'),
    'CONGA_L': one(f'{C8}/conga-low.ogg'), 'CONGA_H': one(f'{C8}/conga-high.ogg'), 'BONGO': one(f'{C8}/conga-high.ogg'),
    'CH': one(f'{C8}/hihat-closed.ogg'), 'OH': one(f'{C8}/hihat-open.ogg'), 'RIDE': one(f'{C8}/cymball.ogg'),
    'CRASH': one(f'{C8}/cymball.ogg'), 'SHAKER': one(f'{LM}/cabasa.wav'),
}, semis={'TOM_M': 3.0, 'BONGO': 4.0}, labels={})
RZ = f'{SM}/Casio-RZ1'
addKit('rz1', 'RZ-1', 'machine', 'Casio RZ-1 (public domain, via smpldsnds)', {
    'KICK': one(f'{RZ}/kick.ogg'), 'SNARE': one(f'{RZ}/snare.ogg'), 'CLAP': one(f'{RZ}/clap.ogg'), 'RIM': one(f'{RZ}/clave.ogg'),
    'TOM_L': one(f'{RZ}/tom-3.ogg'), 'TOM_M': one(f'{RZ}/tom-2.ogg'), 'TOM_H': one(f'{RZ}/tom-1.ogg'),
    'CONGA_L': one(f'{LM}/conga-l.wav'), 'CONGA_H': one(f'{LM}/conga-h.wav'), 'BONGO': one(f'{RZ}/cowbell.ogg'),
    'CH': one(f'{RZ}/hihat-closed.ogg'), 'OH': one(f'{RZ}/hihat-open.ogg'), 'RIDE': one(f'{RZ}/ride.ogg'),
    'CRASH': one(f'{RZ}/crash.ogg'), 'SHAKER': one(f'{LM}/cabasa.wav'),
}, labels={'BONGO': 'COWBELL'})
T5 = f'{DM}/TR-505/samples'
addKit('tr505', 'TR-505', 'machine', 'Roland TR-505 (public domain, via oramics/sampled)', {
    'KICK': one(f'{T5}/tr505-kick.wav'), 'SNARE': one(f'{T5}/tr505-snare.wav'), 'CLAP': one(f'{T5}/tr505-clap.wav'), 'RIM': one(f'{T5}/tr505-rim.wav'),
    'TOM_L': one(f'{T5}/tr505-tom-l.wav'), 'TOM_M': one(f'{T5}/tr505-tom-m.wav'), 'TOM_H': one(f'{T5}/tr505-tom-h.wav'),
    'CONGA_L': one(f'{T5}/tr505-conga-l.wav'), 'CONGA_H': one(f'{T5}/tr505-conga-h.wav'), 'BONGO': one(f'{T5}/tr505-timbal.wav'),
    'CH': one(f'{T5}/tr505-hihat-closed.wav'), 'OH': one(f'{T5}/tr505-hihat-open.wav'), 'RIDE': one(f'{T5}/tr505-ride.wav'),
    'CRASH': one(f'{T5}/tr505-crash.wav'), 'SHAKER': one(f'{LM}/cabasa.wav'),
}, labels={'BONGO': 'TIMBALE'})

# ---------------------------------------------------------------- scrittura
os.makedirs(OUT, exist_ok=True)
manifest = dict(version=1, sampleRate=SR, slots=SLOTS, kits=[])
total = 0

def kitLoudness(k):
    # energia dei primi 150 ms di cassa e rullante (livello più forte), dopo la normalizzazione di picco
    vals = []
    for slot in ('KICK', 'SNARE'):
        layers = k['slots'].get(slot) or []
        if not layers: continue
        x = trim(mix(layers[-1][0]), slot)
        pk = np.abs(x).max() + 1e-12
        x = x * (10 ** (PEAK[slot] / 20) / pk)
        vals.append(np.sqrt((x[:int(0.15 * SR)] ** 2).mean()))
    return float(np.mean(vals))
loud = {k['id']: kitLoudness(k) for k in kits}
target = float(np.median(list(loud.values())))
trimDb = {kid: min(0.0, 20 * np.log10(target / v)) for kid, v in loud.items()}
print('livellamento kit (dB):', {k: round(v, 1) for k, v in trimDb.items()})

for k in kits:
    kd = dict(id=k['id'], name=k['name'], kind=k['kind'], credit=k['credit'], semis=k['semis'], labels=k['labels'], slots={})
    os.makedirs(f"{OUT}/{k['id']}", exist_ok=True)
    for slot in SLOTS:
        layers = k['slots'].get(slot) or []
        rendered = []
        for li, group in enumerate(layers):
            rr = []
            for parts in group:
                try:
                    x = trim(mix(parts), slot)
                except Exception as e:
                    print('  ERRORE', k['id'], slot, parts[0][0], e); continue
                rr.append(x)
            if rr: rendered.append(rr)
        if not rendered:
            print('  manca', k['id'], slot); continue
        # ordina i livelli per forza (attacco) e livella tutto lo slot insieme
        rendered.sort(key=lambda g: np.mean([np.sqrt((x[:int(0.04 * SR)] ** 2).mean()) for x in g]))
        pk = max(np.abs(x).max() for x in rendered[-1])
        gain = 10 ** ((PEAK[slot] + trimDb[k['id']]) / 20) / (pk + 1e-12)
        files = []
        for li, g in enumerate(rendered):
            lay = []
            for ri, x in enumerate(g):
                fn = f"{k['id']}/{slot}_v{li + 1}_r{ri + 1}.flac"
                y = np.clip(x * gain, -1, 1)
                # mono se i due canali sono uguali (drum machine): metà spazio
                if np.allclose(y[:, 0], y[:, 1], atol=1e-6): y = y[:, :1]
                sf.write(f'{OUT}/{fn}', y, SR, subtype='PCM_24', format='FLAC')
                total += os.path.getsize(f'{OUT}/{fn}')
                lay.append(fn)
            files.append(lay)
        kd['slots'][slot] = files
    manifest['kits'].append(kd)
    print(f"{k['name']:12s} {sum(len(l) for s in kd['slots'].values() for l in s):4d} file, {len(kd['slots'])} slot")
json.dump(manifest, open(f'{OUT}/kits.json', 'w'), indent=1)
print(f'Totale {total / 1e6:.1f} MB')
