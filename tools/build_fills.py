#!/usr/bin/env python3
# Fill suonati da batteristi veri (Groove MIDI Dataset, Google, CC BY 4.0), solo stili adatti alla house.
# Uscita: Samples/fills.json  — ogni fill: stile, BPM originale, battiti, note [beat, voce, velocity]
import csv, json, sys, os, collections
import mido

SRC = sys.argv[1] if len(sys.argv) > 1 else '/home/claude/gmd/groove'
OUT = sys.argv[2] if len(sys.argv) > 2 else 'Samples/fills.json'

KEEP = {'funk', 'soul', 'latin', 'afrocuban', 'hiphop', 'reggae', 'neworleans', 'gospel'}
# voci del plugin (stesso ordine di DrumVoices.h)
KICK, SNARE, CLAP, RIM, TOM_L, TOM_M, TOM_H, CONGA_L, CONGA_H, BONGO, CH, OH, RIDE, CRASH, SHAKER = range(15)
# Roland TD-11 -> voce, moltiplicatore di velocity
MAP = {36: (KICK, 1.0), 38: (SNARE, 1.0), 40: (SNARE, 1.08), 37: (RIM, 1.0),
       48: (TOM_H, 1.0), 50: (TOM_H, 1.0), 45: (TOM_M, 1.0), 47: (TOM_M, 1.0), 43: (TOM_L, 1.0), 58: (TOM_L, 1.0),
       42: (CH, 1.0), 22: (CH, 1.0), 44: (CH, 0.55), 46: (OH, 1.0), 26: (OH, 1.0),
       49: (CRASH, 1.0), 55: (CRASH, 1.0), 57: (CRASH, 1.0), 52: (CRASH, 1.0), 51: (RIDE, 1.0), 59: (RIDE, 1.0), 53: (RIDE, 1.15)}
STYLE_NAME = {'funk': 'FUNK', 'soul': 'SOUL', 'latin': 'LATIN', 'afrocuban': 'AFRO', 'hiphop': 'HIP HOP',
              'reggae': 'REGGAE', 'neworleans': 'NOLA', 'gospel': 'GOSPEL'}

rows = [r for r in csv.DictReader(open(f'{SRC}/info.csv')) if r['beat_type'] == 'fill']
fills = []
skipped = collections.Counter()
for r in rows:
    style = r['style'].split('/')[0]
    if style not in KEEP: skipped['stile'] += 1; continue
    bpm = int(r['bpm'])
    if bpm < 88 or bpm > 140: skipped['tempo'] += 1; continue
    m = mido.MidiFile(f"{SRC}/{r['midi_filename']}")
    tpb = m.ticks_per_beat
    t = 0; ev = []
    for msg in mido.merge_tracks(m.tracks):
        t += msg.time
        if msg.type == 'note_on' and msg.velocity > 0 and msg.note in MAP:
            v, mul = MAP[msg.note]
            ev.append([round(t / tpb, 4), v, round(min(1.0, msg.velocity / 127 * mul), 3)])
    if len(ev) < 4: skipped['poche note'] += 1; continue
    total = ev[-1][0]
    beats = 4 if total < 4.0 else 8
    if total >= 8.0: skipped['troppo lungo'] += 1; continue
    first = ev[0][0]
    start = 0.0
    # se il batterista entra dopo metà battuta è un fill di mezza battuta
    if beats == 4 and first >= 1.9: start = 2.0; beats = 2
    ev = [[round(b - start, 4), v, vel] for b, v, vel in ev if b >= start - 0.15]
    for e in ev: e[0] = max(0.0, e[0])
    # niente fill troppo frenetici: colpi (senza charleston) per battito
    hits = sum(1 for e in ev if e[1] not in (CH, OH, RIDE))
    if hits / beats > 7.5: skipped['frenetico'] += 1; continue
    # tipo di fill dal contenuto
    cnt = collections.Counter(e[1] for e in ev)
    toms = cnt[TOM_L] + cnt[TOM_M] + cnt[TOM_H]
    kind = 'TOM' if toms >= max(3, cnt[SNARE] * 0.6) else ('HAT' if cnt[CH] + cnt[OH] > cnt[SNARE] else 'SNARE')
    fills.append(dict(id=f"{style}-{len(fills) + 1:03d}", style=STYLE_NAME[style], sub=r['style'].split('/')[-1],
                      bpm=bpm, beats=beats, kind=kind, drummer=r['drummer'], ev=ev))

# Riccardo odia il numero 17: nessun conteggio (per stile, lunghezza, tipo, totale) deve fare 17
def no17():
    changed = True
    while changed:
        changed = False
        for key in ('style', 'beats', 'kind'):
            c = collections.Counter(f[key] for f in fills)
            for val, n in c.items():
                if n == 17:
                    # toglie il fill più povero (meno colpi) di quel gruppo
                    weakest = min((f for f in fills if f[key] == val), key=lambda f: len(f['ev']))
                    fills.remove(weakest); changed = True
        if len(fills) == 17 or len(fills) % 100 == 17:
            fills.remove(min(fills, key=lambda f: len(f['ev']))); changed = True
no17()
# numeri per stile (FUNK 001, 002...), saltando ogni numero che finisce in 17
counter = collections.Counter()
for f in fills:
    st = f['style']
    counter[st] += 1
    while counter[st] % 100 == 17: counter[st] += 1
    f['id'] = f"{f['id'].split('-')[0]}-{counter[st]:03d}"

json.dump(dict(source='Groove MIDI Dataset (Google LLC), CC BY 4.0', fills=fills), open(OUT, 'w'), separators=(',', ':'))
print(len(fills), 'fill tenuti; scartati:', dict(skipped))
print('per stile:', collections.Counter(f['style'] for f in fills))
print('per lunghezza:', collections.Counter(f['beats'] for f in fills), 'per tipo:', collections.Counter(f['kind'] for f in fills))
print(os.path.getsize(OUT) // 1024, 'KB')
