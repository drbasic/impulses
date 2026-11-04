#!/usr/bin/env python3
"""Build shared longitudinal position for both zigzag faces."""
import json, math
from pathlib import Path
root=Path(__file__).resolve().parents[1]
points=json.loads((root/'calibration/camera_topology.json').read_text())['points']
xy=[p['upright_xy'] for p in points]
# On the outer face the physical path runs from index 231 (left) to 338 (right).
outer={231:0.0}
for i in range(232,339):
    outer[i]=outer[i-1]+math.dist(xy[i-1],xy[i])
total=outer[338]
measured=json.loads((root/'calibration/alignment_measurements.json').read_text())['pairs']
knots=[(24,338)]
for pair in measured:
    a,b=sorted((pair['first'],pair['second']))
    if 24<=a<=128 and 231<=b<=338: knots.append((a,b))
knots.append((128,231))
knots.sort()
# Reject conflicting correspondences rather than reverse a traveling wave.
filtered=[]
for a,b in knots:
    if filtered and (a<=filtered[-1][0] or b>=filtered[-1][1]):
        print(f'Excluded conflicting pair {a} <-> {b}')
        continue
    filtered.append((a,b))
assert filtered[0]==(24,338) and filtered[-1]==(128,231)
result=[65535]*413
for i,v in outer.items(): result[i]=round(v*1024/total)
for (a,pa),(b,pb) in zip(filtered,filtered[1:]):
    for i in range(a,b+1):
        v=outer[pa]+(outer[pb]-outer[pa])*(i-a)/(b-a)
        result[i]=round(v*1024/total)
assert all(result[i]!=65535 for i in range(24,129))
header='/* Generated from camera geometry and measured opposite-side pairs. */\n#ifndef ZIGZAG_PATH_H\n#define ZIGZAG_PATH_H\n#include <stdint.h>\n#define ZIGZAG_NONE 65535u\nstatic const uint16_t zigzag_progress[413] = {\n'
header+='\n'.join('    '+', '.join(str(x) for x in result[i:i+12])+',' for i in range(0,413,12))+'\n};\n#endif\n'
(root/'src/zigzag_path.h').write_text(header)
print(f'Generated zigzag path from {len(filtered)} alignment anchors; outer projected length {total:.1f}px')
