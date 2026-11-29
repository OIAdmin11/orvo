"""TV v3 renders with Waveshare's real board STEP in place: exploded, inside (back wall removed), sections, fit overview."""
import sys, os
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE+"/../lib"); sys.path.insert(0, HERE)
import build_tv_v3 as B
from orvo_common import *
from load_board import board_solids
from PIL import Image
S=board_solids(); R=HERE+"/renders/"
COLORS['spkr']=(0.15,0.15,0.17); COLORS['white_conn']=(0.92,0.9,0.82)
def groups(sel=None):
    g={'display':[], 'pcb':[], 'metal':[], 'comp':[]}
    for i,s in enumerate(S):
        if sel and not sel(s): continue
        if s.volume<0.05: continue
        c='display' if i in (0,1) else 'pcb' if i==4 else 'metal' if i in (1216,1217,1218,1219) else 'comp'
        g[c].append(s)
    return {k:Compound(v) for k,v in g.items() if v}
G=groups()
H=B.HW; scr=B.screws()
white=B.white; bronze=B.bronze
spk=H["speaker"]
# ---------------- exploded (front 3/4)
off={"tv3_bezel":(0,-62,0),"tv3_front_shell":(0,-40,0),"tv3_back_shell":(0,30,0),"tv3_dial":(-22,30,0),
     "tv3_foot_L":(0,30,-22),"tv3_foot_R":(0,30,-22),"tv3_power_pin":(0,30,16)}
ex=[(Pos(*off[k])*v,'white' if k in white else 'bronze') for k,v in {**white,**bronze}.items()]
ex+=[(Pos(0,-14,0)*G[c],c) for c in G]
ex+=[(Pos(0,-40,0)*B.screen,'screen')]
ex+=[(Pos(0,30,0)*spk,'spkr'),(Pos(0,52,0)*scr,'metal')]
render(ex, R+"tv3_exploded.png", view=(-48,16), title="Orvo TV v3 - exploded: bezel, front shell, Waveshare 4.3\" board (STEP), back shell + speaker, 8 x M2.5 screws", size=(11,8))
# ---------------- inside: back wall removed, seen from the back
cut_back = B.back & slab_y(-50, 18.0)
ins=[(cut_back,'white'),(B.front,'white')]+[(G[c],c) for c in G]+[(spk,'spkr'),(scr,'metal'),
     (H["keepout_spk_plug"],'keepout'),(H["keepout_spk_lead"],'keepout'),(H["keepout_plug_uart"],'keepout'),(H["keepout_plug_otg"],'keepout'),
     (B.power_pin,'bronze')]
render(ins, R+"tv3_inside_real_board.png", view=(200,32), title="TV v3 inside (back wall cut away at Y 18): posts on the 4 standoffs, mic tubes, button guides, speaker + lead path (red), both USB-C plugs (red)")
# ---------------- sections (board solids near each plane only)
def near(plane,at,pad=0.6):
    def f(s):
        b=s.bounding_box()
        return (b.min.X-pad<=at<=b.max.X+pad) if plane=='X' else (b.min.Z-pad<=at<=b.max.Z+pad)
    return f
def sec(plane,at,fn,title):
    g=groups(near(plane,at))
    items=[(v,'white',k) for k,v in white.items()]+[(v,'bronze',k) for k,v in bronze.items()]+[(g[c],c,c) for c in g]
    items+=[(spk,'spkr','spk'),(scr,'metal','screws')]+[(H[k],'keepout',k) for k in H if k.startswith('keepout') and k!="keepout_speaker_max"]
    render_section(items, R+fn, plane, at, title)
    return R+fn
fs=[]
fs.append(sec('X',48.25,"tv3_section_X+48_posts.png","Section X=+48.25: right posts seated on the board's M2.5 standoffs (tip Y 11.15) and the M2.5x14 board screws"))
fs.append(sec('Z',25.0,"tv3_section_Z+25_posts.png","Section Z=+25 (top-down): board posts X -43.75 / +48.25 on the standoffs, shell screws X +/-60 into the front frame"))
fs.append(sec('Z',8.6,"tv3_section_Z+8.6_usb_uart.png","Section Z=+8.6 (top-down): USB TO UART receptacle -> 13 x 8 opening, red = 12 x 7 right-angle plug overmold"))
fs.append(sec('X',42.3,"tv3_section_X+42.3_mics.png","Section X=+42.3: MIC1 / MIC2 acoustic tubes (bore 1.8) from the back wall to 0.4 mm above each mic"))
fs.append(sec('X',-26.01,"tv3_section_X-26_power.png","Section X=-26.0: POWER push-pin through the top wall onto the side-push switch nub; speaker pocket on the back wall"))
fs.append(sec('X',30.0,"tv3_section_X+30_spk_lead.png","Section X=+30: speaker plug (enters the GH1.25 header from below) + lead path (red) to the speaker"))
# ---------------- composite
ims=[Image.open(f).convert('RGB') for f in [R+"tv3_inside_real_board.png"]+fs[:5]]
w=max(i.width for i in ims); h=max(i.height for i in ims)
C=Image.new('RGB',(3*w,2*h),'white')
for k,i in enumerate(ims): C.paste(i,((k%3)*w,(k//3)*h))
C.save(R+"tv3_FIT_overview.png"); print("ok")
