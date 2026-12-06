#!/usr/bin/env python3
# Unisce Samples/<kit>/*.flac e kits.json in un solo file Samples.drppak
import json, struct, sys, os
src = sys.argv[1] if len(sys.argv) > 1 else 'Samples'
out = sys.argv[2] if len(sys.argv) > 2 else 'Samples.drppak'
man = json.load(open(os.path.join(src, 'kits.json')))
names = []
for k in man['kits']:
    for layers in k['slots'].values():
        for lay in layers:
            for f in lay:
                if f not in names: names.append(f)
# file in più dentro il pacchetto (libreria dei fill suonati)
for extra in ('fills.json',):
    if os.path.exists(os.path.join(src, extra)): names.append(extra)
blobs = []; off = 0; files = {}
for n in names:
    data = open(os.path.join(src, n), 'rb').read()
    files[n] = [off, len(data)]; off += len(data); blobs.append(data)
man['files'] = files
idx = json.dumps(man, ensure_ascii=False).encode('utf-8')
with open(out, 'wb') as f:
    f.write(b'DRPPAK1\n'); f.write(struct.pack('<q', len(idx))); f.write(idx)
    for b in blobs: f.write(b)
print(out, len(man['kits']), 'kit,', len(names), 'file,', os.path.getsize(out) // (1024 * 1024), 'MB')
