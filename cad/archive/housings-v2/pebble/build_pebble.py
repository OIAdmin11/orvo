"""Orvo housing v2 - PEBBLE concept. Run: python3 build_pebble.py
Modelled upright in the 'pebble frame'; the bottom is cut on a plane tilted TILT deg so it leans back on its bronze base."""
import sys, os, json
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE+"/../lib")
from orvo_common import *

# ------------------------------------------------------------- parameters (mm)
DZ    = 4.0
TILT  = 8.0                 # lean-back angle
Z_BOT = -40.0               # bottom cut plane height (at Y = Y_C)
Y_C   = 16.0
BASE_H = 12.0
SECTIONS = [  # (y, A, B, n, zc)
    (-2.0, 61.5, 40.5, 5.5, DZ),
    ( 0.6, 64.0, 46.0, 4.2, 3.0),
    ( 4.0, 65.0, 53.0, 3.2, 1.0),
    (10.0, 65.5, 56.0, 2.6, 0.0),
    (19.0, 64.8, 55.5, 2.5, 0.0),
    (28.0, 60.0, 52.0, 2.4, 0.0),
    (35.0, 46.0, 40.0, 2.4, 0.0),
    (39.0, 25.0, 22.0, 2.4, 0.0),
]
PLUG_PORT = "usb"
SEAM_T = 1.2                # bronze seam ring thickness (Y) - sits between the shells
Y_BACK0 = Y_SPLIT + SEAM_T  # back shell starts here

th=math.radians(TILT)
N_BOT=(0.0, math.sin(th), -math.cos(th))   # outward normal of the bottom face (pebble frame)
P_BOT=(0.0, Y_C, Z_BOT)
body = SmoothLoftBody(SECTIONS)
def S(d): return body.solid(d) & halfspace(P_BOT, N_BOT, d)
outer=S(0); inner=S(WALL)

spk = speaker_side(0.0, x_face=50.8, z0=-6.6, y0=7.6)
hw = hardware(DZ, spk, PLUG_PORT)

# ------------------------------------------------------------- front shell
front = (outer & slab_y(-50, Y_SPLIT)) - (inner & slab_y(0.0, Y_SPLIT+1))
front = front + (display_frame(DZ, Y_SPLIT, 2.0) & outer)
front = front - display_pocket(DZ, Y_SPLIT+1)
front = front - rrect_y(WIN_W, WIN_H, WIN_R, -10, 0.5, 0, DZ)
front = front - (S(LIP_IN) & slab_y(Y_SPLIT-RABBET_L, Y_SPLIT+1))

# ------------------------------------------------------------- bronze seam ring (between the shells)
seam = (outer - S(LIP_IN)) & slab_y(Y_SPLIT, Y_BACK0)

# ------------------------------------------------------------- back shell
back = (outer - inner) & slab_y(Y_BACK0, 100)
back = back + ((S(TONGUE_IN[0]) - S(WALL-0.1)) & slab_y(Y_SPLIT-RABBET_L+0.1, Y_BACK0+0.6))
posts, holes, post_info = auto_posts(outer, DZ)
back = back + posts
Y_IN = 40
# speaker cradle (speaker on edge beside the board's BOOT edge, firing +X through the right side)
sz0 = DZ-6.6
cradle = box(42.8,43.8,14.0,Y_IN,sz0,sz0+28.0) + box(43.8,58,14.0,Y_IN,sz0-1.2,sz0-0.2) \
       + box(43.8,46.8,14.0,Y_IN,sz0+30.2,sz0+31.0) + box(44.5,50.3,27.8,Y_IN,sz0+6,sz0+24)
collar = box(51.0,70,8.0,27.4,sz0,sz0+30) - box(50,71,9.5,26.0,sz0+1.5,sz0+28.5)
back = back + ((cradle + collar) & S(0.5))
for bz in (BOOT_BZ, RST_BZ):
    back = back + (cyl_x(PCB_Y1+1.8, DZ+28.0-bz, 4.0, 45.5, 75) & S(0.5))
tube, tube_hole = mic_tube(DZ, 60)
back = back + (tube & S(0.5))
cuts=[holes, tube_hole]
g=None
for y in np.arange(10.5, 25.5, 3.4):
    for z in np.arange(sz0+3.5, sz0+27.0, 3.4):
        c=cyl_x(y, z, 2.0, 49.0, 80); g=c if g is None else g+c
cuts.append(g)
for bz in (BOOT_BZ, RST_BZ):
    cuts.append(cyl_x(PCB_Y1+1.8, DZ+28.0-bz, 1.6, 44.0, 80))
# USB-C plug opening through the (tilted) bottom, into the base pocket
px,_ = bxz(USBC_BX[PLUG_PORT], 56)
pyc = PCB_Y1+1.6
cuts.append(box(px-PLUG["w"]/2-0.6, px+PLUG["w"]/2+0.6, pyc-PLUG["t"]/2-0.6, pyc+PLUG["t"]/2+0.6, -80, -30))
# base pins (perpendicular to the bottom face)
pin_pts=[(-30.0,), (34.0,)]
base_pins=[]
for (x,) in pin_pts:
    p=np.array([x, Y_C, Z_BOT])
    c,b,sp=seat_socket(p, N_BOT, None, depth=0.0, boss_d=7.0, boss_l=3.5, hole_l=4.5)
    back = back + (b & S(0.3)); cuts.append(c)
    base_pins.append(along(N_BOT, sp, Pos(0,0,-PEG_L+0.2)*pin_part()))
for _c in cuts: back = back - _c

# ------------------------------------------------------------- bronze base (continues the pebble curve below the tilted cut)
base = (body.solid(0) - halfspace(P_BOT, N_BOT, 0)) & halfspace(np.array(P_BOT)+np.array(N_BOT)*BASE_H, N_BOT, 0)
pk = box(px-PLUG["w"]/2-0.8, px+PLUG["w"]/2+0.8, pyc-PLUG["t"]/2-0.8, pyc+PLUG["t"]/2+0.8, -48.0, -30)
chan = box(px-5.5, px+5.5, pyc-2, 120, -48.0, -30)
base = base - pk - chan
for (x,) in pin_pts:
    p=np.array([x, Y_C, Z_BOT])
    base = base - along(N_BOT, p, Pos(0,0,-1)*Cylinder(PEG_HOLE/2, PEG_L+1.2, align=(Align.CENTER,Align.CENTER,Align.MIN)))
# felt-pad recesses are optional; bottom stays flat

white={"pebble_front_shell":front, "pebble_back_shell":back}
bronze={"pebble_seam_ring":seam, "pebble_base":base}
for i,p in enumerate(base_pins): bronze[f"pebble_pin_{i+1}"]=p

base_print = Rot(180,0,0)*Rot(-TILT,0,0)*base
meta=[dict(name="pebble_front_shell",shape=front,color="white",orient="front_down",supports="none"),
      dict(name="pebble_back_shell",shape=back,color="white",orient="front_down",supports="tree supports (build plate + model): inside the dome roof and under the 4 post tips; outer surface needs none"),
      dict(name="pebble_seam_ring",shape=seam,color="bronze",orient="front_down",supports="none (1.2 mm flat ring; print slow, use brim)"),
      dict(name="pebble_base",shape=base,print_shape=base_print,color="bronze",orient="tilted top face down",supports="none"),
      dict(name="pebble_pin",shape=pin_part(),print_shape=pin_part(),color="bronze",qty=len(base_pins),orient="upright",supports="none")]

if __name__=="__main__":
    screen = rrect_y(WIN_W, WIN_H, WIN_R, -0.3, 0.0, 0, DZ)
    explode={"pebble_front_shell":(0,-40,0),"_hardware":(0,-14,0),"pebble_seam_ring":(0,-6,0),"pebble_back_shell":(0,25,0),
             "pebble_base":(0,8,-25),"pebble_pin_1":(0,8,-12),"pebble_pin_2":(0,8,-12)}
    sections=[('X',-35.0,"Pebble section X=-35: RJ45 / USB-A column"),('X',15.2,"Pebble section X=+15.2: USB-C plug into the base pocket"),
              ('Z',DZ-10.0,"Pebble section Z=-6 (top-down): speaker right, RJ45 left")]
    _,_,bb=tight_bb(outer)
    # display the assembled pebble leaning back on its base (world frame)
    rep=finalize(HERE,"pebble",white,bronze,meta,hw,screen,explode,sections,
                 overall_extra=dict(body_W=round(float(bb[0]),1),body_H=round(float(bb[2]),1),body_D=round(float(bb[1]),1),
                                    note="body measured upright in the pebble frame; it leans back %g deg on the base"%TILT),
                 notes=dict(clamp_screws=post_info, plug_port=PLUG_PORT, tilt_deg=TILT), view=(32,14))
    W=Rot(-TILT,0,0)
    asm=[(W*v,'white') for v in white.values()]+[(W*v,'bronze') for v in bronze.values()]+[(W*screen,'screen')]
    render(asm, HERE+"/renders/pebble_assembled_tilted_side.png", view=(80,5), title="Orvo pebble - side view, leaning back on the base")
    allp=[W*v for v in list(white.values())+list(bronze.values())]
    mns=[];mxs=[]
    for sh in allp:
        a,b,_=tight_bb(sh); mns.append(a); mxs.append(b)
    sz=np.max(mxs,0)-np.min(mns,0)
    rep["overall_mm"].update(world_W=round(float(sz[0]),1),world_H=round(float(sz[2]),1),world_D=round(float(sz[1]),1))
    json.dump(rep, open(HERE+"/fit_report.json","w"), indent=1, default=float)
    print(json.dumps(rep["overall_mm"]))
    print(open(HERE+"/FIT_REPORT.md").read())
