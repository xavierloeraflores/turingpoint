"""In-place mechanical performances sampled at 30 Hz by forge.py."""
from math import sin, cos, pi

clips = {"Watch":72, "Guard":72, "Stalk":32, "Advance":32, "Cleave":33,
         "Punch":26, "Scatter":37, "Snipe":54, "Burst":27, "Flinch":10, "Collapse":42}


def curve(t, *keys):
    for (a,v),(b,w) in zip(keys,keys[1:]):
        if t <= b:
            f=max(0,(t-a)/(b-a))
            return v+(w-v)*f*f*(3-2*f)
    return keys[-1][1]


def pose_at(name,t):
    a={}
    w=2*pi*t
    offset=(0,0,0)
    if name in ("Watch","Guard","Stalk","Advance"):
        melee=name in ("Guard","Stalk")
        walking=name in ("Advance","Stalk")
        a["chest"]=(5+cos(w)*1.4,1.3*sin(w),sin(w)*1.4)
        a["neck"]=(-3+sin(w)*.8,0,0)
        a["head"]=(-2,1.3*cos(w),3*sin(w))
        for s,side in [(1,"r"),(-1,"l")]:
            a["upperarm_"+side]=(13+2*s*sin(w),-7*s,-6*s) if melee else (-8,0,0)
            a["forearm_"+side]=(19+3*s*sin(w),0,0) if melee else (5,0,0)
        offset=(0,0,.65*cos(w))
        if walking:
            offset=(1.4*sin(w),0,-3+2*cos(2*w))
            a["pelvis"]=(0,3*sin(w),4*cos(w))
            a["chest"]=(7,-2*sin(w),-6*cos(w))
            for s,side in [(1,"r"),(-1,"l")]:
                phase=s*sin(w)
                knee=max(0,-s*cos(w))
                a["thigh_"+side]=(-27*phase-7,0,0)
                a["shin_"+side]=(9+33*knee,0,0)
                a["foot_"+side]=(15*phase-12*knee,0,0)
                if melee: a["upperarm_"+side]=(12+19*phase,-7*s,-6*s)
    elif name in ("Cleave","Punch"):
        slash=name=="Cleave"
        back=curve(t,(0,0),(.29,1),(.48,0),(1,0))
        strike=curve(t,(0,0),(.30,0),(.55,1),(.66,.98),(1,0))
        offset=(2*strike,-10*strike,-3*back-2*strike)
        a["pelvis"]=(4*strike,0,-10*back+12*strike)
        a["chest"]=(5+9*strike,-6*back+6*strike,-14*back+18*strike)
        a["head"]=(-7*strike,0,7*back-11*strike)
        a["upperarm_r"]=(19*back-(76 if slash else 69)*strike,
                         (-42 if slash else -13)*back+7*strike,
                         (39 if slash else 14)*back-(26 if slash else 7)*strike)
        a["forearm_r"]=(-34*back+58*strike,0,-8*strike)
        a["upperarm_l"]=(-10*back+24*strike,9,-13)
        a["forearm_l"]=(-24+8*strike,0,0)
        a["thigh_l"]=(-10*strike,0,0)
        a["shin_l"]=(18*strike,0,0)
    elif name in ("Scatter","Snipe","Burst"):
        shots={"Scatter":[.32],"Snipe":[.68],"Burst":[.24,.44,.64]}[name]
        recoil=max(curve(t,(0,0),(at,0),(at+.045,1),(min(1,at+.19),0),(1,0)) for at in shots)
        pump=curve(t,(0,0),(.51,0),(.69,1),(.89,0),(1,0)) if name=="Scatter" else 0
        a["chest"]=(5-5*recoil,0,1.8*recoil)
        a["upperarm_r"]=(-8+9*recoil,0,0)
        a["forearm_r"]=(5-12*recoil,0,0)
        a["upperarm_l"]=(-8+10*recoil+14*pump,0,0)
        a["forearm_l"]=(5-12*recoil-9*pump,0,0)
        a["neck"]=(-3,0,0)
        a["head"]=(-2+1.7*recoil,3 if name=="Snipe" else 0,0)
        offset=(0,1.7*recoil,0)
    elif name=="Flinch":
        q=curve(t,(0,0),(.24,1),(.56,.76),(1,0))
        a["chest"]=(-12*q,5*q,-9*q)
        a["head"]=(-10*q,6*q,7*q)
        a["upperarm_l"]=(15*q,-9*q,0)
        a["upperarm_r"]=(17*q,9*q,0)
    else:
        knees=curve(t,(0,0),(.39,1),(1,1))
        fall=curve(t,(0,0),(.24,0),(.79,1),(.86,.96),(1,1))
        offset=(5*fall,16*knees+16*fall,-36*knees-42*fall)
        a["pelvis"]=(-75*fall,12*fall,12*fall)
        a["chest"]=(15*knees-28*fall,4*fall,-7*fall)
        a["head"]=(-14*fall,12*fall,15*fall)
        for s,side in [(1,"r"),(-1,"l")]:
            a["thigh_"+side]=(-45*knees+28*fall,10*s*fall,0)
            a["shin_"+side]=(90*knees-46*fall,0,0)
            a["foot_"+side]=(-35*knees+20*fall,0,0)
            a["upperarm_"+side]=(19*knees-9*fall,44*s*fall,-13*s*fall)
            a["forearm_"+side]=(28*fall,0,0)
    return a,offset
