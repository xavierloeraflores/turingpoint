"""Neutral turnaround proportions, finger pivots, weapon anchors and two-bone arm posing."""
from math import radians, sin, cos, pi, sqrt
from pathlib import Path
import sys
import bpy
from mathutils import Euler,Matrix,Quaternion,Vector as V
from geometry import body_point

sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).parents[1]/"Revenant"))
from motion import clips as original_clips, curve
from performance import BRACED, CLIPS, GAITS, ROLLS, SECOND_STRIKES, TRIPS, body_pose, roll_weights, step, trip_weights

clips = {**original_clips, **CLIPS}

JOINTS={}
def joint(name,a,b,parent=None):
    JOINTS[name]=(V(a),V(b),parent)

joint("root",(0,0,0),(0,0,13))
joint("pelvis",(0,0,114),(0,0,132),"root")
joint("chest",(0,0,132),(0,-.5,161.8),"pelvis")
joint("neck",(0,-.5,161.8),(0,-3.5,174.1),"chest")
joint("head",(0,-3.5,174.1),(0,-2,199.7),"neck")
joint("mantle_mid",(0,10,144),(0,13.7,105),"chest")
joint("mantle_tail",(0,13.7,105),(0,16,49),"mantle_mid")
for s,side in ((1,"r"),(-1,"l")):
    def pt(x,v,y):return body_point(96+s*x,v,y)
    shoulder,elbow,wrist=pt(42,76,0),pt(60,132,-2),pt(77,194,-3.7)
    hip,knee,ankle=pt(27,170,.5),pt(38,271,-2.2),pt(46,373,1.2)
    for name,a,b,parent in (
        ("upperarm",shoulder,elbow,"chest"),("forearm",elbow,wrist,"upperarm_"+side),
        ("hand",wrist,wrist+V((s*1.1,-.4,-7.1)),"forearm_"+side),("thigh",hip,knee,"pelvis"),
        ("shin",knee,ankle,"thigh_"+side),("foot",ankle,(ankle.x,-16.2,5),"shin_"+side)):
        joint(name+"_"+side,a,b,parent)
    # Four independently jointed digits, plus a two-link opposable thumb.
    for i,finger in enumerate(("index","middle","ring","little")):
        length=(1.,1.08,.96,.79)[i]
        a=wrist+V((s*(1.1+(i-1.5)*1.37),-1.1+i*.43,-6.7))
        for j,(dx,dy,dz) in enumerate(((.4,-.2,-3.3),(.2,-.75,-2.55),(-.25,-1.05,-1.85))):
            b=a+V((s*dx,dy,dz))*length
            name=f"{finger}_{j+1}_{side}"
            joint(name,a,b,"hand_"+side if j==0 else f"{finger}_{j}_{side}")
            a=b
    a=wrist+V((-s*2.15,-.70,-2.7))
    for j,offset in enumerate(((-s*1.9,-1.45,-2.25),(-s*.76,-1.7,-2.25))):
        b=a+V(offset)
        joint(f"thumb_{j+1}_{side}",a,b,"hand_"+side if j==0 else "thumb_1_"+side)
        a=b

WRIST=JOINTS["hand_r"][0]
for name,length in (("muzzle_ar",61),("muzzle_sg",55),("muzzle_sn",76)):
    pos=WRIST+V((0,-length,3.8))
    joint(name,pos,pos+V((0,-2,0)),"hand_r")
strike=WRIST+V((.9,-1,-8))
joint("knuckle",strike,strike+V((0,-1,-.4)),"hand_r")
fore=(WRIST-JOINTS["forearm_r"][0]).normalized()
tip=WRIST+fore*32+V((2.8,0,0))
joint("edge",tip,tip+fore*2,"forearm_r")
slide=WRIST+V((0,-28,.35))
joint("slide_sg",slide,slide+V((0,-6,0)),"hand_r")

# The support palm faces up, with the fingers crossing the underside of the fore-end.
SUPPORT_PALM=Matrix(((0,0,-1),(-1,0,0),(0,1,0))).to_quaternion()
RANGED_CLIPS={"Watch","Advance","Scatter","Burst","Snipe","RunArmed","SprintArmed",
              "Reload","Crouch","TripArmed",*BRACED,*ROLLS}


def pump_travel(name,t):
    return 6*curve(t,(0,0),(.49,0),(.67,1),(.9,0),(1,0)) if BRACED.get(name, name)=="Scatter" else 0


def make_rig():
    data=bpy.data.armatures.new("RevenantHero")
    ob=bpy.data.objects.new("Armature",data)
    bpy.context.scene.collection.objects.link(ob)
    bpy.context.view_layer.objects.active=ob
    bpy.ops.object.mode_set(mode="EDIT")
    for name,(a,b,parent) in JOINTS.items():
        bone=data.edit_bones.new(name)
        bone.head,bone.tail=a,b
        if parent:bone.parent=data.edit_bones[parent]
    bpy.ops.object.mode_set(mode="OBJECT")
    return ob


def limb_solution(side,wrist,pole,hand,chain=("upperarm","forearm","hand")):
    u,f,h=[p+"_"+side for p in chain]
    shoulder,elbow,_=JOINTS[u]
    _,neutral,_=JOINTS[f]
    upper,lower=elbow-shoulder,neutral-elbow
    reach=V(wrist)-shoulder
    axis=reach.normalized()
    length=min(upper.length+lower.length-.04,max(abs(upper.length-lower.length)+.04,reach.length))
    x=(upper.length_squared-lower.length_squared+length**2)/(2*length)
    bend=V(pole)-shoulder
    bend=(bend-axis*bend.dot(axis)).normalized()
    elbow=shoulder+axis*x+bend*sqrt(max(.001,upper.length_squared-x*x))
    up=upper.rotation_difference(elbow-shoulder)
    low=lower.rotation_difference(up.inverted() @ (shoulder+axis*length-elbow))
    return {u:up,f:low,h:(up @ low).inverted() @ hand}


def radians_q(x,y=0,z=0):
    return Euler(tuple(radians(t) for t in (x,y,z))).to_quaternion()


def arm_pose(name,t,s,side):
    w=2*pi*t
    ranged=name in RANGED_CLIPS
    right=s==1
    if ranged:
        times={"Scatter":(.32,),"Burst":(.24,.44,.64),"Snipe":(.68,)}.get(BRACED.get(name,name),())
        recoil=max([0]+[curve(t,(0,0),(f,0),(f+.045,1),(f+.19,0),(1,0)) for f in times])
        grip=V((7,-16+4.5*recoil,138+1.4*recoil))
        palm=radians_q(-8-7*recoil,0,-5)
        if name in GAITS:
            carry = .9 if name=="SprintArmed" else .53 if name=="RunArmed" else .17
            grip += V((4*carry, 3*carry, -13*carry+1.1*cos(2*w)))
            palm = radians_q(19*carry-8, -7*carry, -5-24*carry)
        if name in BRACED:
            grip += V((2, -1, 4))
            palm = radians_q(-13-8*recoil, 3, -7)
        if name in ROLLS:
            tuck, _ = roll_weights(t)
            grip += V((2*tuck, 3*tuck, -8*tuck))
            # Counter the torso fold so the barrel stays along the axis of the roll.
            palm = radians_q(-8-74*tuck, 0, -5-8*tuck)
        if name=="TripArmed":
            pitch, catch = trip_weights(t)
            grip += V((3*catch, -5*pitch, -4*catch))
            palm = radians_q(-8-28*pitch, 0, -5)
        if name=="Reload":
            lift = curve(t,(0,0),(.15,1),(.73,1),(1,0))
            grip += V((2*lift,-3*lift,8*lift))
            palm = radians_q(-8-17*lift, -33*lift, -5-11*lift)
        if not right:
            grip+=palm @ V((-4.9,-27+pump_travel(name,t),-2.1))
            palm=palm @ SUPPORT_PALM
            if name=="Reload":
                reach = curve(t,(0,0),(.12,0),(.34,1),(.46,1),(.60,0),(1,0))
                seat = curve(t,(0,0),(.37,0),(.57,1),(.72,1),(.89,0),(1,0))
                grip = grip.lerp(V((-19,0,108)),reach)
                grip = grip.lerp(V((5,-28,133)),seat)
            if name=="TripArmed":
                grip = grip.lerp(V((-28,-22,100)),trip_weights(t)[1])
        return limb_solution(side,grip,(s*44,8,115),palm),(.79 if right else .66)
    back=strike=0
    if name in ("Cleave","Punch"):
        back=curve(t,(0,0),(.28,1),(.49,0),(1,0))
        strike=curve(t,(0,0),(.29,0),(.54,1),(.68,.97),(1,0))
    walk=s*sin(w) if name=="Stalk" else 0
    wrist=V((s*(32+1.1*cos(w)),-10+walk*12,109+sin(w)*.55))
    palm=radians_q(-12+walk*14,s*7,-s*7)
    if name in ("Run","Sprint"):
        swing = s*cos(w)
        reach = 16 if name=="Run" else 23
        wrist = V((s*(30+2*swing), -14+reach*swing, 127-7*swing))
        palm = radians_q(-22+20*swing,s*6,-s*6)
    if name in SECOND_STRIKES:
        back = curve(t,(0,0),(.27,1),(.49,0),(1,0))
        strike = curve(t,(0,0),(.27,0),(.56,1),(.67,.95),(1,0))
        if right:
            rising = name=="RisingCut"
            wrist = wrist.lerp(V((40,-4,106 if rising else 147)),back)
            wrist = wrist.lerp(V((0,-56,159 if rising else 146)),strike)
            palm = radians_q(-15-62*strike,-18*back,14*back)
        else:
            wrist += V((4*back,-16*(back+strike),21*(back+strike)))
    if name=="Trip":
        pitch, catch = trip_weights(t)
        wrist += V((s*6*catch, -24*pitch, -6*catch if not right else 11*pitch))
    if right and name in ("Punch","Cleave"):
        wrist=wrist.lerp(V((34,5,143 if name=="Cleave" else 137)),back)
        wrist=wrist.lerp(V((-3 if name=="Cleave" else 7,-52,143 if name=="Cleave" else 148)),strike)
        palm=radians_q(-21-63*strike,-11*back,18*back)
    elif name in ("Punch","Cleave"):
        wrist+=V((0,-12-8*back,14+7*strike))
    if name=="Flinch":
        q=sin(t*pi)
        wrist+=V((s*7*q,9*q,16*q))
    if name=="Collapse":
        q=curve(t,(0,0),(.34,.2),(.79,1),(1,1))
        wrist+=V((s*22*q,6*q,17*q))
    curl=.25+.05*cos(w) if name in ("Guard","Stalk") else .42+.56*(back+strike)
    return limb_solution(side,wrist,(s*46,11,132),palm),min(1,curl)


def plant_feet(pose, name, t, offset):
    pelvis = pose.get("pelvis", Quaternion())
    pivot = JOINTS["pelvis"][0]
    for phase, side in ((0, "r"), (.5, "l")):
        ankle = JOINTS["foot_"+side][0].copy()
        pitch = 0
        if name in GAITS:
            _, span, stance, lift = GAITS[name]
            travel, height, pitch = step(t+phase, span, stance, lift)
            ankle += V((0, travel, height))
        else:
            ankle.y += 9 if side=="r" else -9
        local_ankle = pivot + pelvis.inverted() @ (ankle - V(offset) - pivot)
        pole = JOINTS["thigh_"+side][0] + V((3 if side=="r" else -3, -80, -35))
        pose.update(limb_solution(side, local_ankle, pole, pelvis.inverted() @ radians_q(pitch),
                                  ("thigh","shin","foot")))


def floor_offset(pose):
    # Rotate the tucked figure around its changing contact with the ground.
    joints = {}
    lowest = 1000
    probes = {"head": (0, 0, 25, 4), "chest": (0, 6, 20, 12),
              "pelvis": (0, 4, 0, 12)}
    for side, sign in (("l",-1),("r",1)):
        probes.update({"upperarm_"+side:(sign*3,0,0,9), "hand_"+side:(0,-1,-7,4),
                       "shin_"+side:(0,-1,0,7), "foot_"+side:(0,-11,-16,6)})
    for key,(head,_,parent) in JOINTS.items():
        if parent:
            origin, rotation = joints[parent]
            point = origin + rotation @ (head - JOINTS[parent][0])
        else:
            point, rotation = head, Quaternion()
        rotation = rotation @ pose.get(key, Quaternion())
        joints[key] = point, rotation
        if key in probes:
            x,y,z,r = probes[key]
            lowest = min(lowest,(point+rotation @ V((x,y,z))).z-r)
    return -lowest


def key_clip(rig,name,frames):
    rig.animation_data_clear()
    scene=bpy.context.scene
    scene.frame_start,scene.frame_end=0,frames
    for f in range(frames+1):
        t=f/frames
        angles,offset=body_pose(name,t)
        if name=="Collapse":offset=(offset[0],offset[1],offset[2]*1.31)
        pose={key:radians_q(*value) for key,value in angles.items()}
        if name in GAITS or name in BRACED or name in SECOND_STRIKES or name in ("Reload","Crouch"):
            plant_feet(pose, name, t, offset)
        sway=3.6 if name in ("Stalk","Advance") else .90
        pose["mantle_mid"]=radians_q(sway*(.6+sin(2*pi*t)),sway*.7*cos(2*pi*t),0)
        pose["mantle_tail"]=radians_q(sway*(.8+sin(2*pi*t-.7)),sway*cos(2*pi*t-.5),0)
        if name.startswith(("Run","Sprint")):
            pose["mantle_mid"]=radians_q(16+5*cos(2*pi*t),4*sin(2*pi*t),0)
            pose["mantle_tail"]=radians_q(10+8*cos(2*pi*t-.8),5*sin(2*pi*t-.7),0)
        if name in ROLLS:
            tuck,turn=roll_weights(t)
            pose["mantle_mid"]=radians_q(46*tuck,12*ROLLS[name]*sin(pi*turn),0)
            pose["mantle_tail"]=radians_q(59*tuck)
        if name=="Collapse":
            pose["mantle_mid"]=radians_q(-42*t)
            pose["mantle_tail"]=radians_q(-23*t)
        for s,side in ((1,"r"),(-1,"l")):
            arms,curl=arm_pose(name,t,s,side)
            pose.update(arms)
            support=side=="l" and name in RANGED_CLIPS
            for finger in ("index","middle","ring","little","thumb"):
                for j in range(1,3 if finger=="thumb" else 4):
                    amount=(12+curl*(28 if finger=="index" else 43))*(1 if j<3 else .83)
                    pose[f"{finger}_{j}_{side}"]=radians_q(amount if support else -amount,0,s*(7 if finger=="thumb" else 0))
        if name in ROLLS or name in TRIPS:
            offset=(offset[0],offset[1],floor_offset(pose))
        for p in rig.pose.bones:
            basis=p.bone.matrix_local.to_quaternion()
            p.rotation_quaternion=basis.inverted() @ pose.get(p.name,Quaternion()) @ basis
            p.keyframe_insert(data_path="rotation_quaternion",frame=f)
            if p.name=="pelvis":
                p.location=basis.inverted() @ V(offset)
                p.keyframe_insert(data_path="location",frame=f)
            elif p.name=="slide_sg":
                p.location=basis.inverted() @ V((0,pump_travel(name,t),0))
                p.keyframe_insert(data_path="location",frame=f)
    rig.animation_data.action.name="AH_"+name
