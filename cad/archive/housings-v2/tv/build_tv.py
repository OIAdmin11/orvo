"""Orvo housing v2 - RETRO TV concept. Run: python3 build_tv.py"""
import sys, os, json
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE+"/../lib"); sys.path.insert(0, HERE+"/lib")
from orvo_common import *

# ------------------------------------------------------------- parameters (mm)
DZ        = 0.0      # display centre height in the box
SIDE_M    = 4.0      # solid material between display pocket and outer surface (sides/top)
BOT_M     = 4.0      # same, bottom
BOX_R     = 11.0     # XZ corner radius (max that keeps 2.4 mm at the display corners)
FRONT_FIL = 4.0      # front edge fillet
BACK_FIL  = 6.0      # back edge fillet
Y_FRONT   = -FRONT_T
SCREW_L   = 25       # M2.5 x 25 into the display corner threads (3 mm engagement)
Y_BACK    = DISP_T + CORNER_SO_L - 3.0 + SCREW_L + 0.2   # 31.0 : head seat 0.2 below the back face
BOX_W     = DISP_W + 2*(CLR+SIDE_M)
BOX_H     = DISP_H + 2*CLR + SIDE_M + BOT_M
BOX_ZC    = DZ + (SIDE_M-BOT_M)/2
PLUG_PORT = "uart"   # v2.1: "USB TO UART" (CH343, /dev/ttyACM0) = the port Orvo is powered + flashed from (v2.0 used "usb")
FOOT_X, FOOT_H, FOOT_D0, FOOT_D1 = 46.5, 14.0, 11.0, 18.0   # v2.1: 42 -> 46.5 so the right foot clears the USB-C plug
# v2.1 P4 mounting: 4 posts from the back wall onto the board's 4 holes (58 x 49, dia 3.0)
P4_POST_D, P4_BOSS_D = 5.0, 7.0     # post OD at the board (pads around the holes are clear to ~6 mm), boss under the wall
P4_SCREW_L, P4_ENGAGE = 20, 3.0     # M2.5 x 20 from outside: post -> board hole -> display Pi standoff thread (3 mm)
P4_SEAT_Y = PCB_Y0 - P4_ENGAGE + P4_SCREW_L      # 27.8 head seat (counterbore floor)
DIAL_D, DIAL_T, DIAL_Y, DIAL_Z = 14.0, 5.0, 16.0, -24.0
BEZEL_W, BEZEL_T, FLANGE = 5.0, 1.6, 1.2
YC = (Y_FRONT+Y_BACK)/2

body = RoundBoxBody(BOX_W, BOX_H, BOX_R, Y_FRONT, Y_BACK, FRONT_FIL, BACK_FIL, BOX_ZC)
outer = body.solid(0); inner = body.solid(WALL)
X_OUT = BOX_W/2; Z_TOP = BOX_ZC+BOX_H/2; Z_BOT = BOX_ZC-BOX_H/2
spk = speaker_side(DZ, x_face=50.8, z0=DZ-6.0, y0=7.0)
hw = hardware(DZ, spk, PLUG_PORT)
# v2.1: speaker lead + PH1.25 plug path (>= 4 x 3 mm everywhere): up out of the speaker's top end, over the P4 post,
# down over the 40-pin header, across the board to the SPK connector (bx 64.4-68.5, bz 7.8-15.5)
_sx,_sz = bxz(*SPK_CONN_BXZ)
hw["keepout_spk_lead"] = (box(42.7,47.0,19.0,22.0,DZ+24.1,DZ+33.0) + box(26.0,47.0,19.0,22.0,DZ+29.0,DZ+33.0)
                          + box(26.0,30.0,21.2,24.2,DZ+16.0,DZ+33.0) + box(_sx+2.2,30.0,16.6,19.6,DZ+15.0,DZ+19.0))

# ------------------------------------------------------------- front shell (white)
win_white = rrect_y(WIN_W+2*(FLANGE+CLR), WIN_H+2*(FLANGE+CLR), WIN_R+FLANGE, -10, 0.5, 0, DZ)
front = outer & slab_y(-50, Y_SPLIT)
front = front - display_pocket(DZ, Y_SPLIT+1) - win_white
front = front - (body.solid(LIP_IN) & slab_y(Y_SPLIT-RABBET_L, Y_SPLIT+1))

# ------------------------------------------------------------- back shell (white)
back = (outer - inner) & slab_y(Y_SPLIT, 100)
back = back + ((body.solid(TONGUE_IN[0]) - inner) & slab_y(Y_SPLIT-RABBET_L+0.1, Y_SPLIT))
posts, holes, post_info = clamp_posts(outer, DZ, screw_len=SCREW_L)
back = back + (posts & outer)
# speaker cradle: inner rib, bottom & top stops, back pad, acoustic collar
Y_IN_BACK = Y_BACK-WALL
cradle = box(42.8,43.8,14.0,Y_IN_BACK+0.1,DZ-6.0,DZ+22.0)
cradle += box(43.8,X_OUT-1,14.0,Y_IN_BACK+0.1,DZ-7.2,DZ-6.2)
# v2.1: top stop moved from X 43.8..46.8 to X 47.2..50.3 (under the clamp post) so the lead, which leaves the
# speaker's top end face, has a 4.7 x 14.8 mm exit channel at X 42.5..47.2 between the P4 post boss and the clamp post
cradle += box(47.2,50.3,14.0,Y_IN_BACK+0.1,DZ+24.2,DZ+25.6)
cradle += box(44.5,50.3,27.2,Y_IN_BACK+0.1,DZ+0,DZ+18)
collar = box(51.0,X_OUT-0.5,7.0,27.0,DZ-6.0,DZ+24.0) - box(50,X_OUT+1,8.5,25.5,DZ-4.5,DZ+22.5)
back = back + ((cradle + collar) & body.solid(0.5))
# v2.1: P4 board posts
p4_posts=None; p4_holes=None; p4_post_info=[]
for (hbx,hbz) in P4_HOLES:
    hx,hz=bxz(hbx,hbz); hz+=DZ
    pp=cyl_y(hx,hz,P4_POST_D,PCB_Y1,Y_IN_BACK+0.5)+cyl_y(hx,hz,P4_BOSS_D,P4_SEAT_Y-1.0,Y_IN_BACK+0.5)
    hh=cyl_y(hx,hz,M25_CLR,PCB_Y1-1,P4_SEAT_Y+1)+cyl_y(hx,hz,M25_HEAD,P4_SEAT_Y,Y_BACK+5)
    p4_posts=pp if p4_posts is None else p4_posts+pp; p4_holes=hh if p4_holes is None else p4_holes+hh
    p4_post_info.append(dict(board_hole_bx_bz=(hbx,hbz),x=round(hx,2),z=round(hz,2),post_tip_y=PCB_Y1,head_seat_y=P4_SEAT_Y,screw=f"M2.5x{P4_SCREW_L}"))
back = back + (p4_posts & body.solid(0.5))
# BOOT / RST pin-hole guides
for bz in (BOOT_BZ, RST_BZ):
    z = DZ + 28.0 - bz
    back = back + (cyl_x(PCB_Y1+1.8, z, 4.0, 45.5, X_OUT-1) & body.solid(0.5))
# mic tube
tube, tube_hole = mic_tube(DZ, Y_BACK-0.5)
back = back + (tube & body.solid(0.5))
# bosses for accent pegs (feet + side dial only; top of the box is clean)
foot_pos = [(-FOOT_X, YC, Z_BOT), (FOOT_X, YC, Z_BOT)]
for fx,fy,fz in foot_pos: back = back + cyl_z(fx, fy, 7.0, Z_BOT+1, Z_BOT+WALL+3.0)
back = back + cyl_x(DIAL_Y, DIAL_Z, 7.0, X_OUT-WALL-2.5, X_OUT-1)
# cuts
cuts = holes + tube_hole + p4_holes
for y in np.arange(9.5, 25.0, 3.4):
    for z in np.arange(DZ-2.5, DZ+21.0, 3.4):
        cuts += cyl_x(y, z, 2.0, 48.0, X_OUT+2)
for bz in (BOOT_BZ, RST_BZ):
    cuts += cyl_x(PCB_Y1+1.8, DZ+28.0-bz, 1.6, 44.0, X_OUT+2)
for fx,fy,fz in foot_pos: cuts += cyl_z(fx, fy, PEG_HOLE, Z_BOT-1, Z_BOT+WALL+3.0+0.5)
cuts += cyl_x(DIAL_Y, DIAL_Z, PEG_HOLE, X_OUT-WALL-3.0, X_OUT+1)
px,_ = bxz(USBC_BX[PLUG_PORT], 56); pyc = PCB_Y1+USBC_ZC
USB_SLOT = (px-PLUG["w"]/2-PLUG_CLR, px+PLUG["w"]/2+PLUG_CLR, pyc-PLUG["t"]/2-PLUG_CLR, pyc+PLUG["t"]/2+PLUG_CLR)
cuts += box(*USB_SLOT, Z_BOT-5, Z_BOT+WALL+1)
back = back - cuts

# ------------------------------------------------------------- bronze accents
bez_o = rrect_y(WIN_W+2*BEZEL_W, WIN_H+2*BEZEL_W, WIN_R+BEZEL_W, Y_FRONT-BEZEL_T, Y_FRONT, 0, DZ)
bez_f = rrect_y(WIN_W+2*FLANGE, WIN_H+2*FLANGE, WIN_R+FLANGE, Y_FRONT-0.01, Y_FRONT+1.2, 0, DZ)
bezel = (bez_o + bez_f) - rrect_y(WIN_W, WIN_H, WIN_R, -20, 5, 0, DZ)
bezel = fillet(bezel.edges().filter_by_position(Axis.Y, Y_FRONT-BEZEL_T-0.01, Y_FRONT-BEZEL_T+0.01), 0.6)

_d = Cylinder(DIAL_D/2, DIAL_T, align=(Align.CENTER,Align.CENTER,Align.MIN))
_d = _d - (Pos(0,0,DIAL_T-0.8)*(Cylinder(DIAL_D/2-2.0,1.0,align=(Align.CENTER,Align.CENTER,Align.MIN))-Cylinder(DIAL_D/2-3.0,1.0,align=(Align.CENTER,Align.CENTER,Align.MIN))))
_d = _d - Pos(0,0,DIAL_T)*Sphere(1.6)
for k in range(18):
    _d = _d - Rot(0,0,k*20)*Pos(DIAL_D/2+0.35,0,DIAL_T/2)*Cylinder(0.8,DIAL_T+1)
dial = Pos(X_OUT, DIAL_Y, DIAL_Z)*Rot(0,90,0)*(_d + Pos(0,0,-PEG_L)*peg())
def make_foot(x,y,z):
    f = Pos(x,y,z-FOOT_H)*Cone(FOOT_D1/2, FOOT_D0/2, FOOT_H, align=(Align.CENTER,Align.CENTER,Align.MIN))
    f = f + Pos(x,y,z-FOOT_H)*Cylinder(FOOT_D1/2,2.0,align=(Align.CENTER,Align.CENTER,Align.MIN))
    f = f + (Pos(x,y,z)*Cylinder(FOOT_D0/2,1.2,align=(Align.CENTER,Align.CENTER,Align.MIN)) - outer)  # v2.1: fill under the corner radius
    return f + Pos(x,y,z)*peg()
feet=[make_foot(*p) for p in foot_pos]

white = {"tv_front_shell":front, "tv_back_shell":back}
bronze = {"tv_bezel":bezel, "tv_dial":dial, "tv_foot_L":feet[0], "tv_foot_R":feet[1]}

# ------------------------------------------------------------- checks
out = HERE
_,_,_bb = tight_bb(outer)
overall = dict(body_W=round(float(_bb[0]),1), body_H=round(float(_bb[2]),1), body_D=round(float(_bb[1]),1))
meta=[dict(name="tv_front_shell",shape=front,color="white",orient="front_down",supports="none"),
      dict(name="tv_back_shell",shape=back,color="white",orient="back_down",supports="none (bridges over grille/pin holes only)"),
      dict(name="tv_bezel",shape=bezel,color="bronze",orient="front_down",supports="none (flange up)"),
      dict(name="tv_dial",shape=dial,color="bronze",orient="right_down",supports="none (flat knurled face down, peg up)"),
      dict(name="tv_foot_L",shape=feet[0],color="bronze",orient="bottom_down",supports="none"),
      dict(name="tv_foot_R",shape=feet[1],color="bronze",orient="bottom_down",supports="none")]
if __name__=="__main__":
    screen = rrect_y(WIN_W, WIN_H, WIN_R, -0.3, 0.0, 0, DZ)
    explode={"tv_bezel":(0,-55,0),"tv_front_shell":(0,-35,0),"_hardware":(0,-12,0),"tv_back_shell":(0,25,0),
             "tv_dial":(25,25,0),"tv_foot_L":(0,25,-22),"tv_foot_R":(0,25,-22)}
    sections=[('X',-35.0,"TV section X=-35: RJ45 / USB-A column"),('X',31.3,"TV section X=+31.3: USB TO UART plug path (v2.1)"),
              ('Z',DZ-10.0,"TV section Z=-10 (top-down): speaker right, RJ45 left")]
    rep=finalize(out,"tv",white,bronze,meta,hw,screen,explode,sections,
                 overall_extra=dict(body_W=overall["body_W"],body_H=overall["body_H"],body_D=overall["body_D"]),
                 notes=dict(clamp_screws=post_info, plug_port=PLUG_PORT, p4_posts=p4_post_info,
                            usb_slot_x_y=[round(v,2) for v in USB_SLOT], feet_x=FOOT_X))
    asm=[(v,'white') for v in white.values()]+[(v,'bronze') for v in bronze.values()]+[(screen,'screen')]
    render(asm, out+"/renders/tv_assembled_front.png", view=(0,8), title="Orvo tv - front")
    if os.path.exists(out+"/FIX_NOTES_v2.1.md"):   # v2.1: append the before/after notes + sources to the report
        open(out+"/FIT_REPORT.md","a").write("\n"+open(out+"/FIX_NOTES_v2.1.md").read())
    print(json.dumps(rep["overall_mm"]))
    print(open(out+"/FIT_REPORT.md").read())
