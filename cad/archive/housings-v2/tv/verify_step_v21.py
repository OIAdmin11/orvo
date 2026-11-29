"""v2.1: check the rebuilt shells against Waveshare's official ESP32-P4-Module-DEV-KIT STEP model (refs/p4-mech)."""
import sys, os, json, time
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE+"/../lib")
from orvo_common import *
from OCP.gp import gp_Trsf
from OCP.TopLoc import TopLoc_Location
DZ=0.0
t=time.time()
a=import_step(HERE+"/../refs/p4-mech/P4-DEV-KIT-20250427.stp")
T=gp_Trsf(); T.SetValues(-1,0,0,42.5, 0,0,1,PCB_Y1, 0,1,0,-28.0+DZ)
loc=Location(TopLoc_Location(T))
solids=[loc*s for s in a.solids()]
print("step solids",len(solids),round(time.time()-t,1),flush=True)
back=import_step(HERE+"/step/tv_back_shell.step"); front=import_step(HERE+"/step/tv_front_shell.step")
bb=Compound(solids).bounding_box(); print("board STEP in robot coords",bb.min,bb.max)
import trimesh
from scipy.spatial import cKDTree
res={}
for nm,sh in (("tv_back_shell",back),("tv_front_shell",front)):
    V,F=tess(sh,0.05); m=trimesh.Trimesh(V,F,process=True)
    pts,_=trimesh.sample.sample_surface_even(m, 400000) if False else (None,None)
    samp=np.vstack([m.vertices, trimesh.sample.sample_surface(m, 600000)[0]])
    kd=cKDTree(samp); rows=[]
    for i,s in enumerate(solids):
        Vs,Fs=tess(s,0.1)
        if len(Vs)==0: continue
        dd,_=kd.query(Vs); approx=float(dd.min())
        if approx<2.0:
            d=s.distance_to(sh); v=0.0
            if d<1e-6:
                try: v=(s&sh).volume
                except Exception: v=float('nan')
            b=s.bounding_box()
            rows.append(dict(i=i,min_mm=round(d,3),overlap_mm3=round(v,3),bbox=[round(x,2) for x in (b.min.X,b.min.Y,b.min.Z,b.max.X,b.max.Y,b.max.Z)]))
    rows.sort(key=lambda r:r["min_mm"]); res[nm]=rows
    print(nm, "solids within ~2 mm:",len(rows), "overlaps:",[r for r in rows if r["overlap_mm3"]>1e-3], flush=True)
    for r in rows[:15]: print("  ",r, flush=True)
# hole alignment: board hole centres vs post axes
holes=[bxz(bx,bz) for bx,bz in P4_HOLES]
res["hole_centres_robot_xz"]=holes
json.dump(res,open(HERE+"/step_check_v2.1.json","w"),indent=1)
print("done",round(time.time()-t,1))
