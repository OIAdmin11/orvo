"""Load Waveshare ESP32-P4-WIFI6-Touch-LCD-4.3 STEP, place it in Orvo robot coords, cache as BREP.
STEP frame: x = short axis (66.8), y = long axis (114.4, +y = USB-C end), z = 0 at glass front, -z = back.
Robot frame: X = right (seen from the front), Y = depth backward (glass front = 0), Z = up.
Mapping (proper rotation): X = y_s, Y = -z_s, Z = -x_s  -> USB-C end on the robot's right, 40-pin header at the bottom."""
import os, sys, time, pickle
from build123d import *
from OCP.gp import gp_Trsf
from OCP.TopLoc import TopLoc_Location
HERE=os.path.dirname(os.path.abspath(__file__))
STEP=os.environ.get("ORVO_BOARD_STEP", os.path.join(HERE, "board.stp"))  # Waveshare ESP32-P4-WIFI6-Touch-LCD-4.3 STEP from the Waveshare wiki
CACHE=HERE+"/.board_robot.brep"
def board_solids():
    if os.path.exists(CACHE):
        c=import_brep(CACHE); return list(c.solids())
    t=time.time(); a=import_step(STEP); print("STEP loaded",round(time.time()-t,1),"s",flush=True)
    T=gp_Trsf(); T.SetValues(0,1,0,0, 0,0,-1,0, -1,0,0,0)
    loc=Location(TopLoc_Location(T))
    S=[loc*s for s in a.solids()]
    export_brep(Compound(S),CACHE)
    return S
if __name__=="__main__":
    S=board_solids(); print(len(S))
    s0=max(S,key=lambda s:s.volume); print("biggest",s0.volume,len(s0.faces()),s0.bounding_box())
