"""Orvo housings v2 - shared parameters, hardware models, shell builders, checks, export, renders.
Coordinates (assembly): X = robot's right (viewer's left? no: +X is to the RIGHT as seen from the FRONT),
Y = depth, pointing BACKWARD (front glass of the display at Y=0), Z = up.
All units mm. Every hardware number is documented with its source in ../dims.md.
"""
import math, os, json, zipfile, io
import numpy as np
from build123d import *

# ---------------------------------------------------------------- print / fit parameters
WALL      = 2.2    # shell wall (PLA)
CLR       = 0.2    # per-side clearance on fits
FRONT_T   = 2.0    # front wall (in front of the display glass)
PEG_D     = 3.0    # bronze accent peg diameter
PEG_HOLE  = PEG_D + 2*CLR   # 3.4 mm socket
PEG_L     = 4.0
M25_CLR   = 2.8    # M2.5 clearance hole
M25_HEAD  = 5.4    # counterbore for M2.5 pan/cap head (head 4.5-5.0)
LIP_IN    = 1.0    # rabbet: front shell keeps outer 1.0 mm of wall
TONGUE_IN = (LIP_IN + CLR, WALL)   # back-shell tongue occupies inset 1.2..2.2
RABBET_L  = 1.6

# ---------------------------------------------------------------- 4-DSI-TOUCH-A (docs.waveshare.com/4-DSI-TOUCH-A)
DISP_W, DISP_H = 108.30, 65.10     # outline
DISP_T     = 5.80                  # glass + frame thickness at the edge
DISP_R     = 3.0                   # outline corner radius (estimated from drawing)
ACT_W, ACT_H = 86.40, 51.84        # active area (centered)
BACKPLATE  = dict(w=59.0, h=40.0, t=2.1, xc=-5.8)   # metal plate on back, reaches Y=7.9
CORNER_HOLES = (100.0, 56.0)       # M2.5 threaded, standoff protrudes 3.0
CORNER_SO_D, CORNER_SO_L = 4.5, 3.0
PI_HOLES_X = (39.0, -19.0)         # 58 mm apart, from drawing (35.15 mm to the edge)
PI_HOLES_Z = 24.5                  # 49 mm apart (assumed vertically centered)
PI_SO_D, PI_SO_L = 5.0, 5.0        # standoffs protrude 5.0 from the back
ADAPTER    = dict(x0=24.15, x1=38.65, h=40.0, t=3.0)  # FPC adapter board on back
WINDOW_M   = 0.6                   # window = active area + 0.6 mm per side
WIN_W, WIN_H, WIN_R = ACT_W + 2*WINDOW_M, ACT_H + 2*WINDOW_M, 1.5

# ---------------------------------------------------------------- ESP32-P4-Module-DEV-KIT
# v2.1: every number below re-measured from Waveshare's official mechanical package
#   https://files.waveshare.com/wiki/ESP32-P4-Module-DEV-KIT/ESP32-P4-Module-DEV-KIT-20250427.zip
#   (PDF drawing + DXF + STEP; from the Waveshare wiki). STEP frame: x = bx, y = 56 - bz, z = height above PCB top.
PCB_W, PCB_H, PCB_T = 85.0, 56.0, 1.6
PCB_Y0 = DISP_T + PI_SO_L          # 10.8 : PCB underside sits on the display's Pi standoffs
PCB_Y1 = PCB_Y0 + PCB_T            # 12.4
# board coords bx (0 at hole side edge .. 85 at the RJ45/USB-A edge), bz (0 at header edge .. 56 at USB-C edge)
# -> module X = 42.5 - bx, Z = 28 - bz
def bxz(bx, bz): return (42.5 - bx, 28.0 - bz)
P4_HOLES  = ((3.5, 3.5), (61.5, 3.5), (3.5, 52.5), (61.5, 52.5))   # 4x dia 3.0, 58 x 49, 3.5 from edges (drawing + STEP)
P4_HOLE_D = 3.0
P4_PARTS = {   # name: (bx0,bx1,bz0,bz1,height above PCB top)   -- from the STEP solids' bounding boxes
    "rj45":      (66.3, 87.9, 37.7, 53.9, 13.3),
    "usb_a_1":   (70.5, 88.0,  1.1, 16.8, 16.2),   # stacked DOUBLE USB-A (v2.0 had 7.0 tall)
    "usb_a_2":   (70.5, 88.0, 19.1, 34.8, 16.2),
    "header40":  ( 7.1, 57.9,  1.0,  7.9,  8.5),
    "hdr_poe":   (59.0, 64.0, 44.0, 49.0,  8.5),
    "hdr_hostdev":(66.7, 69.2, 26.8, 34.4,  8.3),
    "p4_module": (15.0, 42.8, 11.0, 38.0,  3.3),
    "fpc_conn":  (44.5, 57.3, 33.8, 56.2,  5.7),
    "usb_c_uart":( 6.4, 16.0, 47.6, 57.1,  3.25),  # "USB TO UART" (CH343) - power + console, /dev/ttyACM0
    "usb_c_usb": (21.8, 31.8, 47.6, 57.1,  3.25),  # "USB" (P4 native USB 2.0 OTG)
    "boot_rst":  (-0.4,  3.7, 34.1, 44.9,  3.3),
    "c6uart_5v": ( 1.1,  4.8, 20.0, 31.7,  4.25),
    "spk_conn":  (64.4, 68.5,  7.8, 15.5,  4.7),   # Molex 1.25 mm 2-pin (MX1.25 / PicoBlade-size)
}
MIC_BXZ   = (67.26, 2.8)     # onboard SMD mic, top side (STEP centre)
SPK_CONN_BXZ = (66.43, 11.65)
BOOT_BZ, RST_BZ = 36.4, 42.6
USBC_BX = {"uart": 11.215, "usb": 27.015}   # receptacle centrelines (drawing: 11.2 and 11.2+15.8)
USBC_ZC = 1.17               # receptacle centre above the PCB top (mid-mount: shell spans -0.91..+3.25)
USBC_OVERHANG = 1.08         # receptacle face sticks out past the bz = 56 board edge

# ---------------------------------------------------------------- speaker: Waveshare 8ohm 2W Speaker (B), SKU 27859, 2030 cavity
SPK_L, SPK_W, SPK_T = 30.0, 20.0, 6.8

# ---------------------------------------------------------------- USB-C plug keep-out (90-degree "up/down angle" plug)
PLUG = dict(w=12.0, t=7.0, h=20.0)   # USB-C plug overmold: width (X), thickness (Y), length below the port face (Z)
PLUG_CLR = 0.5                        # per-side clearance of the cable-entry slot around the overmold

RJ45_TOP = PCB_Y1 + 13.5             # 25.9
BACK_CLEAR = 1.5
Y_INNER_BACK_MIN = RJ45_TOP + BACK_CLEAR   # 27.4
Y_SPLIT = 6.5                        # front shell / back shell joint plane

# ---------------------------------------------------------------- helpers
def box(x0,x1,y0,y1,z0,z1):
    return Pos((x0+x1)/2,(y0+y1)/2,(z0+z1)/2)*Box(abs(x1-x0),abs(y1-y0),abs(z1-z0))
def cyl_y(x,z,d,y0,y1):   # cylinder along Y
    return Pos(x,(y0+y1)/2,z)*Rot(90,0,0)*Cylinder(d/2,abs(y1-y0))
def cyl_x(y,z,d,x0,x1):
    return Pos((x0+x1)/2,y,z)*Rot(0,90,0)*Cylinder(d/2,abs(x1-x0))
def cyl_z(x,y,d,z0,z1):
    return Pos(x,y,(z0+z1)/2)*Cylinder(d/2,abs(z1-z0))
def rrect_y(w,h,r,y0,y1,xc=0,zc=0):  # rounded rect prism along Y
    sk = Plane.XZ.offset(-y0) * RectangleRounded(w,h,min(r,min(w,h)/2-0.01))
    p = extrude(sk, amount=-(y1-y0)) if False else None
    s = Pos(xc,0,zc)*extrude(Plane.XZ.offset(-y0)*RectangleRounded(w,h,min(r,min(w,h)/2-0.01)), amount=-(y1-y0))
    # Plane.XZ normal is -Y; offset(-y0) puts plane at Y=y0; extrude negative amount goes +Y
    return s

def se_face(A,B,n,y,dz=0.0,N=72,xs=0.0):
    pts=[]
    for i in range(N):
        t=2*math.pi*i/N; c,s=math.cos(t),math.sin(t)
        x=A*math.copysign(abs(c)**(2/n),c)+xs; z=B*math.copysign(abs(s)**(2/n),s)+dz
        pts.append((x,y,z))
    return Face(Wire([Spline(*pts,periodic=True)]))

class LoftBody:
    """Body = loft of superellipse sections along Y. sections: list of (y, A, B, n, dz)."""
    def __init__(self, sections):
        self.sections = sections
    def solid(self, d=0.0):
        ys=[s[0] for s in self.sections]; y0,y1=min(ys),max(ys)
        faces=[]
        for (y,A,B,n,dz) in self.sections:
            yy = min(max(y, y0+d), y1-d)
            faces.append(se_face(A-d,B-d,n,yy,dz))
        # drop duplicate y after clamping
        out=[];last=None
        for f,(y,*_) in zip(faces,self.sections):
            yy=f.center().Y
            if last is not None and abs(yy-last)<0.05: continue
            out.append(f); last=yy
        return loft(out)

class RoundBoxBody:
    """Rounded box: XZ rounded rect (W,H,R) from y0 to y1, all front/back edges filleted fr/fb."""
    def __init__(self, W,H,R,y0,y1,fr,fb,zc=0.0):
        self.W,self.H,self.R,self.y0,self.y1,self.fr,self.fb,self.zc=W,H,R,y0,y1,fr,fb,zc
    def solid(self,d=0.0):
        W,H,R=self.W-2*d,self.H-2*d,max(self.R-d,0.5)
        y0,y1=self.y0+d,self.y1-d
        s=rrect_y(W,H,R,y0,y1,0,self.zc)
        fr,fb=max(self.fr-d,0.3),max(self.fb-d,0.3)
        try:
            ef=s.edges().filter_by_position(Axis.Y,y0-0.01,y0+0.01)
            s=fillet(ef,fr)
            eb=s.edges().filter_by_position(Axis.Y,y1-0.01,y1+0.01)
            s=fillet(eb,fb)
        except Exception as ex:
            print("fillet fail",ex)
        return s

# ---------------------------------------------------------------- hardware (module coords; translate by (0,0,dz))
def hardware(dz=0.0, speaker=None, plug_port="uart"):
    """Returns dict name -> Part of the real components + keep-outs, positioned in the robot."""
    H={}
    H["display"] = rrect_y(DISP_W,DISP_H,DISP_R,0,DISP_T)
    bp=BACKPLATE
    H["display_backplate"] = box(bp["xc"]-bp["w"]/2,bp["xc"]+bp["w"]/2,DISP_T,DISP_T+bp["t"],-bp["h"]/2,bp["h"]/2)
    H["display_adapter"] = box(ADAPTER["x0"],ADAPTER["x1"],DISP_T,DISP_T+ADAPTER["t"],-ADAPTER["h"]/2,ADAPTER["h"]/2)
    cs=[]
    for sx in (-1,1):
        for sz in (-1,1):
            cs.append(cyl_y(sx*CORNER_HOLES[0]/2,sz*CORNER_HOLES[1]/2,CORNER_SO_D,DISP_T,DISP_T+CORNER_SO_L))
    H["display_corner_standoffs"]=Part(Compound(cs).wrapped) if False else cs[0]+cs[1]+cs[2]+cs[3]
    ps=[cyl_y(x,sz*PI_HOLES_Z,PI_SO_D,DISP_T,DISP_T+PI_SO_L) for x in PI_HOLES_X for sz in (-1,1)]
    H["display_pi_standoffs"]=ps[0]+ps[1]+ps[2]+ps[3]
    H["p4_pcb"]=box(-PCB_W/2,PCB_W/2,PCB_Y0,PCB_Y1,-PCB_H/2,PCB_H/2)
    for k,(bx0,bx1,bz0,bz1,h) in P4_PARTS.items():
        x0,z0=bxz(bx0,bz0); x1,z1=bxz(bx1,bz1)
        H["p4_"+k]=box(min(x0,x1),max(x0,x1),PCB_Y1,PCB_Y1+h,min(z0,z1),max(z0,z1))
    mx,mz=bxz(*MIC_BXZ)
    H["p4_mic"]=box(mx-1.75,mx+1.75,PCB_Y1,PCB_Y1+1.1,mz-1.35,mz+1.35)
    # display FPC fold: from adapter, around the board's USB-C edge, to the FPC connector
    H["keepout_fpc_fold"]=box(-16.0,0.0,DISP_T+0.2,PCB_Y1+3.0,-31.8,-PCB_H/2-0.3)
    # USB-C plug keep-out (90-degree plug) on the chosen port
    px,_=bxz(USBC_BX[plug_port],56)
    yc=PCB_Y1+USBC_ZC
    zf=-PCB_H/2-USBC_OVERHANG
    H["keepout_usbc_plug"]=box(px-PLUG["w"]/2,px+PLUG["w"]/2,yc-PLUG["t"]/2,yc+PLUG["t"]/2,zf-PLUG["h"],zf)
    if speaker:
        H["speaker"]=speaker
    return {k:(Pos(0,0,dz)*v) for k,v in H.items()}

def speaker_side(dz=0.0, x_face=50.8, z0=-6.0, y0=7.0):
    """Speaker standing on edge beside the board's BOOT edge, firing +X (robot's right side)."""
    return box(x_face-SPK_T, x_face, y0, y0+SPK_W, z0, z0+SPK_L)

def speaker_front(xc, zc, y0):
    """Speaker lying behind the front wall, firing -Y (forward). 30 wide (X) x 20 tall (Z)."""
    return box(xc-SPK_L/2, xc+SPK_L/2, y0, y0+SPK_T, zc-SPK_W/2, zc+SPK_W/2)

# ---------------------------------------------------------------- common shell features
def slab_y(y0,y1,big=400):
    return box(-big,big,y0,y1,-big,big)

def window_cut(dz, depth=(-10, 0.2)):
    return rrect_y(WIN_W,WIN_H,WIN_R,depth[0],depth[1],0,dz)

def display_pocket(dz, y1):
    return rrect_y(DISP_W+2*CLR,DISP_H+2*CLR,DISP_R+CLR,-0.01,y1,0,dz)

def display_frame(dz, y1, t=2.0):
    return rrect_y(DISP_W+2*CLR+2*t,DISP_H+2*CLR+2*t,DISP_R+CLR+t,0,y1,0,dz) - display_pocket(dz,y1+1)

def clamp_posts(body_outer, dz, y_tip=DISP_T+CORNER_SO_L, d=5.6, boss_d=8.4, screw_len=25, engage=3.0, keep_clear=None):
    """Back-shell posts at the display's 4 corner M2.5 threads. Returns (posts, holes, info).
    Screw tip ends `engage` mm inside the corner standoff; head seat = y_tip - engage + screw_len."""
    posts=None; holes=None; info=[]
    seat = y_tip - engage + screw_len
    for sx in (-1,1):
        for sz in (-1,1):
            x=sx*CORNER_HOLES[0]/2; z=dz+sz*CORNER_HOLES[1]/2
            hits=body_outer.find_intersection_points(Axis((x,-100,z),(0,1,0)))
            yb=max(p[0].Y for p in hits)
            p=cyl_y(x,z,d,y_tip,seat-1.0)+cyl_y(x,z,boss_d,seat-1.0,max(yb,seat)+0.01)
            h=cyl_y(x,z,M25_CLR,y_tip-1,seat+1)+cyl_y(x,z,M25_HEAD,seat,max(yb,seat)+5)
            posts=p if posts is None else posts+p
            holes=h if holes is None else holes+h
            info.append(dict(x=round(x,2),z=round(z,2),outer_surface_y=round(yb,2),head_seat_y=round(seat,2),
                             head_recess=round(yb-seat,2)))
    return posts,holes,info

def mic_tube(dz, y_back, od=4.4, bore=1.8, gap=0.6):
    mx,mz=bxz(*MIC_BXZ); mz+=dz
    y_tip=PCB_Y1+1.1+gap
    t=cyl_y(mx,mz,od,y_tip,y_back)
    h=cyl_y(mx,mz,bore,y_tip-1,y_back+20)
    return t,h

def peg(d=PEG_D,l=PEG_L):
    return Cylinder(d/2,l,align=(Align.CENTER,Align.CENTER,Align.MIN))

# ---------------------------------------------------------------- checks
def clearance_report(parts, hw, skip=()):
    """For every (shell part, component) pair: min distance (0 => touching/intersecting) and overlap volume."""
    rows=[]
    for pn,p in parts.items():
        for hn,h in hw.items():
            if (pn,hn) in skip: continue
            try:
                inter=(p & h)
                vol=inter.volume if inter is not None else 0.0
            except Exception:
                vol=float('nan')
            dist=0.0 if vol>1e-3 else p.distance_to(h)
            rows.append(dict(part=pn,component=hn,min_clearance_mm=round(dist,3),overlap_mm3=round(vol,3)))
    return rows

def component_internal_report(hw):
    rows=[]
    names=list(hw)
    for i,a in enumerate(names):
        for b in names[i+1:]:
            try:
                v=(hw[a]&hw[b]).volume
            except Exception: v=0
            if v>0.5: rows.append((a,b,round(v,2)))
    return rows

# ---------------------------------------------------------------- export
BED=256.0
def print_orient(shape, orient):
    """orient: 'front_down' (front -Y face on bed), 'back_down' (+Y on bed), 'bottom_down' (-Z on bed),
    'top_down', 'right_down','left_down', or a (rx,ry,rz) tuple."""
    R={'front_down':Rot(90,0,0),'back_down':Rot(-90,0,0),'bottom_down':Rot(0,0,0),'top_down':Rot(180,0,0),
       'right_down':Rot(0,-90,0),'left_down':Rot(0,90,0)}
    r=R[orient] if isinstance(orient,str) else Rot(*orient)
    s=r*shape
    bb=s.bounding_box()
    return Pos(-(bb.min.X+bb.max.X)/2,-(bb.min.Y+bb.max.Y)/2,-bb.min.Z)*s

def export_parts(outdir, parts_meta):
    """parts_meta: list of dict(name, shape, color('white'|'bronze'), orient, supports, qty)."""
    os.makedirs(outdir+"/step",exist_ok=True); os.makedirs(outdir+"/stl",exist_ok=True)
    rows=[]
    for m in parts_meta:
        export_step(Compound(m["shape"].solids()), f"{outdir}/step/{m['name']}.step")
        po=print_orient(m["print_shape"],(0,0,0)) if "print_shape" in m else print_orient(m["shape"],m["orient"])
        export_stl(po, f"{outdir}/stl/{m['name']}.stl", tolerance=0.02, angular_tolerance=0.15)
        _,_,sz=tight_bb(po)
        class _B: pass
        bb=_B(); bb.size=_B(); bb.size.X,bb.size.Y,bb.size.Z=[float(v) for v in sz]
        fits= bool(bb.size.X<=BED and bb.size.Y<=BED and bb.size.Z<=BED)
        rows.append(dict(name=m["name"],color=m["color"],qty=m.get("qty",1),orient=m["orient"] if isinstance(m["orient"],str) else str(m["orient"]),
                         supports=m.get("supports","none"),
                         print_bbox=[round(bb.size.X,1),round(bb.size.Y,1),round(bb.size.Z,1)],fits_P1S=fits,
                         volume_cm3=round(m["shape"].volume/1000,1)))
    return rows

def _mesh_of(path):
    import trimesh
    return trimesh.load(path, force='mesh')

def write_3mf(path, items):
    """items: list of (name, trimesh mesh already positioned on plate). Minimal 3MF core spec."""
    objs=[];build=[]
    for i,(name,m) in enumerate(items,1):
        v="".join(f'<vertex x="{a:.4f}" y="{b:.4f}" z="{c:.4f}"/>' for a,b,c in m.vertices)
        t="".join(f'<triangle v1="{a}" v2="{b}" v3="{c}"/>' for a,b,c in m.faces)
        objs.append(f'<object id="{i}" name="{name}" type="model"><mesh><vertices>{v}</vertices><triangles>{t}</triangles></mesh></object>')
        build.append(f'<item objectid="{i}"/>')
    model=('<?xml version="1.0" encoding="UTF-8"?><model unit="millimeter" xml:lang="en-US" '
           'xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02"><resources>'+"".join(objs)+
           '</resources><build>'+"".join(build)+'</build></model>')
    ct=('<?xml version="1.0" encoding="UTF-8"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
        '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
        '<Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/></Types>')
    rels=('<?xml version="1.0" encoding="UTF-8"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
          '<Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>')
    with zipfile.ZipFile(path,'w',zipfile.ZIP_DEFLATED) as z:
        z.writestr('[Content_Types].xml',ct); z.writestr('_rels/.rels',rels); z.writestr('3D/3dmodel.model',model)

def pack_plates(outdir, rows, color, gap=6.0, margin=5.0):
    """Shelf-pack the print-oriented STLs of one color onto 256x256 plates; write 3MF per plate."""
    import trimesh
    meshes=[]
    for r in rows:
        if r["color"]!=color: continue
        for q in range(r["qty"]):
            m=_mesh_of(f"{outdir}/stl/{r['name']}.stl")
            meshes.append((r["name"]+(f"_{q+1}" if r["qty"]>1 else ""),m))
    meshes.sort(key=lambda t:-(t[1].bounds[1][1]-t[1].bounds[0][1]))
    plates=[[]]; x=margin; y=margin; rowh=0
    for name,m in meshes:
        w=m.bounds[1][0]-m.bounds[0][0]; d=m.bounds[1][1]-m.bounds[0][1]
        if x+w>BED-margin+1e-6:
            x=margin; y+=rowh+gap; rowh=0
        if y+d>BED-margin+1e-6:
            plates.append([]); x=margin; y=margin; rowh=0
        mm=m.copy(); mm.apply_translation([x-m.bounds[0][0], y-m.bounds[0][1], -m.bounds[0][2]])
        plates[-1].append((name,mm)); x+=w+gap; rowh=max(rowh,d)
    files=[]
    concept=os.path.basename(outdir.rstrip('/'))
    for i,p in enumerate(plates,1):
        if not p: continue
        fn=f"{outdir}/{concept}_{color}_plate{i}.3mf"
        write_3mf(fn,p); files.append(fn)
    return files

# ---------------------------------------------------------------- rendering (numpy painter's algorithm via matplotlib)
COLORS={'white':(0.93,0.93,0.91),'bronze':(0.66,0.45,0.25),'display':(0.12,0.12,0.14),'screen':(0.62,0.86,0.76),
        'pcb':(0.05,0.35,0.15),'metal':(0.75,0.75,0.78),'speaker':(0.25,0.25,0.3),'keepout':(0.9,0.3,0.3),'comp':(0.2,0.2,0.22)}

def tess(shape, tol=0.25):
    vs,fs=shape.tessellate(tol, 0.3)
    return np.array([(v.X,v.Y,v.Z) for v in vs]), np.array(fs)

def render(items, path, view=(-35,20), title="", size=(9,8), explode=None, alpha_map=None):
    """items: list of (shape, colorname or rgb). view=(azimuth deg around Z from -Y front, elevation)."""
    import matplotlib; matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.collections import PolyCollection
    az,el=map(math.radians,view)
    # camera: looks from direction d (pointing from object to camera)
    d=np.array([math.sin(az)*math.cos(el), -math.cos(az)*math.cos(el), math.sin(el)])
    up=np.array([0,0,1.0]); r=np.cross(up,d); r/=np.linalg.norm(r); u=np.cross(d,r)
    light=d*0.6+u*0.5+r*0.3; light/=np.linalg.norm(light)
    polys=[];cols=[];depth=[]
    for shape,c in items:
        if shape is None: continue
        rgb=np.array(COLORS[c] if isinstance(c,str) else c)
        V,F=tess(shape)
        if len(F)==0: continue
        T=V[F]
        n=np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]); nl=np.linalg.norm(n,axis=1); ok=nl>1e-9
        T=T[ok]; n=n[ok]/nl[ok,None]
        facing=(n@d)
        lam=np.clip(np.abs(n@light),0,1)
        shade=0.35+0.65*lam
        P2=np.stack([T@r,T@u],axis=-1)
        dep=(T@d).mean(axis=1)
        polys.append(P2); cols.append(np.clip(rgb[None,:]*shade[:,None],0,1)); depth.append(dep)
    P=np.concatenate(polys); C=np.concatenate(cols); D=np.concatenate(depth)
    o=np.argsort(D)
    fig,ax=plt.subplots(figsize=size,dpi=110)
    ax.add_collection(PolyCollection(P[o],facecolors=C[o],edgecolors=C[o],linewidths=0.15))
    mn=P.reshape(-1,2).min(0); mx=P.reshape(-1,2).max(0); pad=(mx-mn).max()*0.05
    ax.set_xlim(mn[0]-pad,mx[0]+pad); ax.set_ylim(mn[1]-pad,mx[1]+pad); ax.set_aspect('equal'); ax.axis('off')
    if title: ax.set_title(title,fontsize=11)
    fig.tight_layout(); fig.savefig(path,facecolor=(0.97,0.97,0.97)); plt.close(fig)

def render_section(items, path, plane='X', at=0.0, title=""):
    """Cross-section of solids: plane 'X' (YZ view) or 'Z' (XY view, top-down)."""
    import matplotlib; matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.patches import Polygon
    fig,ax=plt.subplots(figsize=(9,8),dpi=110)
    allp=[]
    for shape,c,label in items:
        rgb=COLORS[c] if isinstance(c,str) else c
        thick=0.02
        cut = box(at-thick/2,at+thick/2,-500,500,-500,500) if plane=='X' else box(-500,500,-500,500,at-thick/2,at+thick/2)
        try:
            sec = shape & cut
        except Exception: continue
        if sec is None or sec.volume<1e-6: continue
        V,F=tess(sec,0.1)
        if len(F)==0: continue
        for f in F:
            tri=V[f]
            pts = tri[:,[1,2]] if plane=='X' else tri[:,[0,1]]
            ax.add_patch(Polygon(pts,closed=True,facecolor=rgb,edgecolor=rgb,linewidth=0.2))
            allp.append(pts)
    A=np.concatenate(allp); mn=A.min(0); mx=A.max(0); pad=(mx-mn).max()*0.06
    ax.set_xlim(mn[0]-pad,mx[0]+pad); ax.set_ylim(mn[1]-pad,mx[1]+pad); ax.set_aspect('equal')
    ax.grid(alpha=0.3); ax.set_xlabel('Y (depth, mm, front glass = 0)' if plane=='X' else 'X (mm)')
    ax.set_ylabel('Z (mm)' if plane=='X' else 'Y (depth, mm)')
    if plane=='Z': ax.invert_yaxis()
    ax.set_title(title,fontsize=10)
    fig.tight_layout(); fig.savefig(path); plt.close(fig)

HW_COLOR={'display':'display','display_backplate':'metal','display_adapter':'pcb','display_corner_standoffs':'metal',
          'display_pi_standoffs':'metal','p4_pcb':'pcb','speaker':'speaker'}
def hw_color(n):
    if n.startswith('keepout'): return 'keepout'
    return HW_COLOR.get(n,'comp' if n.startswith('p4_') else 'metal')

# ---------------------------------------------------------------- GPU-less EGL renderer (pyrender) - replaces painter version
def render(items, path, view=(-35,20), title="", size=(9,8), explode=None, alpha_map=None, px=1100):
    os.environ.setdefault("PYOPENGL_PLATFORM","egl")
    import trimesh, pyrender
    from PIL import Image, ImageDraw
    scene=pyrender.Scene(bg_color=[0.96,0.96,0.96,1.0], ambient_light=[0.18,0.18,0.18])
    allv=[]
    for shape,c in items:
        if shape is None: continue
        rgb=list(COLORS[c] if isinstance(c,str) else c)
        V,F=tess(shape,0.08)
        if len(F)==0: continue
        m=trimesh.Trimesh(V,F,process=True)
        try: m=trimesh.graph.smooth_shade(m, angle=math.radians(28))
        except Exception: pass
        mat=pyrender.MetallicRoughnessMaterial(baseColorFactor=rgb+[1.0], metallicFactor=0.25 if c=='bronze' else 0.0,
                                               roughnessFactor=0.55 if c=='bronze' else 0.8)
        scene.add(pyrender.Mesh.from_trimesh(m, material=mat, smooth=True))
        allv.append(V)
    A=np.concatenate(allv); ctr=(A.min(0)+A.max(0))/2; rad=np.linalg.norm(A.max(0)-A.min(0))/2
    az,el=map(math.radians,view)
    d=np.array([math.sin(az)*math.cos(el), -math.cos(az)*math.cos(el), math.sin(el)])
    up=np.array([0,0,1.0]); r=np.cross(up,d); r/=np.linalg.norm(r); u=np.cross(d,r)
    def pose(dirv, dist):
        T=np.eye(4); T[:3,0]=r; T[:3,1]=u; T[:3,2]=dirv; T[:3,3]=ctr+dirv*dist; return T
    W=px; H=int(px*size[1]/size[0])
    cam=pyrender.OrthographicCamera(xmag=rad*1.08*max(1,W/H), ymag=rad*1.08*max(1,H/W)*(H/W if W>H else 1), znear=1, zfar=rad*10)
    cam=pyrender.OrthographicCamera(xmag=rad*1.05*W/H, ymag=rad*1.05, znear=1, zfar=rad*10)
    scene.add(cam, pose=pose(d, rad*4))
    for ld,inten in [((d*0.6+u*0.7+r*0.4),9.0),((d*0.6-r*0.8+u*0.1),4.0),((-d*0.4+u*1.0),3.0)]:
        ld=np.array(ld); ld/=np.linalg.norm(ld)
        L=np.eye(4); zz=ld; xx=np.cross([0,0,1.0],zz) if abs(zz[2])<0.99 else np.array([1.0,0,0]); xx/=np.linalg.norm(xx); yy=np.cross(zz,xx)
        L[:3,0]=xx; L[:3,1]=yy; L[:3,2]=zz
        scene.add(pyrender.DirectionalLight(color=[1,1,1],intensity=inten), pose=L)
    rr=pyrender.OffscreenRenderer(W,H)
    col,_=rr.render(scene, flags=pyrender.RenderFlags.SHADOWS_DIRECTIONAL if False else 0)
    rr.delete()
    im=Image.fromarray(col)
    if title:
        dr=ImageDraw.Draw(im); dr.text((16,12),title,fill=(40,40,40))
    im.save(path)

# ---------------------------------------------------------------- painter renderer v2 (back-face culling + subdivision); final definition
def render(items, path, view=(-35,20), title="", size=(9,8), explode=None, alpha_map=None, px=None, max_edge=2.5):
    import matplotlib; matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.collections import PolyCollection
    import trimesh
    az,el=map(math.radians,view)
    d=np.array([math.sin(az)*math.cos(el), -math.cos(az)*math.cos(el), math.sin(el)])
    up=np.array([0,0,1.0]); r=np.cross(up,d); r/=np.linalg.norm(r); u=np.cross(d,r)
    L1=d*0.55+u*0.65+r*0.5; L1/=np.linalg.norm(L1)
    L2=d*0.6-r*0.8; L2/=np.linalg.norm(L2)
    polys=[];cols=[];depth=[]
    for shape,c in items:
        if shape is None: continue
        rgb=np.array(COLORS[c] if isinstance(c,str) else c)
        V,F=tess(shape,0.1)
        if len(F)==0: continue
        try:
            V,F=trimesh.remesh.subdivide_to_size(V,F,max_edge=max_edge,max_iter=12)
        except Exception: pass
        T=V[F]
        n=np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]); nl=np.linalg.norm(n,axis=1); ok=nl>1e-12
        T=T[ok]; n=n[ok]/nl[ok,None]
        vis=(n@d)>-1e-6
        T=T[vis]; n=n[vis]
        lam=0.30+0.55*np.clip(n@L1,0,1)+0.25*np.clip(n@L2,0,1)
        spec=np.clip(n@((L1+d)/np.linalg.norm(L1+d)),0,1)**30*(0.35 if c=='bronze' else 0.12)
        col=np.clip(rgb[None,:]*lam[:,None]+spec[:,None],0,1)
        P2=np.stack([T@r,T@u],axis=-1)
        polys.append(P2); cols.append(col); depth.append((T@d).mean(axis=1))
    P=np.concatenate(polys); C=np.concatenate(cols); D=np.concatenate(depth)
    o=np.argsort(D)
    fig,ax=plt.subplots(figsize=size,dpi=120)
    ax.add_collection(PolyCollection(P[o],facecolors=C[o],edgecolors=C[o],linewidths=0.3,antialiaseds=False))
    mn=P.reshape(-1,2).min(0); mx=P.reshape(-1,2).max(0); pad=(mx-mn).max()*0.05
    ax.set_xlim(mn[0]-pad,mx[0]+pad); ax.set_ylim(mn[1]-pad,mx[1]+pad); ax.set_aspect('equal'); ax.axis('off')
    if title: ax.set_title(title,fontsize=11)
    fig.tight_layout(); fig.savefig(path,facecolor=(0.97,0.97,0.97)); plt.close(fig)

def finalize(out, concept, white, bronze, meta, hw, screen, explode, sections, overall_extra=None, notes=None, view=(32,18)):
    """Exports + renders + fit report. explode: dict partname -> (dx,dy,dz); sections: list of (plane, at, title)."""
    prows=export_parts(out, meta)
    plates={c:pack_plates(out,prows,c) for c in ("white","bronze")}
    export_step(Compound([s for v in hw.values() for s in v.solids()]), f"{out}/step/{concept}_hardware_reference.step")
    os.makedirs(out+"/renders",exist_ok=True)
    asm=[(v,'white') for v in white.values()]+[(v,'bronze') for v in bronze.values()]+[(screen,'screen')]
    render(asm, f"{out}/renders/{concept}_assembled_34.png", view=view, title=f"Orvo {concept} - assembled (3/4 view)")
    render(asm, f"{out}/renders/{concept}_back_34.png", view=(180+view[0], view[1]), title=f"Orvo {concept} - back (3/4)")
    inside=[(v,'white') for k,v in white.items() if 'front' not in k]+[(hw[k],hw_color(k)) for k in hw if not k.startswith('keepout')]
    render(inside, f"{out}/renders/{concept}_inside_front_removed.png", view=(25,22), title=f"Orvo {concept} - inside (front shell + display hidden)")
    inside2=[(v,'white') for k,v in white.items() if 'front' not in k]+[(hw[k],hw_color(k)) for k in hw if not k.startswith('keepout') and not k.startswith('display')]
    render(inside2, f"{out}/renders/{concept}_inside_board_view.png", view=(15,10), title=f"Orvo {concept} - back shell with P4 board + speaker (display hidden)")
    ex=[]
    for k,v in {**white,**bronze}.items():
        off=explode.get(k,(0,0,0)); ex.append((Pos(*off)*v,'white' if k in white else 'bronze'))
    hoff=explode.get('_hardware',(0,-10,0))
    ex+=[(Pos(*hoff)*hw[k],hw_color(k)) for k in hw if not k.startswith('keepout')]
    ex.append((Pos(*explode.get(next(k for k in white if 'front' in k),(0,0,0)))*screen,'screen'))
    render(ex, f"{out}/renders/{concept}_exploded.png", view=(-50,14), title=f"Orvo {concept} - exploded", size=(11,8))
    sec_items=[(v,'white',k) for k,v in white.items()]+[(v,'bronze',k) for k,v in bronze.items()]+[(hw[k],hw_color(k),k) for k in hw]
    secfiles=[]
    for plane,at,title in sections:
        fn=f"{out}/renders/{concept}_section_{plane}{at:+.0f}.png"
        render_section(sec_items, fn, plane, at, title); secfiles.append(fn)
    rows=clearance_report(white, hw)
    acc=clearance_report({k:v for k,v in bronze.items() if '_pin' not in k}, hw)
    peg_rows=[]
    for n,s in bronze.items():
        for wn,w in white.items():
            try: v=(s&w).volume if s.distance_to(w)<0.05 else 0.0
            except Exception: v=float('nan')
            if v>0.01: peg_rows.append(dict(accent=n,shell=wn,overlap_mm3=round(v,3)))
    ws=list(white.items()); shell_pairs=[]
    for i in range(len(ws)):
        for j in range(i+1,len(ws)):
            try: v=(ws[i][1]&ws[j][1]).volume
            except Exception: v=float('nan')
            shell_pairs.append(dict(a=ws[i][0],b=ws[j][0],overlap_mm3=round(v,3)))
    allparts=list(white.values())+list(bronze.values())
    mns=[];mxs=[]
    for sh in allparts:
        a,b,_=tight_bb(sh); mns.append(a); mxs.append(b)
    sz=np.max(mxs,0)-np.min(mns,0)
    overall=dict(total_W=round(float(sz[0]),1),total_H=round(float(sz[2]),1),total_D=round(float(sz[1]),1))
    if overall_extra: overall.update(overall_extra)
    rep=dict(concept=concept, overall_mm=overall, parts=prows, plates=plates,
             shell_vs_hardware=rows, accents_vs_hardware=acc, accents_overlapping_shells=peg_rows, shell_vs_shell=shell_pairs,
             hardware_self_overlaps=component_internal_report(hw), notes=notes or {})
    json.dump(rep, open(f"{out}/fit_report.json","w"), indent=1, default=float)
    # human summary
    lines=[f"# {concept} fit report", "", f"Overall: {json.dumps(overall)}", ""]
    if notes: lines += ["Notes: "+json.dumps(notes), ""]
    lines += ["## Parts (print orientation, bbox on P1S bed)", "| part | colour | qty | orientation | supports | bbox X x Y x Z | fits 256^3 |","|---|---|---|---|---|---|---|"]
    for r in prows: lines.append(f"| {r['name']} | {r['color']} | {r['qty']} | {r['orient']} | {r['supports']} | {r['print_bbox']} | {r['fits_P1S']} |")
    lines += ["", "## Shell vs hardware, tightest 15 (0.0 = intended seating contact or interference; see overlap)", "| shell | component | min clearance mm | overlap mm3 |","|---|---|---|---|"]
    for r in sorted(rows,key=lambda r:r["min_clearance_mm"])[:15]:
        lines.append(f"| {r['part']} | {r['component']} | {r['min_clearance_mm']} | {r['overlap_mm3']} |")
    lines += ["", "## Accents vs hardware, tightest 5", "| accent | component | min clearance mm | overlap mm3 |","|---|---|---|---|"]
    for r in sorted(acc,key=lambda r:r["min_clearance_mm"])[:5]:
        lines.append(f"| {r['part']} | {r['component']} | {r['min_clearance_mm']} | {r['overlap_mm3']} |")
    lines += ["", f"Accent/shell solid overlaps (should be none; pegs sit in 0.2 mm-clearance sockets): {peg_rows}",
              f"Shell/shell overlaps: {shell_pairs}", f"3MF plates: {plates}"]
    open(f"{out}/FIT_REPORT.md","w").write("\n".join(lines)+"\n")
    return rep

# ---------------------------------------------------------------- accent mounting helpers (flat seat + socket + printed pin)
def axis_rot(a):
    """Rotation (as Location) that maps +Z to unit vector a."""
    a=np.array(a,float); a/=np.linalg.norm(a)
    z=np.array([0,0,1.0]); v=np.cross(z,a); s=np.linalg.norm(v); c=float(z@a)
    if s<1e-9: return Rot(0,0,0) if c>0 else Rot(180,0,0)
    ang=math.degrees(math.atan2(s,c)); ax=v/s
    return Location((0,0,0),tuple(ax),ang) if False else Rotation(0,0,0)*_axis_angle(ax,ang)
def _axis_angle(ax,ang):
    from OCP.gp import gp_Trsf, gp_Ax1, gp_Pnt, gp_Dir
    t=gp_Trsf(); t.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(*ax)),math.radians(ang))
    return Location(t)
def along(a, p, shape):
    """Place `shape` (built along +Z at origin) at point p with +Z mapped to a."""
    return Pos(*p)*axis_rot(a)*shape
def surface_hit(solid, origin, direction, which='max'):
    hits=solid.find_intersection_points(Axis(origin,direction))
    if not hits: return None
    d=np.array(direction,float)
    proj=[(np.array([h[0].X,h[0].Y,h[0].Z])@d, h[0]) for h in hits]
    proj.sort(key=lambda t:t[0])
    v=proj[-1][1] if which=='max' else proj[0][1]
    return np.array([v.X,v.Y,v.Z])
def seat_socket(p, a, seat_d, depth=0.8, pin_offsets=((0,0),), boss_d=7.0, boss_l=4.5, hole_l=5.0, perp=None):
    """Returns (cut, boss, seat_point). Seat plane is perpendicular to a, `depth` below the surface point p.
    pin_offsets: (u,v) offsets in the seat plane (u along `perp`)."""
    a=np.array(a,float); a/=np.linalg.norm(a)
    sp=np.array(p)-a*depth
    if perp is None:
        perp=np.cross(a,[0,1.0,0]) if abs(a[1])<0.9 else np.cross(a,[1.0,0,0])
    perp=np.array(perp,float); perp/=np.linalg.norm(perp); q=np.cross(a,perp)
    cut=along(a, sp, Cylinder(seat_d/2,40,align=(Align.CENTER,Align.CENTER,Align.MIN))) if seat_d else None
    boss=None
    for (u,v) in pin_offsets:
        c=sp+perp*u+q*v
        h=along(a, c, Pos(0,0,-hole_l)*Cylinder(PEG_HOLE/2,hole_l+20,align=(Align.CENTER,Align.CENTER,Align.MIN)))
        b=along(a, c, Pos(0,0,-boss_l-1.5)*Cylinder(boss_d/2,boss_l+1.5,align=(Align.CENTER,Align.CENTER,Align.MIN)))
        cut=h if cut is None else cut+h
        boss=b if boss is None else boss+b
    return cut, boss, sp
def pin_part(l=2*PEG_L-0.4):
    return Cylinder(PEG_D/2, l, align=(Align.CENTER,Align.CENTER,Align.MIN))

def tight_bb(shape):
    V,F=tess(shape,0.05)
    mn=V.min(0); mx=V.max(0)
    return mn,mx,mx-mn

# ---------------------------------------------------------------- robust tessellation + mesh-based sections (final definitions)
_TESS_CACHE={}
def tess(shape, tol=0.25):
    key=(id(shape),tol)
    if key in _TESS_CACHE: return _TESS_CACHE[key][1]
    try:
        vs,fs=shape.tessellate(tol, 0.3)
        out=(np.array([(v.X,v.Y,v.Z) for v in vs]), np.array(fs))
    except Exception:
        Vs=[];Fs=[];off=0
        for f in shape.faces():
            try:
                vs,fs=f.tessellate(tol,0.3)
            except Exception:
                continue
            Vs+= [(v.X,v.Y,v.Z) for v in vs]; Fs+=[(a+off,b+off,c+off) for a,b,c in fs]; off+=len(vs)
        out=(np.array(Vs),np.array(Fs))
    _TESS_CACHE[key]=(shape,out)   # keep a reference so id() cannot be reused
    return out

def render_section(items, path, plane='X', at=0.0, title=""):
    import matplotlib; matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.patches import PathPatch
    from matplotlib.path import Path as MPath
    import trimesh
    fig,ax=plt.subplots(figsize=(9,8),dpi=110)
    allp=[]
    normal=[1,0,0] if plane=='X' else [0,0,1]
    origin=[at,0,0] if plane=='X' else [0,0,at]
    for shape,c,label in items:
        rgb=COLORS[c] if isinstance(c,str) else c
        V,F=tess(shape,0.08)
        if len(F)==0: continue
        m=trimesh.Trimesh(V,F,process=True)
        try:
            sec=m.section(plane_origin=origin, plane_normal=normal)
        except Exception: sec=None
        if sec is None: continue
        verts=[];codes=[]
        for ent in sec.discrete:
            pts=ent[:,[1,2]] if plane=='X' else ent[:,[0,1]]
            if len(pts)<3: continue
            verts+=list(pts)+[pts[0]]; codes+=[MPath.MOVETO]+[MPath.LINETO]*(len(pts)-1)+[MPath.CLOSEPOLY]
            allp.append(pts)
        if verts:
            ax.add_patch(PathPatch(MPath(verts,codes),facecolor=rgb,edgecolor=(0.2,0.2,0.2),linewidth=0.4,fill=True))
    A=np.concatenate(allp); mn=A.min(0); mx=A.max(0); pad=(mx-mn).max()*0.06
    ax.set_xlim(mn[0]-pad,mx[0]+pad); ax.set_ylim(mn[1]-pad,mx[1]+pad); ax.set_aspect('equal')
    ax.grid(alpha=0.3); ax.set_xlabel('Y (depth, mm, front glass = 0)' if plane=='X' else 'X (mm)')
    ax.set_ylabel('Z (mm)' if plane=='X' else 'Y (depth, mm)')
    if plane=='Z': ax.invert_yaxis()
    ax.set_title(title+"\n(white = shell, bronze = accents, black/grey = display & parts, green = PCB, red = keep-outs)",fontsize=9)
    fig.tight_layout(); fig.savefig(path); plt.close(fig)

def offset_se_face(A,B,n,y,zc,dl,N=64):
    """True 2D inward offset (by dl) of a superellipse, resampled on the same polar rays."""
    from shapely.geometry import Polygon, LineString
    M=720; t=np.linspace(0,2*np.pi,M,endpoint=False); c,s_=np.cos(t),np.sin(t)
    P=np.c_[A*np.sign(c)*np.abs(c)**(2/n), B*np.sign(s_)*np.abs(s_)**(2/n)]
    poly=Polygon(P).buffer(-dl, join_style=1, resolution=32)
    pts=[]
    for i in range(N):
        tt=2*math.pi*i/N; cc,ss=math.cos(tt),math.sin(tt)
        ox=A*math.copysign(abs(cc)**(2/n),cc); oz=B*math.copysign(abs(ss)**(2/n),ss)
        L=LineString([(0,0),(ox*1.01,oz*1.01)]); h=L.intersection(poly.exterior)
        if h.geom_type=='Point': x,z=h.x,h.y
        else:
            g=list(h.geoms) if hasattr(h,'geoms') else []
            g=max(g,key=lambda q:q.x**2+q.y**2); x,z=g.x,g.y
        pts.append((x,y,z+zc))
    return Face(Wire([Spline(*pts,periodic=True)]))

class SmoothLoftBody:
    """Superellipse sections whose A, B, n, zc vary smoothly (PCHIP) with depth y; lofted through `nst` stations.
    solid(d) samples the SAME profile shrunk by d at stations in [y0+d, y1-d] -> robust, near-uniform walls."""
    def __init__(self, keys, nst=22, npts=64):
        from scipy.interpolate import PchipInterpolator
        k=np.array(keys,float); self.y0,self.y1=k[0,0],k[-1,0]
        self.f=[PchipInterpolator(k[:,0],k[:,i]) for i in (1,2,3,4)]
        self.nst=nst; self.npts=npts; self._cache={}
    def prof(self,y): return [float(f(y)) for f in self.f]
    def solid(self,d=0.0):
        d=round(d,3)
        if d in self._cache: return self._cache[d]
        ys=np.linspace(self.y0+d,self.y1-d,self.nst)
        # cluster stations toward the ends (where curvature changes fastest)
        t=np.linspace(0,1,self.nst); t=0.5-0.5*np.cos(np.pi*t)
        ys=self.y0+d+(self.y1-self.y0-2*d)*t
        faces=[]
        def inner_curve(fi):
            yd=np.linspace(self.y0,self.y1,1200); r=fi(yd); rp=fi.derivative()(yd)
            nrm=np.sqrt(1+rp**2); yi=yd+d*rp/nrm; ri=r-d/nrm
            o=np.argsort(yi); return yi[o], ri[o]
        if d>0:
            yA,rA=inner_curve(self.f[0]); yB,rB=inner_curve(self.f[1])
        for y in ys:
            yy=min(max(y,self.y0),self.y1)
            A,B,n,zc=self.prof(yy)
            if d>0:
                dl=max(A-float(np.interp(y,yA,rA)), B-float(np.interp(y,yB,rB)), d)
                faces.append(offset_se_face(A,B,n,y,zc,dl,N=self.npts))
            else:
                faces.append(se_face(A,B,n,y,zc,N=self.npts))
        s=loft(faces)
        self._cache[d]=s
        return s

def auto_posts(outer, dz, prefer=(25,20,16), max_proud=1.0):
    """Clamp posts into the display's 4 corner M2.5 threads (3 mm engagement), screw length chosen per post.
    Bottom-left post (next to the RJ45) needs its head boss above the RJ45 -> M2.5x25 there."""
    posts=None; holes=None; info=[]
    tip=DISP_T+CORNER_SO_L
    for sx in (-1,1):
        for sz in (-1,1):
            x=sx*CORNER_HOLES[0]/2; z=dz+sz*CORNER_HOLES[1]/2
            yb=float(surface_hit(outer,(x,-100,z),(0,1,0))[1])
            cands=[L for L in prefer if tip-3.0+L<=yb+max_proud]
            if (sx,sz)==(-1,-1): cands=[L for L in cands if tip-3.0+L-1.0>=RJ45_TOP+0.5] or [25]
            L=cands[0] if cands else min(prefer)
            seat=tip-3.0+L
            p=cyl_y(x,z,5.6,tip,seat-1.0)+cyl_y(x,z,8.4,seat-1.0,max(yb,seat)+0.01)
            h=cyl_y(x,z,M25_CLR,tip-1,seat+1)+cyl_y(x,z,M25_HEAD,seat,max(yb,seat)+8)
            posts=p if posts is None else posts+p; holes=h if holes is None else holes+h
            info.append(dict(x=x,z=round(z,2),screw=f"M2.5x{L}",outer_surface_y=round(yb,2),head_seat_y=round(seat,2),
                             head_recess=round(yb-seat,2)))
    return posts,holes,info

def halfspace(p0, normal_out, d=0.0, big=600):
    """Solid region on the side opposite to normal_out of the plane through p0 (shifted inward by d)."""
    n=np.array(normal_out,float); n/=np.linalg.norm(n)
    B=box(-big/2,big/2,-big/2,big/2,0,big)          # region z>=0
    return Pos(*(np.array(p0)-n*d))*axis_rot(-n)*B
