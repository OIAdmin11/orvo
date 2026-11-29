"""v2.1: renders that show the three fixes with Waveshare's real board STEP model in place."""
import sys, os
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import build_tv as B
from orvo_common import *
from OCP.gp import gp_Trsf
from OCP.TopLoc import TopLoc_Location
from PIL import Image, ImageDraw, ImageFont
a=import_step(HERE+"/../refs/p4-mech/P4-DEV-KIT-20250427.stp")
T=gp_Trsf(); T.SetValues(-1,0,0,42.5, 0,0,1,PCB_Y1, 0,1,0,-28.0+B.DZ)
loc=Location(TopLoc_Location(T))
S=[loc*s for s in a.solids()]
pcb=[s for s in S if s.bounding_box().size.X>80]; comps=[s for s in S if s.bounding_box().size.X<=80]
board_pcb=Compound(pcb); board_comp=Compound(comps)
hw=B.hw; R=HERE+"/renders/"
screws=None
for (hbx,hbz) in P4_HOLES:
    hx,hz=bxz(hbx,hbz)
    sc=cyl_y(hx,hz,2.4,B.P4_SEAT_Y-B.P4_SCREW_L,B.P4_SEAT_Y)+cyl_y(hx,hz,4.5,B.P4_SEAT_Y,B.P4_SEAT_Y+1.8)
    screws=sc if screws is None else screws+sc
sec=[(B.back,'white','back'),(B.front,'white','front'),(board_pcb,'pcb','pcb'),(board_comp,'comp','comp'),
     (hw['display'],'display','d'),(hw['display_pi_standoffs'],'metal','ps'),(hw['speaker'],'speaker','spk'),
     (hw['keepout_spk_lead'],'keepout','lead'),(hw['keepout_usbc_plug'],'keepout','plug'),(screws,'metal','screws'),
     (B.feet[0],'bronze','fl'),(B.feet[1],'bronze','fr')]
px,_=bxz(USBC_BX['uart'],56)
render_section(sec, R+"tv_v21_section_X+31_usbc.png", 'X', px, f"v2.1 section X={px:.1f}: USB TO UART port centred in the 13 x 8 cable slot (red = 12 x 7 plug overmold)")
render_section(sec, R+"tv_v21_section_X+39_posts.png", 'X', 39.0, "v2.1 section X=+39: board on the new posts (holes bx 3.5) + M2.5x20 into the display's Pi standoffs")
render_section(sec, R+"tv_v21_section_Z+25_posts_lead.png", 'Z', 24.5, "v2.1 section Z=+24.5 (top-down): P4 posts at X +39 / -19, speaker-lead channel (red) at X 42.7-47")
render_section(sec, R+"tv_v21_section_X+45_spk_lead.png", 'X', 45.0, "v2.1 section X=+45: speaker lead exit (red, 4.3 x 3 mm) out of the speaker's top end, stop moved under the clamp post")
inside=[(B.back,'white'),(board_pcb,'pcb'),(board_comp,'comp'),(hw['speaker'],'speaker'),
        (hw['keepout_spk_lead'],'keepout'),(hw['keepout_usbc_plug'],'keepout'),(screws,'metal')]
render(inside, R+"tv_v21_inside_real_board.png", view=(15,10), title="Orvo tv v2.1 - back shell + Waveshare STEP board on 4 posts, speaker lead path + USB-C plug (red)")
render([(B.back,'white'),(B.feet[0],'bronze'),(B.feet[1],'bronze'),(board_pcb,'pcb'),(board_comp,'comp'),(hw['keepout_usbc_plug'],'keepout')],
       R+"tv_v21_bottom_usbc.png", view=(20,-35), title="Orvo tv v2.1 - from below: cable slot on the USB TO UART port, feet at X +/-46.5")
# composite
ims=[Image.open(R+f) for f in ("tv_v21_inside_real_board.png","tv_v21_section_Z+25_posts_lead.png","tv_v21_section_X+39_posts.png","tv_v21_section_X+45_spk_lead.png","tv_v21_section_X+31_usbc.png","tv_v21_bottom_usbc.png")]
w=max(i.width for i in ims); h=max(i.height for i in ims)
C=Image.new('RGB',(3*w,2*h),'white')
for k,i in enumerate(ims): C.paste(i.convert('RGB'),((k%3)*w,(k//3)*h))
C.save(R+"tv_v21_FIXES_overview.png"); print("ok")
