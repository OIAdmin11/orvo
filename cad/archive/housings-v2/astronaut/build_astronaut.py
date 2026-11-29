"""Orvo housing v2 - ASTRONAUT concept. Run: python3 build_astronaut.py
Round helmet head (display + P4 board inside, clamped exactly like pebble/owl), bronze ear lights,
bronze collar ring, short hollow white torso holding the speaker (fires forward through the bronze chest plate),
stubby arms (integral with the torso) with bronze half-cuffs."""
import sys, os, json
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE+"/../lib")
from orvo_common import *

# ------------------------------------------------------------- parameters (mm)
DZ    = 4.0
Z_BOT = -40.0                 # flat helmet bottom (sits on the collar)
SECTIONS = [  # (y, A, B, n, zc)  flat squircle visor face -> round helmet dome
    (-2.0, 61.5, 40.5, 5.5, DZ),
    ( 0.6, 64.0, 46.0, 4.2, 3.0),
    ( 4.0, 65.0, 53.0, 3.2, 1.5),
    (10.0, 65.5, 57.0, 2.4, 1.0),
    (19.0, 64.5, 56.5, 2.25, 0.5),
    (28.0, 59.5, 52.5, 2.2, 0.0),
    (35.0, 46.0, 41.0, 2.2, 0.0),
    (39.0, 25.0, 22.0, 2.2, 0.0),
]
PLUG_PORT = "usb"
# collar + torso (plan-view superellipses centred at Y_C)
Y_C     = 17.0
COL_T   = 7.0;  COL_Z1 = Z_BOT; COL_Z0 = Z_BOT-COL_T          # -40 .. -47
COL_A, COL_B, COL_N = 50.0, 25.0, 2.6
HOLE_A, HOLE_B, HOLE_YC = 25.0, 11.0, 16.0                      # cable / plug pass-through
T_TOP = COL_Z0; T_H = 44.0; T_BOT = T_TOP-T_H                   # torso -47 .. -91
TA0, TB0, TA1, TB1, TN = 35.0, 20.0, 38.5, 21.5, 3.0           # torso half sizes at top / bottom
FLOOR = 2.0
SPK_ZC = -69.0                                                   # speaker centre (fires -Y through the chest)
ARM_X, ARM_R, HAND_R = 41.0, 7.2, 7.0
SH_Z, WR_Z1, WR_Z0, HAND_Z = -55.0, -73.0, -78.0, -82.5          # shoulder centre, wrist band, hand sphere centre
CUFF_GROOVE_R = 6.0
EAR_Y, EAR_Z, EAR_D, EAR_T = 21.0, 10.0, 26.0, 6.0
HEAD_PIN_X, TORSO_PIN_X = 40.0, 29.5

def tprof(z):
    t=min(max((T_TOP-z)/T_H,0),1); return TA0+(TA1-TA0)*t, TB0+(TB1-TB0)*t

def se_face_z(A,B,n,z,yc,N=72):
    pts=[]
    for i in range(N):
        t=2*math.pi*i/N; c,s=math.cos(t),math.sin(t)
        pts.append((A*math.copysign(abs(c)**(2/n),c), yc+B*math.copysign(abs(s)**(2/n),s), z))
    return Face(Wire([Spline(*pts,periodic=True)]))

# ------------------------------------------------------------- helmet
body = SmoothLoftBody(SECTIONS)
def S(d): return body.solid(d) & box(-300,300,-300,300,Z_BOT+d,300)
outer=S(0); inner=S(WALL)

spk = speaker_front(0.0, SPK_ZC-DZ, 0.0)          # placeholder, real y set below
def torso_solid(d=0.0, z0=None, z1=None, round_bottom=True):
    z0=T_BOT if z0 is None else z0; z1=T_TOP if z1 is None else z1
    st=[(z0,2.0),(z0+1.2,0.6),(z0+3.0,0.0),(z0+(z1-z0)*0.5,0.0),(z1,0.0)] if round_bottom else [(z0,0),(z0+(z1-z0)*0.5,0),(z1,0)]
    return loft([se_face_z(tprof(z)[0]-d-e, tprof(z)[1]-d-e, TN, z, Y_C) for z,e in st], ruled=True)
t_outer = torso_solid(0)
t_inner = torso_solid(WALL, T_BOT+FLOOR, T_TOP+1.0, round_bottom=False)
SPK_Y0 = Y_C - tprof(SPK_ZC+SPK_W/2)[1] + WALL + 0.8
spk = speaker_front(0.0, SPK_ZC-DZ, SPK_Y0)      # hardware() adds DZ
hw = hardware(DZ, spk, PLUG_PORT)

# ------------------------------------------------------------- front shell (visor)
front = (outer & slab_y(-50, Y_SPLIT)) - (inner & slab_y(0.0, Y_SPLIT+1))
front = front + (display_frame(DZ, Y_SPLIT, 2.0) & outer)
front = front - display_pocket(DZ, Y_SPLIT+1)
front = front - rrect_y(WIN_W, WIN_H, WIN_R, -10, 0.5, 0, DZ)
front = front - (S(LIP_IN) & slab_y(Y_SPLIT-RABBET_L, Y_SPLIT+1))

# ------------------------------------------------------------- back shell (helmet dome)
back = (outer - inner) & slab_y(Y_SPLIT, 100)
back = back + ((S(TONGUE_IN[0]) - S(WALL-0.1)) & slab_y(Y_SPLIT-RABBET_L+0.1, Y_SPLIT+0.6))
posts, holes, post_info = auto_posts(outer, DZ)
back = back + posts
tube, tube_hole = mic_tube(DZ, 60)
back = back + (tube & S(0.5))
cuts=[holes, tube_hole]
# BOOT / RST paperclip tubes through the right side (below the right ear)
for bz in (BOOT_BZ, RST_BZ):
    back = back + (cyl_x(PCB_Y1+1.8, DZ+28.0-bz, 4.0, 45.5, 75) & S(0.5))
    cuts.append(cyl_x(PCB_Y1+1.8, DZ+28.0-bz, 1.6, 44.0, 80))
# USB-C plug opening + speaker-lead hole through the flat helmet bottom (into the collar)
px,_ = bxz(USBC_BX[PLUG_PORT], 56); pyc = PCB_Y1+1.6
cuts.append(box(px-PLUG["w"]/2-0.6, px+PLUG["w"]/2+0.6, pyc-PLUG["t"]/2-0.6, pyc+PLUG["t"]/2+0.6, -80, -30))
cuts.append(cyl_z(-10.0, 22.0, 7.0, -60, -33))
# helmet -> collar pins (vertical, into bosses on the helmet floor)
head_pins=[]
for sx in (-1,1):
    c,b,sp = seat_socket((sx*HEAD_PIN_X, Y_C, Z_BOT), (0,0,-1), None, depth=0.0, boss_d=7.0, boss_l=3.5, hole_l=4.5)
    back = back + (b & S(0.3)); cuts.append(c)
    head_pins.append(Pos(sx*HEAD_PIN_X, Y_C, Z_BOT-PEG_L+0.2)*pin_part())

# ears (bronze discs on the helmet sides, normal to the surface, 2 pins each)
def surf_normal(y,z):
    P=lambda yy,zz: surface_hit(outer,(200,yy,zz),(-1,0,0),'min')
    p=P(y,z); ty=P(y+1.5,z)-P(y-1.5,z); tz=P(y,z+1.5)-P(y,z-1.5)
    n=np.cross(ty,tz); n/=np.linalg.norm(n)
    if n[0]<0: n=-n
    return p,n
p_e,n_e = surf_normal(EAR_Y, EAR_Z)
def ear_local():
    e = Cylinder(EAR_D/2, EAR_T+8, align=(Align.CENTER,Align.CENTER,Align.MIN)).moved(Pos(0,0,-8))
    try: e = fillet(e.edges().filter_by_position(Axis.Z,EAR_T-0.01,EAR_T+0.01),1.5)
    except Exception: pass
    e = e - Pos(0,0,EAR_T-0.8)*(Cylinder(10.7,2)-Cylinder(9.5,2.2))      # engraved ring
    e = e - Pos(0,0,EAR_T-1.0)*Cylinder(4.5,2,align=(Align.CENTER,Align.CENTER,Align.MIN))  # 'light' lens recess
    for u in (-7,7):
        e = e - Pos(0,u,-0.01)*Cylinder(PEG_HOLE/2,PEG_L+0.2,align=(Align.CENTER,Align.CENTER,Align.MIN))
    return e
ears=[]; ear_pins=[]; ear_prints=[]
for sx in (1,-1):
    p=np.array([sx*p_e[0],p_e[1],p_e[2]]); a=np.array([sx*n_e[0],n_e[1],n_e[2]])
    up=np.array([0,0,1.0]); up=up-np.dot(up,a)*a; up/=np.linalg.norm(up)
    c,b,sp = seat_socket(p, a, None, depth=0.3, pin_offsets=((-7,0),(7,0)), perp=up, boss_d=7.0, boss_l=4.0, hole_l=5.0)
    back = back + (b & S(0.3)); cuts.append(c)
    side=np.cross(up,a)   # local X (right-handed: side x up = a)
    T=np.eye(4); T[:3,0]=side; T[:3,1]=up; T[:3,2]=a; T[:3,3]=sp
    from OCP.gp import gp_Trsf
    tr=gp_Trsf(); tr.SetValues(*T[0,:4],*T[1,:4],*T[2,:4]); loc=Location(tr)
    e=(loc*ear_local())-outer
    ears.append(e); ear_prints.append(Rot(180,0,0)*(loc.inverse()*e))   # flat outer face down
    for u in (-7,7): ear_pins.append(loc*Pos(0,u,-PEG_L)*pin_part())
for _c in cuts: back = back - _c

# ------------------------------------------------------------- bronze collar ring
def collar_solid(A,B,n,yc,z0,z1,e):
    st=[(z0,1.2),(z0+1.2,0.2),(z0+2.5,0),(z1-2.0,0),(z1-0.8,0.5),(z1,1.6)]
    return loft([se_face_z(A-k*e,B-k*e,n,z,yc) for z,k in st], ruled=True)
collar = collar_solid(COL_A,COL_B,COL_N,Y_C,COL_Z0,COL_Z1,1.0)
collar = collar - Pos(0,0,COL_Z0-1)*extrude(se_face_z(HOLE_A,HOLE_B,3.0,0,HOLE_YC), COL_T+2)
for sx in (-1,1):   # blind sockets: helmet pins from the top, torso pins from below
    collar = collar - cyl_z(sx*HEAD_PIN_X, Y_C, PEG_HOLE, COL_Z1-PEG_L-0.4, COL_Z1+1)
    collar = collar - cyl_z(sx*TORSO_PIN_X, Y_C, PEG_HOLE, COL_Z0-1, COL_Z0+PEG_L+0.4)

# ------------------------------------------------------------- torso (open-top cup, prints bottom-down without supports)
torso = t_outer - t_inner
# waist groove near the bottom (like the concept's base band)
torso = torso - ((t_outer - torso_solid(0.8)) & box(-200,200,-200,200,T_BOT+6.0,T_BOT+7.2))
# arms (integral, vertical, hugging the flared torso) with a cuff groove on the outer half
arms=[]
for sx in (-1,1):
    x=sx*ARM_X
    a = Pos(x,Y_C,SH_Z)*Sphere(ARM_R) + cyl_z(x,Y_C,2*ARM_R,WR_Z0,SH_Z) + cyl_z(x,Y_C,2*HAND_R,HAND_Z,WR_Z0+0.01) + Pos(x,Y_C,HAND_Z)*Sphere(HAND_R)
    g = (cyl_z(x,Y_C,2*ARM_R+2,WR_Z0,WR_Z1) - cyl_z(x,Y_C,2*CUFF_GROOVE_R,WR_Z0-1,WR_Z1+1)) & box(x-sx*1.0 if sx>0 else x-30, x+30 if sx>0 else x+1.0, -200,200,-200,200)
    a = a - g
    arms.append(a)
    torso = torso + a
torso = torso - (t_inner & box(-200,200,-200,200,T_BOT+FLOOR,T_TOP+2))   # keep the cup interior clear of arm roots
# collar-pin columns (floor to rim)
torso_pins=[]
for sx in (-1,1):
    torso = torso + (cyl_z(sx*TORSO_PIN_X, Y_C, 7.0, T_BOT+0.5, T_TOP) & torso_solid(0.3))
    torso = torso - cyl_z(sx*TORSO_PIN_X, Y_C, PEG_HOLE, T_TOP-5.0, T_TOP+1)
    torso_pins.append(Pos(sx*TORSO_PIN_X, Y_C, T_TOP-4.6)*pin_part())
# speaker slot behind the front wall: drop-in from the open top, rests on a solid block
sw=SPK_L/2+CLR; rib=1.6
frame = box(-sw-rib, sw+rib, Y_C-30, SPK_Y0+SPK_T+CLR+rib, T_BOT+FLOOR-0.5, T_TOP)
frame = frame - box(-sw, sw, SPK_Y0-0.6, SPK_Y0+SPK_T+CLR, SPK_ZC-SPK_W/2-CLR, T_TOP+1)
frame = frame - box(-10, 10, SPK_Y0+SPK_T, SPK_Y0+SPK_T+CLR+rib+1, SPK_ZC-SPK_W/2+3, T_TOP+1)   # back window (lead exit)
frame = frame - box(-sw+1.5, sw-1.5, Y_C-40, SPK_Y0, SPK_ZC-SPK_W/2+1.0, SPK_ZC+SPK_W/2-1.0)  # acoustic opening to the wall
torso = torso + (frame & torso_solid(0.5))
# grille in the front wall
yF = Y_C - TB1 - 5
for x in np.arange(-11.9, 12.0, 3.4):
    for z in np.arange(SPK_ZC-6.8, SPK_ZC+6.9, 3.4):
        torso = torso - cyl_y(x, z, 2.0, yF-10, SPK_Y0-0.3)
# USB cable exit notch at the back-bottom
torso = torso - box(-8.0, 8.0, Y_C+10, Y_C+40, T_BOT-1, T_BOT+12.0)
# chest plate (bronze trapezoid with grille slots, conforms to the torso front, 2 pins)
PL_ZC = SPK_ZC+1.0; PL_H=32.0; PL_TW, PL_BW = 48.0, 36.0; PL_T = 4.0
y_face = Y_C - tprof(PL_ZC-PL_H/2)[1] - PL_T
tr_pts=[(-PL_BW/2,PL_ZC-PL_H/2),(PL_BW/2,PL_ZC-PL_H/2),(PL_TW/2,PL_ZC+PL_H/2),(-PL_TW/2,PL_ZC+PL_H/2)]
plate_face = Face(Polyline(*[(u,y_face,v) for u,v in tr_pts], close=True))
plate = extrude(plate_face, amount=-(PL_T+8), dir=(0,1,0)) if False else extrude(plate_face, PL_T+8, dir=(0,1,0))
try: plate = fillet(plate.edges().filter_by(Axis.Y), 3.0)
except Exception as ex: print("plate fillet", ex)
try: plate = fillet(plate.edges().filter_by_position(Axis.Y,y_face-0.01,y_face+0.01), 1.0)
except Exception as ex: print("plate edge fillet", ex)
plate = plate - t_outer
for z in np.arange(SPK_ZC-6.8, SPK_ZC+6.9, 3.4):
    plate = plate - box(-12.5,12.5,y_face-5,y_face+30,z-0.9,z+0.9)
plate_pins=[]
for sx in (-1,1):
    x=sx*19.5; z=PL_ZC+PL_H/2-5.0
    p=surface_hit(t_outer,(x,-200,z),(0,1,0),'min')
    c,b,sp = seat_socket(p,(0,-1,0),None,depth=0.0,boss_d=7.0,boss_l=3.5,hole_l=4.6)
    torso = torso + (b & torso_solid(0.3)) - c
    plate = plate - along((0,-1,0), sp, Pos(0,0,-0.01)*Cylinder(PEG_HOLE/2,PEG_L+0.2,align=(Align.CENTER,Align.CENTER,Align.MIN)))
    plate_pins.append(along((0,-1,0), sp, Pos(0,0,-PEG_L)*pin_part()))
plate_skin = min(float(surface_hit(t_outer,(sx*19.5,-200,PL_ZC+PL_H/2-5.0),(0,1,0),'min')[1])-y_face-(PEG_L+0.2) for sx in (-1,1))
_pb=plate.bounding_box(); print("plate vol", round(plate.volume,1), "bbox", _pb.min, _pb.max, "skin", round(plate_skin,2), flush=True)
# cuffs: bronze half rings on the outer half of each wrist groove (open side faces the torso; CA glue)
cuffs=[]
for sx in (-1,1):
    x=sx*ARM_X
    c = cyl_z(x,Y_C,2*(ARM_R+1.6),WR_Z0+0.15,WR_Z1-0.15) - cyl_z(x,Y_C,2*(CUFF_GROOVE_R+0.15),WR_Z0-1,WR_Z1+1)
    c = c & (box(x,x+30,-200,200,-200,200) if sx>0 else box(x-30,x,-200,200,-200,200))
    cuffs.append(c)

white={"astronaut_front_shell":front, "astronaut_back_shell":back, "astronaut_torso":torso}
bronze={"astronaut_ear_R":ears[0], "astronaut_ear_L":ears[1], "astronaut_collar":collar, "astronaut_chest_plate":plate,
        "astronaut_cuff_L":cuffs[1], "astronaut_cuff_R":cuffs[0]}
pins=ear_pins+head_pins+torso_pins+plate_pins
for i,p in enumerate(pins): bronze[f"astronaut_pin_{i+1}"]=p

plate_print = Rot(-90,0,0)*plate          # flat face (-Y) down
meta=[dict(name="astronaut_front_shell",shape=front,color="white",orient="front_down",supports="none"),
      dict(name="astronaut_back_shell",shape=back,color="white",orient="front_down",supports="tree supports (build plate + model): inside the dome roof, under the 4 post tips and the ear/collar-pin bosses; outer surface needs none"),
      dict(name="astronaut_torso",shape=torso,color="white",orient="bottom_down",supports="tree supports under the two hand tips only (cup is open-top, everything else self-supporting)"),
      dict(name="astronaut_ear_R",shape=ears[0],print_shape=ear_prints[0],color="bronze",orient="flat outer face down",supports="none"),
      dict(name="astronaut_ear_L",shape=ears[1],print_shape=ear_prints[1],color="bronze",orient="flat outer face down",supports="none"),
      dict(name="astronaut_collar",shape=collar,color="bronze",orient="bottom_down",supports="none"),
      dict(name="astronaut_chest_plate",shape=plate,print_shape=plate_print,color="bronze",orient="flat front face down",supports="none"),
      dict(name="astronaut_cuff_L",shape=cuffs[1],color="bronze",orient="bottom_down",supports="none"),
      dict(name="astronaut_cuff_R",shape=cuffs[0],color="bronze",orient="bottom_down",supports="none"),
      dict(name="astronaut_pin",shape=pin_part(),print_shape=pin_part(),color="bronze",qty=len(pins),orient="upright",supports="none (3 x 7.6 mm pin)")]

if __name__=="__main__":
    screen = rrect_y(WIN_W, WIN_H, WIN_R, -0.3, 0.0, 0, DZ)
    explode={"astronaut_front_shell":(0,-40,0),"_hardware":(0,-14,0),"astronaut_back_shell":(0,25,0),
             "astronaut_ear_R":(22,25,0),"astronaut_ear_L":(-22,25,0),"astronaut_collar":(0,10,-16),
             "astronaut_torso":(0,10,-36),"astronaut_chest_plate":(0,-22,-36),"astronaut_cuff_L":(-14,10,-36),"astronaut_cuff_R":(14,10,-36)}
    for k in bronze:
        if "_pin_" in k: explode[k]=(0,10,-8)
    sections=[('X',-35.0,"Astronaut section X=-35: RJ45 / USB-A column"),('X',0.0,"Astronaut section X=0: display, board, collar, torso speaker"),
              ('X',15.2,"Astronaut section X=+15.2: USB-C plug into the collar"),('Z',DZ-10.0,"Astronaut section Z=-6 (top-down, head)"),
              ('Z',SPK_ZC,"Astronaut section Z=-69 (top-down, torso): speaker slot + arms")]
    _,_,bb=tight_bb(outer)
    rep=finalize(HERE,"astronaut",white,bronze,meta,hw,screen,explode,sections,
                 overall_extra=dict(helmet_W=round(float(bb[0]),1),helmet_H=round(float(bb[2]),1),helmet_D=round(float(bb[1]),1)),
                 notes=dict(clamp_screws=post_info, plug_port=PLUG_PORT, speaker="in torso, firing forward through chest-plate slots",
                            speaker_y0=round(SPK_Y0,2), chest_plate_skin_over_pin_socket_mm=round(plate_skin,2),
                            ear_normal=[round(float(v),3) for v in n_e]), view=(30,14))
    # finalize's "back" view is really a front-left 3/4; overwrite with a true rear 3/4
    render([(v,'white') for v in white.values()]+[(v,'bronze') for v in bronze.values()],
           HERE+"/renders/astronaut_back_34.png", view=(205,16), title="Orvo astronaut - back (3/4)")
    print(json.dumps(rep["overall_mm"]))
