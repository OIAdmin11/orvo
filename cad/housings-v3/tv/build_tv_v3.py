"""Orvo housing v3 - RETRO TV (no antenna) for the all-in-one Waveshare ESP32-P4-WIFI6-Touch-LCD-4.3 (SKU 33874).
Run:  python3 build_tv_v3.py        (exports + renders + FIT_REPORT.md)
      python3 fit_check_v3.py       (real-STEP interference + alignment check)
Coordinates (same as v2): X = right as seen from the front, Y = depth pointing BACKWARD (glass front face = 0), Z = up.
Every board number below was measured on Waveshare's STEP (board-20260411.stp from the Waveshare wiki, see README) placed by
load_board.py (STEP x -> -Z, y -> +X, z -> -Y): USB-C end on the robot's RIGHT, 40-pin header at the BOTTOM,
RESET/BOOT/POWER on the TOP edge."""
import sys, os, json
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE+"/../lib"); sys.path.insert(0, HERE)
from orvo_common import *

# ============================================================ board (STEP-measured, robot coords, mm)
GLASS_W, GLASS_H, GLASS_R = 114.4, 66.8, 2.5      # cover glass outline (STEP solid 0 + drawing), R2.5
GLASS_EDGE_T, GLASS_MID_T = 0.55, 1.45             # glass is 0.55 thick on the overhanging border, 1.45 over the LCD
VA_W, VA_H = 94.4, 56.96                           # visible area, centred on the glass (drawing: 10 / 4.92 borders)
MODULE = (-48.98, 54.38, 1.65, 7.53, -30.23, 30.23)   # LCD module (X0,X1,Y0,Y1,Z0,Z1)
PCB    = (-49.01, 53.50, 5.55, 7.15, -30.0, 30.0)      # 102.5 x 60 x 1.6
STANDOFFS = [(-43.75, 25.0), (-43.75, -25.0), (48.25, 25.0), (48.25, -25.0)]  # M2.5 through-threaded, OD 5.5, 92 x 50
STANDOFF_Y0, STANDOFF_Y1, STANDOFF_D = 5.65, 11.15, 5.5
USB = {"uart": 8.6, "otg": -8.6}                   # receptacle centre Z (UART = upper port per Waveshare silkscreen photo)
USB_YC, USB_FACE_X = 8.32, 54.95                   # receptacle centre depth, receptacle face (2.25 inside the glass edge)
MICS = [("MIC1", 42.295, 27.51), ("MIC2", 42.295, -27.34)]   # top-port MEMS, 2.65 x 3.5, top face Y 8.13
MIC_TOP_Y = 8.13
BUTTONS = {"RESET": -9.31, "BOOT": -17.66, "POWER": -26.01}  # side-push switches on the top edge; actuator nub centre (STEP)
BTN_Y, BTN_TIP_Z = 8.04, 30.40                                # nub centre depth, nub top (Z 30.40, 0.4 past the PCB edge)
SPK_HDR = (28.36, 34.12, 7.15, 11.50, 24.14, 28.94)  # GH1.25 2-pin, plug enters from -Z (board-centre side)
HDR40_TOP_Y = 12.35                                 # deepest part of the board (40-pin header back)

# ============================================================ speaker (included "GH1.25 2PIN 8 ohm 2W speaker")
# Waveshare publishes no drawing; photos show a square cavity speaker ~25-32 mm, ~5 mm thick, short (~50 mm) lead.
SPK_NOM = (30.0, 30.0, 5.0)        # assumed nominal for checks
SPK_MAX = (34.0, 34.0, 6.8)        # pocket accepts anything up to this (also the 30 x 20 x 6.8 "Speaker (B)" used in v2)
SPK_C = (6.0, 0.0)                 # speaker centre X, Z (behind the P4 module, 20 mm from the mics, ~25 mm from the header)

# ============================================================ housing parameters
SIDE_LR, SIDE_TB = 8.5, 4.5        # solid frame between glass pocket and outside (L/R room for the shell screws)
POCKET_W, POCKET_H, POCKET_R = GLASS_W+2*CLR, GLASS_H+2*CLR, GLASS_R+CLR
BOX_W, BOX_H, BOX_R = POCKET_W+2*SIDE_LR, POCKET_H+2*SIDE_TB, 11.0
FRONT_FIL, BACK_FIL = 4.0, 3.0
LIP_GAP  = 0.3                     # front lip sits 0.3 in front of the glass (glass is located by the posts, never squeezed)
Y_FRONT  = -(FRONT_T + LIP_GAP)    # -2.3
Y_SPLIT  = 6.5
Y_BACK   = 24.0
Y_IN_BACK = Y_BACK - WALL          # 21.8
WIN_M = 0.5
WIN_W, WIN_H, WIN_R = VA_W+2*WIN_M, VA_H+2*WIN_M, 1.5
BEZEL_W, BEZEL_T, FLANGE = 4.0, 1.6, 1.2
# board screws: back -> post -> standoff thread (through-threaded; LCD module starts 4 mm below the standoff top)
BOARD_SCREW_L, BOARD_ENGAGE = 14, 3.5
BOARD_SEAT_Y = STANDOFF_Y1 + BOARD_SCREW_L - BOARD_ENGAGE     # 21.65
# shell screws: back -> post -> pilot in the front-shell frame
SHELL_XZ = [(sx*60.0, sz*25.0) for sx in (-1,1) for sz in (-1,1)]
SHELL_SCREW_L, SHELL_SEAT_Y, SHELL_PILOT = 20, 20.65, 2.2
FOOT_X, FOOT_H, FOOT_D0, FOOT_D1 = 50.0, 14.0, 11.0, 18.0
DIAL_D, DIAL_T, DIAL_Y, DIAL_Z = 14.0, 5.0, 13.0, -14.0        # dial now on the LEFT side (USB-C exits the right)
PIN_HOLE = {"RESET": 1.8, "BOOT": 1.8, "POWER": 2.2}
USB_SLOT = dict(y0=USB_YC-PLUG["t"]/2-PLUG_CLR, y1=USB_YC+PLUG["t"]/2+PLUG_CLR,
                z0=USB["otg"]-PLUG["w"]/2-PLUG_CLR, z1=USB["uart"]+PLUG["w"]/2+PLUG_CLR, r=0.6)

YC = (Y_FRONT+Y_BACK)/2
body  = RoundBoxBody(BOX_W, BOX_H, BOX_R, Y_FRONT, Y_BACK, FRONT_FIL, BACK_FIL, 0.0)
outer = body.solid(0); inner = body.solid(WALL)
X_OUT, Z_TOP, Z_BOT = BOX_W/2, BOX_H/2, -BOX_H/2

def rrect_x(wy, hz, r, x0, x1, yc, zc):
    """rounded rectangle (wy along Y, hz along Z) extruded along +X from x0 to x1"""
    return Pos(x0, yc, zc)*extrude(Plane.YZ*RectangleRounded(wy, hz, min(r, min(wy,hz)/2-0.01)), amount=x1-x0)
def slot_x(x0,x1,y,z,w,dz):   # slot with its length along X, cut through a Y-facing wall (the back)
    return Pos((x0+x1)/2,y,z)*Rot(90,0,0)*extrude(SlotOverall(abs(x1-x0), w), amount=dz/2, both=True)
def slot_y(y0,y1,x,z,w,dz):   # slot whose length runs along Y, cut through a Z-facing wall (top/bottom)
    return Pos(x,(y0+y1)/2,z)*Rot(0,0,90)*extrude(SlotOverall(abs(y1-y0), w), amount=dz/2, both=True)
def prism_x(pts_yz, x0, x1):
    """polygon in the YZ plane extruded along X"""
    f=Face(Wire.make_polygon([Vector(x0,y,z) for y,z in pts_yz], close=True))
    return extrude(f, amount=x1-x0, dir=(1,0,0))

# ============================================================ hardware models (for the report and renders)
def hw_models():
    H={}
    H["glass"] = rrect_y(GLASS_W, GLASS_H, GLASS_R, 0, GLASS_EDGE_T)
    H["lcd_module"] = box(*MODULE)
    H["pcb"] = box(*PCB)
    so=[cyl_y(x,z,STANDOFF_D,STANDOFF_Y0,STANDOFF_Y1) for x,z in STANDOFFS]
    H["standoffs"] = so[0]+so[1]+so[2]+so[3]
    for k,zc in USB.items():
        H["usb_c_"+k] = box(47.42, USB_FACE_X, 6.24, 10.40, zc-4.79, zc+4.79)
        H["keepout_plug_"+k] = box(USB_FACE_X, USB_FACE_X+PLUG["h"], USB_YC-PLUG["t"]/2, USB_YC+PLUG["t"]/2,
                                   zc-PLUG["w"]/2, zc+PLUG["w"]/2)
    H["spk_header"] = box(*SPK_HDR)
    H["header40"] = box(-30.82, 20.48, 7.25, HDR40_TOP_Y, -29.07, -22.47)
    for n,x,z in MICS: H["mic_"+n] = box(x-1.325, x+1.325, 7.15, MIC_TOP_Y, z-1.75, z+1.75)
    H["buttons"] = None
    for n,x in BUTTONS.items():
        b = box(x-2.3, x+2.3, 6.74, 9.04, 26.1, 29.6) + box(x-0.9, x+0.9, BTN_Y-0.45, BTN_Y+0.45, 29.6, BTN_TIP_Z)
        H["buttons"] = b if H["buttons"] is None else H["buttons"]+b
    sx,sz = SPK_C
    H["speaker"] = box(sx-SPK_NOM[0]/2, sx+SPK_NOM[0]/2, Y_IN_BACK-SPK_NOM[2], Y_IN_BACK, sz-SPK_NOM[1]/2, sz+SPK_NOM[1]/2)
    H["keepout_speaker_max"] = box(sx-SPK_MAX[0]/2, sx+SPK_MAX[0]/2, Y_IN_BACK-SPK_MAX[2], Y_IN_BACK, sz-SPK_MAX[1]/2, sz+SPK_MAX[1]/2)
    # GH1.25 plug (enters the header from -Z) + lead: plug 4.6 x 3.4 body, lead 3 x 3 path down to the speaker's +X side
    x0,x1,y0,y1,z0,z1 = SPK_HDR
    H["keepout_spk_plug"] = box(x0-0.1, x1+0.1, 7.6, 11.4, z0-4.6, z0)
    H["keepout_spk_lead"] = (box(28.0, 32.0, 9.4, 13.4, 1.0, z0-4.6) +           # down from the plug
                             box(sx+SPK_MAX[0]/2-3.0, 32.0, 13.0, 16.4, -1.5, 2.5)) # across to the speaker's +X edge
    return H
HW = hw_models()

# ============================================================ front shell (white): frame + lip + glass pocket
win_white = rrect_y(WIN_W+2*(FLANGE+CLR), WIN_H+2*(FLANGE+CLR), WIN_R+FLANGE, -10, 0.5, 0, 0)
pocket = rrect_y(POCKET_W, POCKET_H, POCKET_R, -LIP_GAP, Y_SPLIT+1)
front = outer & slab_y(-50, Y_SPLIT)
front = front - pocket - win_white
front = front - (body.solid(LIP_IN) & slab_y(Y_SPLIT-RABBET_L, Y_SPLIT+1))
for x,z in SHELL_XZ:
    front = front - cyl_y(x, z, SHELL_PILOT, -0.8, Y_SPLIT+1)
usb_cut = rrect_x(USB_SLOT["y1"]-USB_SLOT["y0"], USB_SLOT["z1"]-USB_SLOT["z0"], USB_SLOT["r"],
                  POCKET_W/2-0.4, X_OUT+5, (USB_SLOT["y0"]+USB_SLOT["y1"])/2, (USB_SLOT["z0"]+USB_SLOT["z1"])/2)
front = front - usb_cut

# ============================================================ back shell (white)
back = (outer - inner) & slab_y(Y_SPLIT, 100)
back = back + ((body.solid(TONGUE_IN[0]) - inner) & slab_y(Y_SPLIT-RABBET_L+0.1, Y_SPLIT))
keep = body.solid(0.5)
adds = []; cuts = []
# -- board posts (exactly on the STEP standoff axes); tip seats on the standoff back at Y 11.15
post_info=[]
for x,z in STANDOFFS:
    adds.append(cyl_y(x,z,5.4,STANDOFF_Y1,14.0) + cyl_y(x,z,7.0,14.0,Y_IN_BACK+0.5))
    cuts += [cyl_y(x,z,M25_CLR,STANDOFF_Y1-1,BOARD_SEAT_Y+0.5), cyl_y(x,z,M25_HEAD,BOARD_SEAT_Y,Y_BACK+5)]
    post_info.append(dict(x=x,z=z,tip_y=STANDOFF_Y1,head_seat_y=BOARD_SEAT_Y,screw=f"M2.5x{BOARD_SCREW_L}",
                          thread_engagement=round(BOARD_SCREW_L-(BOARD_SEAT_Y-STANDOFF_Y1),2),
                          screw_tip_y=round(BOARD_SEAT_Y-BOARD_SCREW_L,2)))
# -- shell posts (front shell pilot holes)
shell_info=[]
for x,z in SHELL_XZ:
    sgn = 1 if x>0 else -1
    adds.append(cyl_y(x,z,7.0,Y_SPLIT-RABBET_L+0.1,Y_IN_BACK+0.5) + box(x, x+sgn*4.6, Y_SPLIT-RABBET_L+0.1, Y_IN_BACK+0.5, z-2.0, z+2.0))
    cuts += [cyl_y(x,z,M25_CLR,Y_SPLIT-3,SHELL_SEAT_Y+0.5), cyl_y(x,z,M25_HEAD,SHELL_SEAT_Y,Y_BACK+5)]
    shell_info.append(dict(x=x,z=z,screw=f"M2.5x{SHELL_SCREW_L}",head_seat_y=SHELL_SEAT_Y,
                           tip_y=round(SHELL_SEAT_Y-SHELL_SCREW_L,2),
                           pilot_engagement=round((Y_SPLIT-RABBET_L)-(SHELL_SEAT_Y-SHELL_SCREW_L),2)))
# -- mic tubes (sealed acoustic ducts from the back wall to 0.4 mm above each mic)
mic_info=[]
for n,x,z in MICS:
    adds.append(cyl_y(x,z,4.4,MIC_TOP_Y+0.4,Y_IN_BACK+0.5))
    cuts.append(cyl_y(x,z,1.8,MIC_TOP_Y,Y_BACK+2))
    mic_info.append(dict(mic=n,x=x,z=z,tube_tip_y=MIC_TOP_Y+0.4,bore=1.8))
# -- speaker pocket: 4 corner rims (36.8 outer / 34.4 inner, 4 mm tall) - open sides let the lead out on any side
sx,sz = SPK_C; SPI = SPK_MAX[0]+0.4; RIM=1.2; RIM_H=4.0
rim = box(sx-SPI/2-RIM, sx+SPI/2+RIM, Y_IN_BACK-RIM_H, Y_IN_BACK+0.5, sz-SPI/2-RIM, sz+SPI/2+RIM) - \
      box(sx-SPI/2, sx+SPI/2, Y_IN_BACK-RIM_H-1, Y_IN_BACK+1, sz-SPI/2, sz+SPI/2)
rim = rim - box(sx-5, sx+5, 0, 40, -60, 60) - box(-80, 80, 0, 40, sz-5, sz+5)
adds.append(rim)
# speaker grille: 6 retro horizontal slots, 22 mm long, in the back wall over the speaker centre
for k in range(6):
    zz = sz - 10 + 4*k
    cuts.append(slot_x(sx-11, sx+11, Y_BACK-1, zz, 1.8, 8))
# -- button guides on the top wall (45-deg underside so they print without supports), pin holes for RESET/BOOT/POWER
btn_info=[]
for n,x in BUTTONS.items():
    g = prism_x([(Y_SPLIT+0.1, BTN_TIP_Z+1.0), (BTN_Y+1.7, BTN_TIP_Z+1.0), (BTN_Y+1.7+5.0, BTN_TIP_Z+6.0), (Y_SPLIT+0.1, BTN_TIP_Z+6.0)],
                x-1.8, x+1.8)
    adds.append(g)
    cuts.append(cyl_z(x, BTN_Y, PIN_HOLE[n], BTN_TIP_Z+0.6, Z_TOP+2))
    btn_info.append(dict(button=n,x=x,y=BTN_Y,hole=PIN_HOLE[n],guide_tip_z=BTN_TIP_Z+1.0,actuator_z=BTN_TIP_Z))
# -- feet bosses + dial boss
foot_pos = [(-FOOT_X, YC, Z_BOT), (FOOT_X, YC, Z_BOT)]
for fx,fy,fz in foot_pos:
    adds.append(cyl_z(fx, fy, 7.0, Z_BOT+1, Z_BOT+WALL+3.0)); cuts.append(cyl_z(fx, fy, PEG_HOLE, Z_BOT-1, Z_BOT+WALL+3.5))
adds.append(cyl_x(DIAL_Y, DIAL_Z, 7.0, -X_OUT+1, -X_OUT+WALL+2.5))
cuts.append(cyl_x(DIAL_Y, DIAL_Z, PEG_HOLE, -X_OUT-1, -X_OUT+WALL+3.0))
# -- ventilation: back slots over the C6 / P4 side, top slots, bottom slots between the feet
for k in range(8):
    cuts.append(slot_x(-42, -16, Y_BACK-1, -14+4*k, 1.8, 8))
for x in list(np.arange(-50, -33, 4.0)) + list(np.arange(2, 23, 4.0)):
    cuts.append(slot_y(11.5, 19.5, float(x), Z_TOP-1, 1.8, 8))
for x in np.arange(-36, 36.1, 4.5):
    cuts.append(slot_y(10.0, 19.5, float(x), Z_BOT+1, 1.8, 8))
# -- USB-C opening (clears BOTH ports: UART = upper, OTG = lower)
cuts.append(usb_cut)
for a in adds: back = back + (a & keep)
for c in cuts: back = back - c

# ============================================================ bronze accents
bez_o = rrect_y(WIN_W+2*BEZEL_W, WIN_H+2*BEZEL_W, WIN_R+BEZEL_W, Y_FRONT-BEZEL_T, Y_FRONT, 0, 0)
bez_f = rrect_y(WIN_W+2*FLANGE, WIN_H+2*FLANGE, WIN_R+FLANGE, Y_FRONT-0.01, Y_FRONT+1.2, 0, 0)
bezel = (bez_o + bez_f) - rrect_y(WIN_W, WIN_H, WIN_R, -20, 5, 0, 0)
bezel = chamfer(bezel.edges().filter_by_position(Axis.Y, Y_FRONT-BEZEL_T-0.01, Y_FRONT-BEZEL_T+0.01)
                .filter_by(lambda e: abs(e.center().X) < WIN_W/2+0.2 and abs(e.center().Z) < WIN_H/2+0.2), 1.0)
_d = Cylinder(DIAL_D/2, DIAL_T, align=(Align.CENTER,Align.CENTER,Align.MIN))
_d = _d - (Pos(0,0,DIAL_T-0.8)*(Cylinder(DIAL_D/2-2.0,1.0,align=(Align.CENTER,Align.CENTER,Align.MIN))-Cylinder(DIAL_D/2-3.0,1.0,align=(Align.CENTER,Align.CENTER,Align.MIN))))
_d = _d - Pos(0,0,DIAL_T)*Sphere(1.6)
for k in range(18):
    _d = _d - Rot(0,0,k*20)*Pos(DIAL_D/2+0.35,0,DIAL_T/2)*Cylinder(0.8,DIAL_T+1)
dial_local = _d + Pos(0,0,-PEG_L)*peg()
dial = Pos(-X_OUT, DIAL_Y, DIAL_Z)*Rot(0,-90,0)*dial_local
def make_foot(x,y,z):
    f = Pos(x,y,z-FOOT_H)*Cone(FOOT_D1/2, FOOT_D0/2, FOOT_H, align=(Align.CENTER,Align.CENTER,Align.MIN))
    f = f + Pos(x,y,z-FOOT_H)*Cylinder(FOOT_D1/2,2.0,align=(Align.CENTER,Align.CENTER,Align.MIN))
    f = f + (Pos(x,y,z)*Cylinder(FOOT_D0/2,1.2,align=(Align.CENTER,Align.CENTER,Align.MIN)) - outer)
    return f + Pos(x,y,z)*peg()
feet=[make_foot(*p) for p in foot_pos]
# POWER push-pin: rests on the POWER actuator, head floats 0.6 above the top surface -> press the head to power on
PP_SHAFT, PP_HEAD_D, PP_HEAD_T, PP_FLOAT = 1.8, 4.5, 1.2, 0.6
pp_len = Z_TOP + PP_FLOAT - (BTN_TIP_Z + 0.05)   # tip 0.05 above the nub when the head floats 0.6
_pl = Cylinder(PP_HEAD_D/2, PP_HEAD_T, align=(Align.CENTER,Align.CENTER,Align.MIN)) + \
      Pos(0,0,-pp_len)*Cylinder(PP_SHAFT/2, pp_len, align=(Align.CENTER,Align.CENTER,Align.MIN))
power_pin = Pos(BUTTONS["POWER"], BTN_Y, Z_TOP+PP_FLOAT)*_pl

white  = {"tv3_front_shell":front, "tv3_back_shell":back}
bronze = {"tv3_bezel":bezel, "tv3_dial":dial, "tv3_foot_L":feet[0], "tv3_foot_R":feet[1], "tv3_power_pin":power_pin}
meta=[dict(name="tv3_front_shell",shape=front,color="white",orient="front_down",supports="none"),
      dict(name="tv3_back_shell",shape=back,color="white",orient="back_down",supports="none (slots/holes bridge; button guides have 45-deg undersides)"),
      dict(name="tv3_bezel",shape=bezel,color="bronze",orient="front_down",supports="none (flange up)"),
      dict(name="tv3_dial",shape=dial,print_shape=Rot(180,0,0)*dial_local,color="bronze",orient="outer_face_down",supports="none (peg up)"),
      dict(name="tv3_foot_L",shape=feet[0],color="bronze",orient="bottom_down",supports="none"),
      dict(name="tv3_foot_R",shape=feet[1],color="bronze",orient="bottom_down",supports="none"),
      dict(name="tv3_power_pin",shape=power_pin,print_shape=Rot(180,0,0)*_pl,color="bronze",orient="head_down",supports="none")]
screen = rrect_y(VA_W, VA_H, 1.0, -0.05, 0.0, 0, 0)

def screws():
    s=None
    for x,z in STANDOFFS:
        sc=cyl_y(x,z,2.4,BOARD_SEAT_Y-BOARD_SCREW_L,BOARD_SEAT_Y)+cyl_y(x,z,4.5,BOARD_SEAT_Y,BOARD_SEAT_Y+1.7)
        s=sc if s is None else s+sc
    for x,z in SHELL_XZ:
        s=s+cyl_y(x,z,2.4,SHELL_SEAT_Y-SHELL_SCREW_L,SHELL_SEAT_Y)+cyl_y(x,z,4.5,SHELL_SEAT_Y,SHELL_SEAT_Y+1.7)
    return s

if __name__=="__main__":
    out=HERE
    hw={k:v for k,v in HW.items() if v is not None}
    explode={"tv3_bezel":(0,-60,0),"tv3_front_shell":(0,-38,0),"_hardware":(0,-14,0),"tv3_back_shell":(0,28,0),
             "tv3_dial":(-25,28,0),"tv3_foot_L":(0,28,-24),"tv3_foot_R":(0,28,-24),"tv3_power_pin":(0,28,18)}
    sections=[('X',48.25,"TV v3 section X=+48.25: right board posts on the M2.5 standoffs (M2.5x14)"),
              ('Z',8.6,"TV v3 section Z=+8.6 (top-down): USB TO UART port + 13 x 8 plug path through the right wall"),
              ('Z',25.0,"TV v3 section Z=+25 (top-down): board posts X -43.75/+48.25, shell screws X +/-60, MIC1 tube")]
    rep=finalize(out,"tv3",white,bronze,meta,hw,screen,explode,sections,
                 notes=dict(board_posts=post_info, shell_screws=shell_info, mic_tubes=mic_info, buttons=btn_info,
                            usb_slot={k:round(v,2) for k,v in USB_SLOT.items()}, speaker_centre=SPK_C,
                            speaker_pocket_inner=round(SPI,2), feet_x=FOOT_X, dial=dict(side="left",y=DIAL_Y,z=DIAL_Z)))
    asm=[(v,'white') for v in white.values()]+[(v,'bronze') for v in bronze.values()]+[(screen,'screen')]
    render(asm, out+"/renders/tv3_assembled_front.png", view=(0,8), title="Orvo TV v3 - front")
    for c in ("white","bronze"):   # finalize() names plates after the folder ("tv"); rename to tv3_*
        src=f"{out}/tv_{c}_plate1.3mf"
        if os.path.exists(src): os.replace(src, f"{out}/tv3_{c}_plate1.3mf")
    for f in ("tv3_inside_board_view.png","tv3_inside_front_removed.png"):   # superseded by render_v3.py (real STEP board)
        if os.path.exists(out+"/renders/"+f): os.remove(out+"/renders/"+f)
    print(json.dumps(rep["overall_mm"]))
