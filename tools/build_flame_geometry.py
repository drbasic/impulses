#!/usr/bin/env python3
"""Build approximate photo-plane positions from user-confirmed contour landmarks."""
import math
import json
import statistics
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# Normalized image coordinates, measured topology order; locations approximated
# from the photo. The 112/112 landmark is recorded as reported by the user.
anchors = [(0,128,245),(23,244,143),(24,244,143),(28,210,158),
           (37,198,87),(38,198,87),(46,183,183),(47,183,183),
           (54,164,99),(55,164,99),(70,128,230),(71,128,230),
           (94,108,25),(95,108,25),(112,55,180),(119,55,84),
           (120,55,84),(124,38,140),(125,38,140),(128,12,140),
           (129,12,140),(151,108,12),(176,244,140),(177,244,140),
           (178,244,140),(205,108,12),(230,12,140),(231,12,140),
           (235,38,140),(236,55,84),(237,55,84),(238,55,84),
           (247,55,180),(248,55,180),(264,108,25),(265,108,25),
           (288,128,230),(289,128,230),(304,164,99),(305,164,99),
           (312,183,183),(313,183,183),(322,198,87),(323,198,87),
           (331,210,158),(332,210,158),(336,225,143),(337,225,143),
           (338,244,143),(339,244,143),(362,128,245),(385,12,143),
           (386,12,143),(387,12,143),(412,128,245)]
# The figure spans about 232 normalized units across 26 cm. At the open
# ends, the two horizontal arms are separated by the measured vertical gaps.
dimensions = json.loads((ROOT / 'calibration/geometry_landmarks.json').read_text())['physical_dimensions']
units_per_cm = 232 / dimensions['figure_diameter_cm']
wall = dimensions['wall_thickness_cm'] * units_per_cm
corner_gap = dimensions['corner_inner_outer_vertex_separation_cm'] * units_per_cm
left_gap = dimensions['left_arc_gap_cm'] * units_per_cm
right_gap = dimensions['right_arc_gap_cm'] * units_per_cm
left_upper, right_upper = 116, 130
left_lower = round(left_upper + left_gap)
right_lower = round(right_upper + right_gap)
# Each sharp corner has two vertices, separated by approximately 3 cm.
# The outer side extends farther along each tooth; offsets are approximate
# screen-plane directions inferred from the photograph.
def shifted_y(y, sign):
    return round(y + sign * corner_gap)

adjustments = {
    23:(244,right_lower), 24:(244,right_lower),
    128:(12,left_upper),129:(12,left_upper),
    176:(244,right_upper),177:(244,right_upper),178:(244,right_upper),
    230:(12,left_upper),231:(12,left_upper),
    338:(244,right_lower),339:(244,right_lower),
    385:(12,left_lower),386:(12,left_lower),387:(12,left_lower),
    # Outer peaks are higher and outer valleys lower than their inner peers.
    28:(210,shifted_y(158,-1)), 331:(210,158),332:(210,158),
    37:(198,shifted_y(87,1)),38:(198,shifted_y(87,1)),
    322:(198,87),323:(198,87),
    46:(183,shifted_y(183,-1)),47:(183,shifted_y(183,-1)),
    312:(183,183),313:(183,183),
    54:(164,shifted_y(99,1)),55:(164,shifted_y(99,1)),
    304:(164,99),305:(164,99),
    70:(128,shifted_y(230,-1)),71:(128,shifted_y(230,-1)),
    288:(128,230),289:(128,230),
    94:(108,shifted_y(25,1)),95:(108,shifted_y(25,1)),
    264:(108,25),265:(108,25),
    112:(55,shifted_y(180,-1)),247:(55,180),248:(55,180),
    119:(55,shifted_y(84,1)),120:(55,shifted_y(84,1)),
    236:(55,84),237:(55,84),238:(55,84),
}

anchors = [(i, *adjustments.get(i, (x, y))) for i, x, y in anchors]
# Circular quarter arcs, with endpoints coinciding with the calibrated landmarks.
arcs = {(0,23):(math.pi/2,0,128,right_lower,116,245-right_lower),
        (129,151):(math.pi,1.5*math.pi,108,left_upper,96,left_upper-12),
        (151,176):(1.5*math.pi,2*math.pi,108,right_upper,136,right_upper-12),
        (178,205):(0,-math.pi/2,108,right_upper,136,right_upper-12),
        (205,230):(-math.pi/2,-math.pi,108,left_upper,96,left_upper-12),
        (339,362):(0,math.pi/2,128,right_lower,116,245-right_lower),
        (362,385):(math.pi/2,math.pi,128,left_lower,116,245-left_lower),
        (387,412):(math.pi,math.pi/2,128,left_lower,116,245-left_lower)}
coords=[None]*413
for a,b in zip(anchors,anchors[1:]):
    start,x0,y0=a; end,x1,y1=b
    arc=arcs.get((start,end))
    for i in range(start,end+1):
        t=(i-start)/(end-start)
        if arc:
            begin,finish,cx,cy,rx,ry=arc
            angle=begin+(finish-begin)*t
            x,y=cx+rx*math.cos(angle),cy+ry*math.sin(angle)
        else: x,y=x0+(x1-x0)*t,y0+(y1-y0)*t
        coords[i]=(max(0,min(255,round(x))),max(0,min(255,round(y))))
assert all(v is not None for v in coords)
# A measured horizontal row constrains relative heights, not its absolute
# position in the photograph. Preserve an estimated baseline and interpolate
# correction to the closest geometry anchors without asserting false accuracy.
rows = json.loads((ROOT / 'calibration/horizontal_rows.json').read_text())['rows']
for row in rows:
    points = row['points']
    level = round(statistics.median(coords[i][1] for i in points))
    corrections = {index: 0 for index, _, _ in anchors}
    corrections.update({index: level - coords[index][1] for index in points})
    controls = sorted(corrections.items())
    adjusted = list(coords)
    for (start, da), (end, db) in zip(controls, controls[1:]):
        for i in range(start, end + 1):
            delta = da + (db - da) * (i - start) / (end - start)
            adjusted[i] = (coords[i][0], max(0, min(255, round(coords[i][1] + delta))))
    coords = adjusted
    assert all(coords[index][1] == level for index in points)
    print(f'Applied horizontal row: {len(points)} positions at estimated y={level}')
assert coords[0] == coords[412] and coords[151] == coords[205]
text='/* Approximate projected positions from user landmarks. */\n#ifndef FLAME_GEOMETRY_H\n#define FLAME_GEOMETRY_H\n#include <stdint.h>\nstatic const uint8_t flame_xy[413][2] = {\n'
text+='\n'.join(f'    {{{x}, {y}}},' for x,y in coords)+'\n};\n#endif\n'
(ROOT/'src/flame_geometry.h').write_text(text)
print(f'Generated {len(coords)} positions from {len(anchors)} landmarks')
