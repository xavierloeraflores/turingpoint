"""Five interchangeable, rigidly skinned role kits for the shared chassis."""
from geometry import V,IRON,OXIDE,PAINT
from rig import JOINTS,WRIST


def equipment(g,role):
    if role=="Mauler":
        for side,s in (("r",1),("l",-1)):
            b="hand_"+side
            w=JOINTS[b][0]
            for j in range(4):
                f=("index","middle","ring","little")[j]+"_1_"+side
                a,end,_=JOINTS[f]
                g.block(f,OXIDE,a.lerp(end,.29),(1.5,2.5,1.8),.33)
            g.block(b,IRON,w+V((s*.8,-.1,-4.2)),(7.7,5.7,7.8),.30)
            for i in range(3):
                p=w+V((s*(i-1)*2.15,-3.1,-4.2))
                g.block(b,PAINT,p,(1.95,1.5,5.6-i*.38),.28)
            a,end,_=JOINTS["forearm_"+side]
            for j in (-1,1):
                p=a.lerp(end,.33)+V((s*j*1.65,-3.8,0))
                g.rod("forearm_"+side,OXIDE,p,end+V((s*j*1.85,-2,1.5)),1.32,.72)
        return
    if role=="Cleaver":
        b="forearm_r"
        a,end,_=JOINTS[b]
        d=(end-a).normalized()
        tip=JOINTS["edge"][0]
        base=end+V((2.8,0,0))-d*11
        g.rod(b,IRON,a.lerp(end,.40)+V((2.9,0,0)),base+d*16,2.66,2.42,18)
        front=V((0,-1,0))
        edge=V((1,0,0))
        rows=[]
        for t,width,thickness in ((0,2.7,1.04),(.16,3.6,1.09),(.27,4.3,.91),(.53,3.8,.71),(.82,1.95,.43),(1,.035,.05)):
            p=base.lerp(tip,t)
            rows.append([p+front*width,p+edge*thickness,p-front*width*.66,p-edge*thickness])
        g.grid(b,IRON,rows,True,True,False)
        g.cable(b,OXIDE,[base+V((.5,0,0)),base.lerp(tip,.21)+V((.98,.3,0)),
                         base.lerp(tip,.56)+V((.75,.24,0))],.33,7,4)
        for t in (.03,.12):g.bolt(b,base.lerp(tip,t)+edge*1.1,edge,.62)
        return
    b="hand_r"
    def p(x,y,z):return WRIST+V((x,y,z))
    def block(m,xyz,dim,cut=.25):g.block(b,m,p(*xyz),dim,cut)
    def shroud(m,xyz,length,profile,sides=18):
        g.turn(b,m,p(*xyz),(0,-1,0),[(length*t,r) for t,r in profile],sides)
    block(IRON,(0,-1,-1.1),(4.55,6.2,9.8))
    block(IRON,(0,-9,3.4),(6.3,24,6.4),.20)
    block(OXIDE,(0,8.4,3.6),(4.9,13.7,4.7),.28)
    block(IRON,(0,15.3,2.8),(5.4,3.35,7.8),.36)
    for s in (-1,1):
        block(OXIDE,(s*3.02,-7.3,3.6),(.72,13.9,3),.32)
        for y in (-2.6,-12.2):g.bolt(b,p(s*3.37,y,3.5),(s,0,0),.45)
    if role=="Marksman":
        block(IRON,(0,-26,3.4),(5.8,18.5,5.9))
        block(OXIDE,(0,-26,.05),(5.5,13.8,2.0))
        shroud(IRON,(0,-32,3.8),44,[(0,2.43),(.17,2.42),(.22,1.73),(.77,1.48),
              (.80,2.35),(.96,2.35),(1,2.16),(1,1.19),(.95,1.14)],24)
        block(OXIDE,(0,-11,8),(3.1,10.4,3.8))
        shroud(IRON,(0,-2,10.9),23,[(0,3),(.13,3),(.18,2.2),(.63,2.14),(.84,3.64),(1,3.61),(1,2.80),(.96,2.6)])
        shroud(IRON,(0,-24,10.9),.5,[(0,1.9),(1,1.8)])
    elif role=="Scattergun":
        for x in (-2.1,2.1):
            shroud(IRON,(x,-18,3.8),37,[(0,2.30),(.72,2.13),(.90,2.11),(.93,2.36),
                    (1,2.34),(1,1.50),(.94,1.44)],22)
        g.block("slide_sg",PAINT,p(0,-28,.35),(8.35,14.5,4.2),.25)
        for j in range(6):
            g.block("slide_sg",IRON,p(0,-22.9-j*2.0,.1),(8.6,.8,4.6),.25)
    else:
        block(IRON,(0,-28,3.7),(5.8,21,6.0))
        block(OXIDE,(0,-27,.05),(5.6,15.0,2.0))
        shroud(IRON,(0,-34,3.8),27,[(0,1.98),(.66,1.62),(.69,2.3),(.94,2.31),
                    (1,1.98),(1,1.08),(.94,1.01)],22)
        block(IRON,(0,-12.7,-4.2),(4.6,6.85,12.95),.19)
        for s in (-1,1):
            for i in range(5):block(OXIDE,(s*2.84,-20.4-3.25*i,3.4),(.52,1.06,3.7))
        for i in range(5):block(IRON,(0,-20.4-3.25*i,6.85),(4.9,1.35,.78))
