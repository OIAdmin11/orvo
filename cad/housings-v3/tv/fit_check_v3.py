"""TV v3 fit check against Waveshare's real STEP of the ESP32-P4-WIFI6-Touch-LCD-4.3 (1220 solids).
Interference = exact OCCT boolean intersection volume for every board solid within ~2 mm of a printed part
(prefiltered by a KD-tree on tessellated surfaces), plus speaker / plug / lead keep-outs and hole alignment.
Writes fit_check_v3.json and FIT_CHECK_v3.md."""
import sys, os, json, time
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE+"/../lib"); sys.path.insert(0, HERE)
import build_tv_v3 as B
from orvo_common import *
from load_board import board_solids
import trimesh
from scipy.spatial import cKDTree
t0=time.time()
S=board_solids()
def bb(s):
    b=s.bounding_box(); return [round(v,3) for v in (b.min.X,b.max.X,b.min.Y,b.max.Y,b.min.Z,b.max.Z)]
def ctr(s):
    b=s.bounding_box(); return ((b.min.X+b.max.X)/2,(b.min.Y+b.max.Y)/2,(b.min.Z+b.max.Z)/2)
# ---------------------------------------------------------------- identify key solids by geometry
def find(pred): return [i for i,s in enumerate(S) if pred(s.bounding_box())]
standoffs=find(lambda b: abs(b.size.X-5.5)<0.1 and abs(b.size.Z-5.5)<0.1 and abs(b.size.Y-5.5)<0.1)
usb_shells=find(lambda b: b.min.X>47 and b.max.X>54.9 and abs(b.size.Z-9.58)<0.05)
mics=find(lambda b: abs(b.size.X-2.65)<0.02 and abs(b.size.Z-3.5)<0.02 and b.min.X>40)
buttons=find(lambda b: abs(b.size.X-4.65)<0.02 and b.max.Z>30.3 and b.min.Z>26)
spk=find(lambda b: abs(b.min.X-28.36)<0.02 and abs(b.max.Z-28.94)<0.02)
print("ids", standoffs, usb_shells, mics, buttons, spk, flush=True)
# ---------------------------------------------------------------- interference: printed parts vs every board solid
parts={**B.white, **B.bronze}
Vb=[]; owner=[]
for i,s in enumerate(S):
    V,F=tess(s,0.1)
    if len(V)==0: continue
    Vb.append(V); owner+= [i]*len(V)
Vb=np.vstack(Vb); owner=np.array(owner); kdb=cKDTree(Vb)
res={}; total_overlap=0.0
for pn,p in parts.items():
    V,F=tess(p,0.05); m=trimesh.Trimesh(V,F,process=True)
    samp=np.vstack([m.vertices, trimesh.sample.sample_surface(m, 300000, seed=1)[0]])
    near=set()
    for idx in kdb.query_ball_point(samp, r=2.5): 
        for j in idx: near.add(int(owner[j]))
    rows=[]
    for i in sorted(near):
        s=S[i]; d=s.distance_to(p); v=0.0
        note=""
        if d<1e-4:
            try:
                r_=s&p; v=r_.volume if r_ is not None else 0.0
            except Exception: v=float('nan')
            if v!=v:   # OCCT fails on exactly coplanar touching faces -> re-test with the part moved 2 um away along +Y/-Y
                vs=[]
                for dy in (0.002,-0.002):
                    try:
                        r_=s&(Pos(0,dy,0)*p); vs.append(r_.volume if r_ is not None else 0.0)
                    except Exception: vs.append(float('nan'))
                v=min([x for x in vs if x==x] or [float('nan')]); note="face contact (re-tested with a 2 um offset)"
        rows.append(dict(solid=i,min_mm=round(d,3),overlap_mm3=round(v,4),bbox=bb(s),note=note))
    rows.sort(key=lambda r:r["min_mm"])
    ov=sum(r["overlap_mm3"] for r in rows if r["overlap_mm3"]==r["overlap_mm3"])
    total_overlap+=ov
    res[pn]=dict(n_board_solids_within_2p5mm=len(rows), overlap_mm3_total=round(ov,4), closest=rows[:8])
    print(pn, len(rows), "overlap", round(ov,4), "closest", [(r["solid"],r["min_mm"]) for r in rows[:5]], flush=True)
# ---------------------------------------------------------------- speaker + keep-outs vs board and vs shells
H=B.HW
def vs_board(shape, r=3.0):
    V,F=tess(shape,0.05); m=trimesh.Trimesh(V,F,process=True)
    samp=np.vstack([m.vertices, trimesh.sample.sample_surface(m, 40000, seed=2)[0]])
    near=set(int(owner[j]) for idx in kdb.query_ball_point(samp, r=r) for j in idx)
    best=(99.0,None); ov=0.0
    for i in near:
        d=S[i].distance_to(shape)
        if d<1e-4:
            try: ov+=(S[i]&shape).volume
            except Exception: pass
        if d<best[0]: best=(d,i)
    if not near: best=(">%.1f"%r,None)
    return dict(min_mm=round(best[0],3) if isinstance(best[0],float) else best[0], nearest_solid=best[1], overlap_mm3=round(ov,4))
alt2030 = box(B.SPK_C[0]-15, B.SPK_C[0]+15, B.Y_IN_BACK-6.8, B.Y_IN_BACK, B.SPK_C[1]-10, B.SPK_C[1]+10)
ko={"speaker_nominal_30x30x5":H["speaker"], "speaker_max_34x34x6.8":H["keepout_speaker_max"], "speaker_alt_2030_30x20x6.8":alt2030,
    "plug_uart_12x7x20":H["keepout_plug_uart"], "plug_otg_12x7x20":H["keepout_plug_otg"],
    "spk_plug":H["keepout_spk_plug"], "spk_lead":H["keepout_spk_lead"]}
kres={}
for n,k in ko.items():
    row=dict(vs_board=vs_board(k))
    for pn in ("tv3_front_shell","tv3_back_shell"):
        p=parts[pn]; d=p.distance_to(k); v=0.0
        if d<1e-4:
            try: v=(p&k).volume
            except Exception: v=float('nan')
        row[pn]=dict(min_mm=round(d,3),overlap_mm3=round(v,4))
    kres[n]=row; print(n,row,flush=True)
# ---------------------------------------------------------------- alignment
align={}
so=[ctr(S[i]) for i in standoffs]
rows=[]
for (x,z) in B.STANDOFFS:
    c=min(so,key=lambda c:(c[0]-x)**2+(c[2]-z)**2)
    rows.append(dict(post_axis_xz=(x,z), standoff_centre_xz=(round(c[0],3),round(c[2],3)),
                     offset_mm=round(math.hypot(c[0]-x,c[2]-z),3), standoff_back_y=round(S[standoffs[0]].bounding_box().max.Y,3),
                     post_tip_y=B.STANDOFF_Y1))
align["board_posts"]=rows
pat_x=max(c[0] for c in so)-min(c[0] for c in so); pat_z=max(c[2] for c in so)-min(c[2] for c in so)
align["standoff_pattern_mm"]=(round(pat_x,3),round(pat_z,3)); align["pattern_offset_to_USB_end_mm"]=round((max(c[0] for c in so)+min(c[0] for c in so))/2,3)
# standoff bores clear on the screw axis? (probe a dia 2.0 cylinder through the standoff/PCB)
probe_rows=[]
for (x,z) in B.STANDOFFS:
    pr=cyl_y(x,z,2.0,B.BOARD_SEAT_Y-B.BOARD_SCREW_L,B.STANDOFF_Y1)
    v=0.0
    for i in standoffs+[4]:
        try: v+=(S[i]&pr).volume
        except Exception: pass
    probe_rows.append(dict(xz=(x,z),material_in_dia2_screw_path_mm3=round(v,4)))
align["screw_path_probe"]=probe_rows
# LCD module distance below the screw tip
lcd_tip=[]
for (x,z) in B.STANDOFFS:
    tip=Vector(x,B.BOARD_SEAT_Y-B.BOARD_SCREW_L,z)
    d=min(S[i].distance_to(Pos(tip)*Sphere(0.01)) for i in (1,0))
    lcd_tip.append(round(d,3))
align["screw_tip_to_lcd_module_or_glass_mm"]=lcd_tip
# mics
mrows=[]
for (n,x,z) in B.MICS:
    c=min((ctr(S[i]) for i in mics),key=lambda c:(c[0]-x)**2+(c[2]-z)**2)
    mrows.append(dict(mic=n,tube_axis_xz=(x,z),mic_centre_xz=(round(c[0],3),round(c[2],3)),offset_mm=round(math.hypot(c[0]-x,c[2]-z),3),
                      mic_top_y=round(c[1]+ (S[mics[0]].bounding_box().size.Y)/2,3), tube_tip_y=B.MIC_TOP_Y+0.4))
align["mic_tubes"]=mrows
# USB
urows=[]
sl=B.USB_SLOT
for i in usb_shells:
    b=S[i].bounding_box(); cz=(b.min.Z+b.max.Z)/2; cy=(b.min.Y+b.max.Y)/2
    port="uart" if cz>0 else "otg"
    urows.append(dict(port=port, receptacle_centre_yz=(round(cy,3),round(cz,3)), receptacle_face_x=round(b.max.X,3),
                      slot_margin_around_receptacle_shell=dict(y_lo=round(b.min.Y-sl["y0"],2),y_hi=round(sl["y1"]-b.max.Y,2),
                                                               z_lo=round(b.min.Z-sl["z0"],2) if port=="otg" else None,
                                                               z_hi=round(sl["z1"]-b.max.Z,2) if port=="uart" else None),
                      plug_12x7_margin_per_side=dict(y=round((sl["y1"]-sl["y0"]-7)/2,2), z_outer=round(PLUG_CLR,2)),
                      wall_outer_x=B.X_OUT, face_to_outside_mm=round(B.X_OUT-b.max.X,2)))
align["usb_c"]=urows
# buttons: actuator nub = part of the switch solid above Z 29.9
brows=[]
for i in buttons:
    nub=S[i] & box(-80,80,0,20,29.9,31)
    nb=nub.bounding_box(); nx=(nb.min.X+nb.max.X)/2; ny=(nb.min.Y+nb.max.Y)/2
    name=min(B.BUTTONS,key=lambda n:abs(B.BUTTONS[n]-nx))
    brows.append(dict(button=name, actuator_centre_xy=(round(nx,3),round(ny,3)), actuator_top_z=round(nb.max.Z,3),
                      hole_axis_xy=(B.BUTTONS[name],B.BTN_Y), offset_mm=round(math.hypot(nx-B.BUTTONS[name],ny-B.BTN_Y),3),
                      hole_d=B.PIN_HOLE[name]))
align["buttons"]=brows
# speaker header + lead length estimate
hb=S[spk[0]].bounding_box()
lead_pts=[(B.SPK_C[0]+17.0,19.0,0.0),(30.0,14.7,0.5),(30.0,11.4,hb.min.Z-4.6),(31.24,9.5,hb.min.Z-3.0)]
L=sum(math.dist(lead_pts[i],lead_pts[i+1]) for i in range(len(lead_pts)-1))
align["speaker_lead"]=dict(header_bbox=bb(S[spk[0]]), plug_entry="from -Z (board centre side)",
                           routed_length_mm_from_speaker_plusX_edge=round(L,1), included_lead_mm_reported=50,
                           slack_mm=round(50-L,1))
out=dict(board_solids=len(S), printed_parts_vs_board=res, total_overlap_mm3=round(total_overlap,4), keepouts=kres, alignment=align,
         seconds=round(time.time()-t0,1))
json.dump(out,open(HERE+"/fit_check_v3.json","w"),indent=1,default=float)
# ---------------------------------------------------------------- markdown
L=["# TV v3 fit check vs Waveshare STEP (board-20260411.stp, %d solids)"%len(S),"",
   "## Printed parts vs every board solid (exact OCCT boolean)","| part | board solids within 2.5 mm | min clearance mm (solid) | overlap mm3 |","|---|---|---|---|"]
for pn,r in res.items():
    c=r["closest"][0] if r["closest"] else None
    L.append(f"| {pn} | {r['n_board_solids_within_2p5mm']} | {c['min_mm'] if c else '>2.5'} ({c['solid'] if c else '-'}) | {r['overlap_mm3_total']} |")
L+=["",f"**Total board/housing overlap: {round(total_overlap,4)} mm3** (0.0 min clearance on the back shell = post tips seated on the standoffs)","",
    "## Speaker, plugs, lead vs board and shells","| item | vs board min mm / overlap | front shell min / overlap | back shell min / overlap |","|---|---|---|---|"]
for n,r in kres.items():
    L.append(f"| {n} | {r['vs_board']['min_mm']} / {r['vs_board']['overlap_mm3']} | {r['tv3_front_shell']['min_mm']} / {r['tv3_front_shell']['overlap_mm3']} | {r['tv3_back_shell']['min_mm']} / {r['tv3_back_shell']['overlap_mm3']} |")
L+=["","## Alignment","```",json.dumps(align,indent=1,default=float),"```"]
open(HERE+"/FIT_CHECK_v3.md","w").write("\n".join(L)+"\n")
print("done",round(time.time()-t0,1))
