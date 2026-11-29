"""TV v3: assembly STEPs (housing only, and housing + Waveshare board STEP + speaker + screws) and one 3MF per part."""
import sys, os
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE+"/../lib"); sys.path.insert(0, HERE)
import build_tv_v3 as B
from orvo_common import *
from load_board import board_solids
import trimesh
os.makedirs(HERE+"/3mf", exist_ok=True)
for f in sorted(os.listdir(HERE+"/stl")):
    if f.endswith(".stl"):
        m=trimesh.load(HERE+"/stl/"+f, force='mesh'); m.apply_translation([128-(m.bounds[0][0]+m.bounds[1][0])/2, 128-(m.bounds[0][1]+m.bounds[1][1])/2, -m.bounds[0][2]])
        write_3mf(HERE+"/3mf/"+f[:-4]+".3mf", [(f[:-4], m)])
def lab(s,n):
    s=Compound(s.solids()) if not isinstance(s,Compound) else s
    s.label=n; return s
housing=[lab(v,k) for k,v in {**B.white, **B.bronze}.items()]
extras=[lab(B.screws(),"screws_4xM2.5x14_board_4xM2.5x20_shell"), lab(B.HW["speaker"],"speaker_assumed_30x30x5")]
export_step(Compound(children=housing+extras), HERE+"/step/tv3_assembly_housing.step")
S=board_solids()
board=Compound(children=S); board.label="Waveshare_ESP32-P4-WIFI6-Touch-LCD-4.3_STEP_20260411"
export_step(Compound(children=housing+extras+[board]), HERE+"/step/tv3_assembly_with_board.step")
print("ok", os.path.getsize(HERE+"/step/tv3_assembly_with_board.step")/1e6, "MB")
