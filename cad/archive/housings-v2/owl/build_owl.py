"""Orvo housing v2 - OWL concept. Run: python3 build_owl.py"""
import sys, os, json
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE+"/../lib")
from orvo_common import *

# ------------------------------------------------------------- parameters (mm)
DZ     = 4.0          # display centre above body centre
N      = 2.6          # superellipse exponent of the egg (2 = ellipse)
A0, B0 = 67.0, 62.0   # max half-width / half-height of the egg
Z_BOT  = -54.0        # flat standing face
SECTIONS = [  # (y, A, B, n, zc)  front = flat squircle face around the screen, then the egg
    (-2.0, 62.0, 41.0, 6.0, DZ),
    ( 0.6, 64.6, 47.0, 4.4, DZ*0.75),
    ( 3.6, 66.4, 56.0, 3.2, DZ*0.3),
    ( 9.0, A0+0.0, B0+0.0, N, 0.0),
    (17.0, A0-2.0, B0-1.8, N, 0.0),
    (26.0, A0-8.0, B0-7.0, N, 0.0),
    (33.0, A0-21.0,B0-18.0,N, 0.0),
    (36.5, A0-38.0,B0-33.0,N, 0.0),
]
PLUG_PORT = "uart"    # right-hand USB-C; the belly holds the 90-degree plug, cable exits the back-bottom notch
SPK_ZC    = -40.5     # belly speaker, firing forward through the belly
SPK_Y0    = 7.0       # behind the split plane, held by the back-shell cradle
TUFT_X, TUFT_Y, TUFT_TILT, TUFT_D, TUFT_H = 44.0, 15.0, 22.0, 17.0, 22.0
WING_Z, WING_Y, WING_L, WING_W, WING_T, WING_TILT = -12.0, 21.0, 50.0, 22.0, 5.0, 14.0
FOOT_X = 24.0
SCREW_L = {(-1,-1):25, (-1,1):20, (1,-1):20, (1,1):20}   # per clamp post (sx, sz): picked so heads seat in the back

body = SmoothLoftBody(SECTIONS)
def S(d):   # body shrunk by d with the flat bottom
    return body.solid(d) & box(-300,300,-300,300,Z_BOT+d,300)
outer = S(0); inner = S(WALL)

spk = speaker_front(0.0, SPK_ZC-DZ, SPK_Y0)   # hardware() adds DZ
hw = hardware(DZ, spk, PLUG_PORT)

# ------------------------------------------------------------- front shell
front = (outer & slab_y(-50, Y_SPLIT)) - (inner & slab_y(0.0, Y_SPLIT+1))
front = front + (display_frame(DZ, Y_SPLIT, 2.0) & outer)
spk_frame = box(-SPK_L/2-CLR-1.2, SPK_L/2+CLR+1.2, -20, Y_SPLIT, SPK_ZC-SPK_W/2-CLR-1.2, SPK_ZC+SPK_W/2+CLR+1.2) \
          - box(-SPK_L/2-CLR, SPK_L/2+CLR, -1, Y_SPLIT+1, SPK_ZC-SPK_W/2-CLR, SPK_ZC+SPK_W/2+CLR)
front = front + (spk_frame & S(0.5) & slab_y(-5, Y_SPLIT-0.0))
front = front - display_pocket(DZ, Y_SPLIT+1)
win = rrect_y(WIN_W, WIN_H, WIN_R, -10, 0.5, 0, DZ)
front = front - win
front = front - (S(LIP_IN) & slab_y(Y_SPLIT-RABBET_L, Y_SPLIT+1))
# speaker grille (forward-firing through the belly)
for x in np.arange(-11.9, 12.0, 3.4):
    for z in np.arange(SPK_ZC-6.8, SPK_ZC+6.9, 3.4):
        front = front - cyl_y(x, z, 2.0, -15, 2.0)
# feet sockets (pins go into the front face)
feet_pins=[]
for sx in (-1,1):
    c,b,_ = seat_socket((sx*FOOT_X, -2.0, Z_BOT+4.5), (0,-1,0), None, depth=0.0, boss_d=7.0, boss_l=3.0, hole_l=4.5)
    front = front + (b & S(0.3)) - c
    feet_pins.append(Pos(sx*FOOT_X, -2.0+4.3, Z_BOT+4.5)*Rot(90,0,0)*pin_part())

# ------------------------------------------------------------- back shell
back = (outer - inner) & slab_y(Y_SPLIT, 100)
back = back + ((S(TONGUE_IN[0]) - S(WALL-0.1)) & slab_y(Y_SPLIT-RABBET_L+0.1, Y_SPLIT+0.6))   # 0.9 mm tongue, overlaps wall (no coincident faces)
post_info=[]; posts=None; holes=None
for (sx,sz),L in SCREW_L.items():
    x=sx*CORNER_HOLES[0]/2; z=DZ+sz*CORNER_HOLES[1]/2
    yb=surface_hit(outer,(x,-100,z),(0,1,0))[1]
    seat=DISP_T+CORNER_SO_L-3.0+L
    p=cyl_y(x,z,5.6,DISP_T+CORNER_SO_L,seat-1.0)+cyl_y(x,z,8.4,seat-1.0,max(yb,seat)+0.01)
    h=cyl_y(x,z,M25_CLR,DISP_T+CORNER_SO_L-1,seat+1)+cyl_y(x,z,M25_HEAD,seat,max(yb,seat)+8)
    posts=p if posts is None else posts+p; holes=h if holes is None else holes+h
    post_info.append(dict(x=x,z=z,screw=f"M2.5x{L}",outer_surface_y=round(yb,2),head_seat_y=round(seat,2),
                          head_recess=round(yb-seat,2)))
back = back + posts   # pads may stand proud where the dome is thin
tube, tube_hole = mic_tube(DZ, 45)
back = back + (tube & S(0.5))
# speaker back stop
_cr = box(-SPK_L/2-CLR-1.4, SPK_L/2+CLR+1.4, Y_SPLIT+0.3, SPK_Y0+SPK_T+CLR+1.4, SPK_ZC-SPK_W/2-CLR-1.4, SPK_ZC+SPK_W/2+CLR+1.4) \
    - box(-SPK_L/2-CLR, SPK_L/2+CLR, Y_SPLIT, SPK_Y0+SPK_T+CLR, SPK_ZC-SPK_W/2-CLR, SPK_ZC+SPK_W/2+CLR) \
    - box(-8, 8, 0, 40, SPK_ZC-SPK_W/2-CLR-3, SPK_ZC-SPK_W/2+4)   # slot for the speaker lead
back = back + (_cr & S(0.5))
cuts = [holes, tube_hole]
# cable notch at back-bottom for the 90-degree USB-C plug's cable
px,_ = bxz(USBC_BX[PLUG_PORT], 56)
cuts += [box(px-PLUG["w"]/2-0.8, px+PLUG["w"]/2+0.8, PCB_Y1+1.6-PLUG["t"]/2-0.8, 80, Z_BOT-5, DZ-PCB_H/2-0.8-PLUG["h"]+9)]

# tufts (bronze cones on flat seats, pinned)
tufts=[]; tuft_pins=[]
for sx in (-1,1):
    a=(sx*math.sin(math.radians(TUFT_TILT)),0,math.cos(math.radians(TUFT_TILT)))
    p=surface_hit(outer,(sx*TUFT_X+a[0]*0,TUFT_Y,200),(0,0,-1),'min')
    p=surface_hit(outer,tuple(np.array(p)+np.array(a)*30),tuple(-np.array(a)),'min')
    c,b,sp = seat_socket(p, a, None, depth=0.3, boss_d=7.0, boss_l=4.0, hole_l=5.0)   # base sits tangent (0.3 mm sunk) - glue + pin
    back = back + (b & S(0.3)); cuts += [c]
    t = Cone(TUFT_D/2, 1.2, TUFT_H, align=(Align.CENTER,Align.CENTER,Align.MIN))
    t = t + Pos(0,0,TUFT_H)*Sphere(1.2)
    # spiral ridges like the concept (grooves)
    for k in range(4):
        zz=3+k*4.2; rr=TUFT_D/2*(1-zz/TUFT_H)
        t = t - Pos(0,0,zz)*Torus(rr+0.35,0.55)
    t = t - Pos(0,0,-0.01)*Cylinder(PEG_HOLE/2,PEG_L+0.2,align=(Align.CENTER,Align.CENTER,Align.MIN))
    _L=Pos(*sp)*axis_rot(a); _tc=(_L*t)-outer; tufts.append(_tc); tuft_local=_L.inverse()*_tc   # base conforms to the body
    tuft_pins.append(along(a, sp, Pos(0,0,-PEG_L)*pin_part()))

# wings (bronze leaf on a flat seat, 2 pins each)
def wing_shape():
    pts=[(0,WING_W*0.5),(WING_L*0.25,WING_W*0.62),(WING_L*0.6,WING_W*0.45),(WING_L,0),(WING_L*0.6,-WING_W*0.38),(WING_L*0.2,-WING_W*0.5),(0,-WING_W*0.46),(-3,0)]
    sk=make_face(Wire([Spline(*[(u,v,0) for u,v in pts],periodic=True)]))
    w=extrude(sk,WING_T)
    try: w=fillet(w.edges().filter_by_position(Axis.Z,WING_T-0.01,WING_T+0.01),1.8)
    except Exception: pass
    for k,(u0,r) in enumerate([(12,30),(22,30),(32,28)]):   # feather grooves
        w=w-Pos(u0-r,0,WING_T+r-0.9)*Rot(90,0,0)*Torus(r,0.8) if False else w-Pos(u0-r,0,WING_T)*(Cylinder(r+0.6,1.4)-Cylinder(r-0.6,1.6))
    w=w-Pos(10,0,-0.01)*Cylinder(PEG_HOLE/2,PEG_L+0.2,align=(Align.CENTER,Align.CENTER,Align.MIN))
    w=w-Pos(28,0,-0.01)*Cylinder(PEG_HOLE/2,PEG_L+0.2,align=(Align.CENTER,Align.CENTER,Align.MIN))
    return w
wings=[]; wing_pins=[]
for sx in (-1,1):
    a=(sx*math.cos(math.radians(WING_TILT)),0,-math.sin(math.radians(WING_TILT)))   # normal tilted downward a bit
    p0=surface_hit(outer,(sx*200,WING_Y,WING_Z),(-sx,0,0),'min')
    # wing local frame: +Z -> a, local +X (length) points down-back
    down=np.array([0,0.0,-1.0]); down=down-np.dot(down,a)*np.array(a); down/=np.linalg.norm(down)
    c,b,sp = seat_socket(p0, a, None, depth=0.0, pin_offsets=((-6,0),(12,0)), perp=down, boss_d=7.0, boss_l=4.0)   # flat back tangent to the body
    # flat seat region: cut the body beyond the seat plane, within the wing footprint
    side=np.cross(a,down)
    T=np.eye(4); T[:3,0]=down; T[:3,1]=side; T[:3,2]=a; T[:3,3]=sp-down*16
    from OCP.gp import gp_Trsf
    tr=gp_Trsf(); tr.SetValues(*T[0,:4],*T[1,:4],*T[2,:4]); loc=Location(tr)
    ws=(loc*wing_shape())-outer; wing_local=loc.inverse()*ws   # back face conforms where it meets the body
    seatcut=loc*extrude(make_face(Wire([Spline(*[(u,v,0) for u,v in [(0,WING_W*0.5),(WING_L*0.25,WING_W*0.62),(WING_L*0.6,WING_W*0.45),(WING_L,0),(WING_L*0.6,-WING_W*0.38),(WING_L*0.2,-WING_W*0.5),(0,-WING_W*0.46),(-3,0)]],periodic=True)])),30)
    back = back + (b & S(0.3)); cuts += [c]
    wings.append(ws)
    for u in (10,28):
        wing_pins.append(loc*Pos(u,0,-PEG_L)*pin_part())
for _c in cuts:
    _v=back.volume; back = back - _c
    print('cut dv', round(_v-back.volume,1))

# feet (bronze 3-toe feet glued + pinned to the front face, toes on the table)
def foot(sx):
    f=box(-7,7,-8,0,0,7)
    for ang in (-28,0,28):
        toe=Rot(0,0,ang)*(Pos(0,-6,4)*Rot(90,0,0)*Cylinder(4.0,13,align=(Align.CENTER,Align.CENTER,Align.MIN)) + Pos(0,-19,4)*Sphere(4.0))
        f=f+toe
    f=f & box(-30,30,-40,0.0,0,30)
    f=f - Pos(0,0.01,4.5)*Rot(90,0,0)*Cylinder(PEG_HOLE/2,PEG_L+0.2,align=(Align.CENTER,Align.CENTER,Align.MAX))
    return Pos(sx*FOOT_X,-2.0,Z_BOT)*f
feet=[foot(-1),foot(1)]

white={"owl_front_shell":front,"owl_back_shell":back}
bronze={"owl_tuft_L":tufts[0],"owl_tuft_R":tufts[1],"owl_wing_L":wings[0],"owl_wing_R":wings[1],"owl_foot_L":feet[0],"owl_foot_R":feet[1]}
pins={f"owl_pin_{i+1}":p for i,p in enumerate(tuft_pins+wing_pins+feet_pins)}
bronze.update(pins)
meta=[dict(name="owl_front_shell",shape=front,color="white",orient="front_down",supports="none"),
      dict(name="owl_back_shell",shape=back,color="white",orient="front_down",supports="tree supports, 'on build plate + model': under the 4 post tips and the flat back roof (inside only; outer dome is self-supporting)"),
      dict(name="owl_tuft_L",shape=tufts[0],color="bronze",orient=tuple([0,0,0]),supports="none"),
      dict(name="owl_tuft_R",shape=tufts[1],color="bronze",orient=tuple([0,0,0]),supports="none"),
      dict(name="owl_wing_L",shape=wings[0],color="bronze",orient=(0,0,0),supports="none (flat back on bed)"),
      dict(name="owl_wing_R",shape=wings[1],color="bronze",orient=(0,0,0),supports="none (flat back on bed)"),
      dict(name="owl_foot_L",shape=feet[0],color="bronze",orient="bottom_down",supports="none"),
      dict(name="owl_foot_R",shape=feet[1],color="bronze",orient="bottom_down",supports="none")]
TUFT_LOCAL = None
for m in meta:
    if m["name"].startswith("owl_tuft"): m["print_shape"]=tuft_local; m["orient"]="seat face down (pin socket down)"
    if m["name"].startswith("owl_wing"): m["print_shape"]=wing_local; m["orient"]="flat back down"
meta.append(dict(name="owl_pin",shape=pin_part(),print_shape=pin_part(),color="bronze",qty=len(pins),orient="upright",supports="none (3 x 7.6 mm pin)"))

if __name__=="__main__":
    screen = rrect_y(WIN_W, WIN_H, WIN_R, -0.3, 0.0, 0, DZ)
    explode={"owl_front_shell":(0,-40,0),"_hardware":(0,-14,0),"owl_back_shell":(0,25,0),
             "owl_tuft_L":(-12,25,20),"owl_tuft_R":(12,25,20),"owl_wing_L":(-25,25,0),"owl_wing_R":(25,25,0),
             "owl_foot_L":(0,-55,-10),"owl_foot_R":(0,-55,-10)}
    for k in pins: explode[k]=(0,10,0)
    sections=[('X',-35.0,"Owl section X=-35: RJ45 / USB-A column"),('X',0.0,"Owl section X=0: display, board, belly speaker"),
              ('X',32.4,"Owl section X=+32.4: USB-C plug + cable notch"),('Z',DZ-10.0,"Owl section Z=-6 (top-down)")]
    _,_,bb=tight_bb(outer)
    rep=finalize(HERE,"owl",white,bronze,meta,hw,screen,explode,sections,
                 overall_extra=dict(body_W=round(float(bb[0]),1),body_H=round(float(bb[2]),1),body_D=round(float(bb[1]),1)),
                 notes=dict(clamp_screws=post_info, plug_port=PLUG_PORT), view=(30,16))
    print(open(HERE+"/FIT_REPORT.md").read())
