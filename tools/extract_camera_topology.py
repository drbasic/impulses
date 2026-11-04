#!/usr/bin/env python3
"""Extract tentative projected pixel coordinates from a fixed-camera scan."""
import json
from pathlib import Path
import cv2
import numpy as np

root=Path(__file__).resolve().parents[1]
folder=root/'calibration/camera_scan_short'
bg=cv2.imread(str(folder/'background.jpg'))
if bg is None: raise RuntimeError('Missing dark frame')
h,w=bg.shape[:2]
# Camera is upside down. Detection is restricted to the figure's bounding box.
mask=np.zeros((h,w),np.uint8); mask[85:610,410:960]=1
base=cv2.cvtColor(bg,cv2.COLOR_BGR2GRAY).astype(np.int16)
points=[]
for i in range(413):
    image=cv2.imread(str(folder/f'{i:03d}.jpg'))
    if image is None: raise RuntimeError(f'Missing image {i}')
    grey=cv2.cvtColor(image,cv2.COLOR_BGR2GRAY).astype(np.int16)
    diff=np.maximum(grey-base,0).astype(np.uint8)*mask
    peak=int(diff.max())
    if peak<20:
        points.append({'index':i,'status':'unresolved','peak':peak});continue
    # Keep only the compact bright core, not the large diffuse reflected halo.
    _,binary=cv2.threshold(diff,max(30,int(peak*.82)),255,cv2.THRESH_BINARY)
    n,labels,stats,centers=cv2.connectedComponentsWithStats(binary)
    candidates=[]
    for k in range(1,n):
        x,y,bw,bh,area=map(int,stats[k])
        if area<2: continue
        strength=int(diff[labels==k].sum())
        candidates.append((strength,k,x,y,bw,bh,area))
    if not candidates:
        points.append({'index':i,'status':'unresolved','peak':peak});continue
    candidates.sort(reverse=True)
    strength,k,x,y,bw,bh,area=candidates[0]
    cx,cy=centers[k]
    status='approximate'
    flags=[]
    if bw>28 or bh>28: flags.append('large_or_saturated_core')
    if len(candidates)>1 and candidates[1][0]>strength*.65: flags.append('multiple_bright_regions')
    if peak<45: flags.append('weak_signal')
    if flags: status='review'
    points.append({'index':i,'camera_xy':[round(float(cx),1),round(float(cy),1)],
                   'upright_xy':[round(w-1-float(cx),1),round(h-1-float(cy),1)],
                   'peak':peak,'core_size':[bw,bh],'status':status,'flags':flags})
# Large jumps between successive addresses indicate an obscured LED, reflection,
# cable transition or camera artifact. Mark both neighbours for inspection.
for i in range(1,len(points)):
    a,b=points[i-1],points[i]
    if 'camera_xy' not in a or 'camera_xy' not in b: continue
    distance=((a['camera_xy'][0]-b['camera_xy'][0])**2+(a['camera_xy'][1]-b['camera_xy'][1])**2)**.5
    if distance>24:
        for point in (a,b):
            point['status']='review'
            point['flags'].append('large_jump_to_neighbor')
result={'numbering':'global_contour_0_412','image_size':[w,h],
        'rotation_to_upright_degrees':180,'method':'background subtraction, bright component centroid',
        'limitations':'Tentative projected positions: saturation and reflections can displace centroid; no perspective or wall-depth correction.',
        'points':points}
(root/'calibration/camera_topology.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
from collections import Counter
print('Detection statuses:',dict(Counter(x['status'] for x in points)))
