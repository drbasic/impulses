#!/usr/bin/env python3
"""Generate a provisional display map and firmware positions from a camera scan."""
import json
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
data=json.loads((ROOT/'calibration/camera_topology.json').read_text())
points=data['points']
if len(points)!=413 or any(p['index']!=i or 'upright_xy' not in p for i,p in enumerate(points)):
    raise ValueError('Camera map incomplete or indices out of order')
coords=[p['upright_xy'] for p in points]
xs=[p[0] for p in coords];ys=[p[1] for p in coords]
cx=(min(xs)+max(xs))/2;cy=(min(ys)+max(ys))/2
scale=230/max(max(xs)-min(xs),max(ys)-min(ys))
normal=[(max(0,min(255,round(128+(x-cx)*scale))),max(0,min(255,round(128+(y-cy)*scale)))) for x,y in coords]
header='/* Camera-derived positions; provisional, includes points marked for review. */\n#ifndef FLAME_GEOMETRY_H\n#define FLAME_GEOMETRY_H\n#include <stdint.h>\nstatic const uint8_t flame_xy[413][2] = {\n'
header+='\n'.join(f'    {{{x}, {y}}},' for x,y in normal)+'\n};\n#endif\n'
(ROOT/'src/flame_geometry.h').write_text(header)
w,h=data['image_size']
svg=[f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}">',
     f'<rect width="{w}" height="{h}" fill="#111827"/>',
     '<text x="40" y="45" fill="white" font-family="sans-serif" font-size="20">Camera scan: 413 LEDs, red = review, numbers = global index</text>']
for start,end,color in [(0,159,'#ff8c76'),(159,413,'#64b5ff')]:
    line=' '.join(f'{coords[i][0]},{coords[i][1]}' for i in range(start,end))
    svg.append(f'<polyline points="{line}" fill="none" stroke="{color}" stroke-opacity=".5" stroke-width="1.5"/>')
for p in points:
    x,y=p['upright_xy']; index=p['index']; color='#ff4050' if p['status']=='review' else '#a6efc9'
    svg.append(f'<circle cx="{x}" cy="{y}" r="{3 if p["status"]=="review" else 1.8}" fill="{color}"/>')
    if index%20==0 or p['status']=='review':
        svg.append(f'<text x="{x+5}" y="{y-5}" fill="white" font-family="sans-serif" font-size="10">{index}</text>')
svg.append('</svg>')
(ROOT/'calibration/camera_topology.svg').write_text('\n'.join(svg))
print(f'Generated firmware coordinates and SVG; {sum(p["status"]=="review" for p in points)} points require review')
