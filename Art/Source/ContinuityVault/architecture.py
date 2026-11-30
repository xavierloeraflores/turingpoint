"""Precast envelope, torn aperture, overhead services and exposed server hall."""
import math
import random

from equipment import louvers, rail
from mesh_library import Model


def building():
    rng = random.Random(710)
    m = Model("ExchangeShell","complex",nanite=True)
    # Separate cast panels leave recessed expansion joints and termination reveals.
    def facade(left,right,front,top):
        nx,nz = math.ceil((right-left)/3.6),math.ceil(top/2.8)
        for col in range(nx):
            w = (right-left)/nx
            x = left+(col+.5)*w
            for row in range(nz):
                h = top/nz
                y = front+rng.uniform(-.011,.011)
                z = (row+.5)*h
                m.box((x,y+.21,z),(w-.024,.42,h-.025),"Precast",.015)
                if rng.random()<.85:
                    sw,sh = rng.uniform(.36,1.43),rng.uniform(1.17,h)
                    sx = x+rng.uniform(-.36,.36)*w
                    m.sign(sx-sw/2,y-.009,z+h/2-sh,sw,sh,(.502,0,1,1),"Scaling")
                if rng.random()<.53:
                    sw,sh = rng.uniform(.31,.98),rng.uniform(.16,.73)
                    m.sign(x-w*.48,y-.012,z-h*.47,sw,sh,(0,0,.499,1),"Scaling")
                for sx in (-1,1):
                    for sz in (-1,1):
                        px,pz = x+sx*(w/2-.27),z+sz*(h/2-.36)
                        m.rod((px,y-.005,pz),(px,y+.006,pz),.026,"Spalled",7)
        m.box(((left+right)*.5,front+.34,top/2),(right-left,.25,top),"Floor")
    facade(-21,-5.85,0,8.25)
    facade(8.0,11.2,0,8.25)
    m.box((-20.83,5.91,4.14),(.36,11.82,8.28),"Precast")
    m.box((11.02,5.91,4.14),(.36,11.82,8.28),"Precast")
    m.box((-4.9,11.67,4.14),(32.2,.35,8.28),"Floor")
    m.box((-4.9,5.9,.16),(32.2,11.8,.58),"Floor")
    # Settled sand bridges the raised floor sill at the middle of the breach.
    m.geometry([(-.52,-2.7,-.06),(2.7,-2.7,-.06),(2.64,.65,.455),(-.47,.65,.455),
                (-1.23,.65,.04),(3.28,.65,.05)],[(0,1,2,3),(0,3,4),(1,5,2)],"Sandstone")
    m.box((-4.9,6.15,8.09),(32.3,11.7,.32),"Precast")
    for x in (-20.7,-16.8,-12.6,-8.2,-4.1,0,4.1,8.2,10.88):
        m.box((x,6.05,7.80),(.27,11.72,.53),"Floor")
        m.box((x,11.31,3.89),(.36,.43,7.79),"Floor")
    # Three sectors meet the two intact wings and the roof. Front, core and
    # rear fracture lines differ continuously across each sector.
    segments = [
        ([(-4.35,.0),(-4.12,.92),(-4.91,1.58),(-4.49,2.53),(-5.08,3.34),
          (-4.56,4.19),(-4.83,4.64),(-4.05,5.17),(-3.79,5.94),(-3.29,6.2)],
         (-5.85,0),(-5.85,8.25)),
        ([(-3.29,6.2),(-2.72,6.16),(-2.41,6.79),(-1.64,6.98),(-.88,6.73),
          (.39,6.42),(1.42,6.77),(2.02,6.28),(3.05,6.43),(3.82,5.92),(4.89,6.10),(5.53,5.69)],
         (-5.85,8.25),(8,8.25)),
        ([(5.53,5.69),(5.72,5.02),(6.41,4.51),(6.28,3.91),(6.81,3.48),(6.35,2.81),
          (6.95,2.29),(6.71,1.77),(6.02,1.35),(6.12,.73),(5.48,.0)],
         (8,8.25),(8,0))]
    previous = None
    for curve,p0,p1 in segments:
        rough_curve = [curve[0]]
        for (x0,z0),(x1,z1) in zip(curve,curve[1:]):
            length = math.hypot(x1-x0,z1-z0)
            steps = max(2,math.ceil(length/.18))
            for j in range(1,steps+1):
                t = j/steps
                spur = rng.uniform(-.15,.16)*math.sin(math.pi*t)
                rough_curve.append((x0+(x1-x0)*t+spur*(z1-z0)/length,
                                    z0+(z1-z0)*t-spur*(x1-x0)/length))
        curve = rough_curve
        rings = []
        for i,(px,pz) in enumerate(curve):
            t = i/(len(curve)-1)
            ax,az = p0[0]*(1-t)+p1[0]*t,p0[1]*(1-t)+p1[1]*t
            dx,dz = ax-px,az-pz
            l = math.hypot(dx,dz)
            def knot(frac,y):
                return (px+frac*dx/l,y,max(0,pz+frac*dz/l))
            ring = [(ax,.0,az),knot(rng.uniform(.015,.32),-.004),
                    knot(rng.uniform(-.11,.09),rng.uniform(.055,.25)),knot(rng.uniform(-.18,.20),.41),
                    knot(rng.uniform(.12,.48),.60),(ax,.60,az)]
            if i==0 and previous:
                ring = previous
            rings.append(ring)
        previous = rings[-1]
        for i in range(len(rings)-1):
            for k,mat in enumerate(("Precast","Spalled","Spalled","Spalled","Floor")):
                a,b = rings[i],rings[i+1]
                m.geometry([a[k],b[k],b[k+1],a[k+1]],[(0,3,1),(3,2,1)],mat)
            if i%8==0:
                x,y,z = rings[i][2]
                direction = 1 if x<0 else -1
                ex = x+direction*rng.uniform(.16,.64)
                m.tube([(x,.26,z),(ex,.17,z-.10),(ex+.12,.05,z-rng.uniform(.23,.55))],
                       .019,"Oxidized",7)
            if i%13==5:
                x,_,z = rings[i][1]
                ex,_,ez = rings[i][0]
                dx,dz = ex-x,ez-z
                length = max(.01,math.hypot(dx,dz))
                reach = min(length,rng.uniform(.45,1.64))
                last = (x,z)
                for step in range(1,8):
                    t = step/7
                    lateral = rng.uniform(-.06,.06)
                    cur = (x+(dx*t*reach+dz*lateral)/length,z+(dz*t*reach-dx*lateral)/length)
                    w = .018*(1-.79*t)
                    m.geometry([(last[0]-w,-.008,last[1]),(last[0]+w,-.008,last[1]),
                                (cur[0]+w,-.008,cur[1]),(cur[0]-w,-.008,cur[1])],
                               [(0,1,2,3)],"Oxidized")
                    last = cur
    # Broken panel leaves hang forward of the original wall plane. A chipped lip
    # and an exposed return give the opening thickness even from a grazing angle.
    leaves = [
        [(-5.18,5.15),(-4.66,5.72),(-3.98,5.48),(-3.46,4.83),
         (-3.73,4.23),(-4.37,4.02),(-4.89,4.36)],
        [(-2.95,7.04),(-2.18,7.39),(-1.16,7.21),(-.68,6.81),
         (-.91,6.21),(-1.40,5.92),(-2.17,6.14),(-2.65,6.42)],
        [(2.48,6.77),(3.55,6.66),(4.41,6.35),(4.19,5.80),(3.83,5.64),(3.01,5.96)],
        [(6.37,3.31),(6.99,3.64),(7.35,3.18),(7.05,2.46),(6.57,2.21),(6.24,2.62)]
    ]
    for outline in leaves:
        cx = sum(x for x,z in outline)/len(outline)
        cz = sum(z for x,z in outline)/len(outline)
        rim, core, back = [], [], []
        for i,((x,z),(nx,nz)) in enumerate(zip(outline,outline[1:]+outline[:1])):
            reach = math.hypot(nx-x,nz-z)
            steps = max(2,math.ceil(reach/.15))
            for j in range(steps):
                t = j/steps
                chip = rng.uniform(-.065,.065) if j else 0
                px = x+(nx-x)*t+chip*(nz-z)/reach
                pz = z+(nz-z)*t-chip*(nx-x)/reach
                face_y = -.23+.26*(pz-cz)+.06*(px-cx)
                rim.append((px,face_y,pz))
                core.append((px+rng.uniform(-.07,.07),face_y+.10+rng.uniform(0,.12),pz+rng.uniform(-.055,.055)))
                back.append((cx+(px-cx)*.91,.39,cz+(pz-cz)*.90))
        count = len(rim)
        # The front is cast and planar. Each broken edge exposes angular aggregate.
        m.geometry(rim+[ (cx,-.23,cz) ],[(count,(i+1)%count,i) for i in range(count)],"Precast")
        for a,b in ((rim,core),(core,back)):
            for i in range(count):
                j = (i+1)%count
                m.geometry([a[i],a[j],b[j],b[i]],[(0,1,2),(0,2,3)],"Spalled")
        for i in (count//3,count//2):
            x,y,z = core[i]
            m.tube([(x,y,z),(x+.05,y+.035,z-.23),(x-.11,y-.08,z-.54)],.012,"Oxidized",7)
    for x in (-18.2,-7.66,9.0):
        louvers(m,x,-.019,3.12,2.3,.54,8)
    m.sign(-12.74,-.036,4.62,7.64,2.31)
    # Full-height risers follow the elevation change onto the roof.
    for j,(x,r) in enumerate(((-19.7,.21),(-19.10,.14),(-14.41,.093),(-14.14,.08),(9.33,.17),(9.85,.14))):
        y = -.23-r
        m.tube([(x,y,.09),(x,y,7.87),(x,y+.036,8.26),(x,y+.19,8.49),
                (x,.32,8.58),(x,1.44,8.58)],r,"Oxidized" if j%2 else "Galvanized",16)
        for z in (.71,2.78,4.87,6.98,7.86):
            m.rod((x,y,z),(x,y,z+.078),r+.036,"Patina",14)
        for z in (1.7,4.1,6.4):
            m.box((x,y+.16,z),(r*2+.12,.38,.082),"Oxidized")
    rail(m,(-20.75,.48),(10.92,.48),8.26)
    rail(m,(10.93,.48),(10.93,11.4),8.26)
    rail(m,(-20.8,.48),(-20.8,11.4),8.26)
    for x in (-15.8,-15.22):
        m.rod((x,-.39,.34),(x,-.39,8.91),.036,"Galvanized")
        for z in (1.2,3.45,5.7,7.95):
            m.rod((x,-.39,z),(x,-.01,z),.038,"Oxidized")
    for i in range(27):
        m.rod((-15.8,-.39,.53+i*.31),(-15.22,-.39,.53+i*.31),.021,"Galvanized")
    for i in range(7):
        z = 2.6+i*.92
        m.tube([(-15.51+.40*math.cos(a*math.pi/12),-.35-.54*math.sin(a*math.pi/12),z)
                for a in range(13)],.024,"Oxidized",8)
    for i in (3,6,9):
        x,y = -15.51+.4*math.cos(i*math.pi/12),-.35-.54*math.sin(i*math.pi/12)
        m.rod((x,y,2.6),(x,y,8.14),.021,"Galvanized",8)
    for x,h in ((-18.5,1.68),(-17.33,1.36),(-2.53,.95)):
        m.rod((x,2.54,8.25),(x,2.54,8.25+h),.34,"Galvanized",24)
        m.rod((x,2.54,8.25+h),(x,2.54,8.25+h+.065),.40,"Oxidized",24)
        m.rod((x,2.54,8.32+h),(x,2.54,8.44+h),.46,"Patina",24)
    return m.finish()


def services():
    rng = random.Random(194)
    m = Model("HallServices","none",nanite=True)
    # Suspended raceways: U channels, ties and salvaged power feeds.
    for y,z in ((1.18,5.22),(4.67,3.81),(8.2,4.08)):
        for dy in (-.23,.23):
            m.box((.8,y+dy,z),(13.6,.06,.19),"Galvanized")
        for i in range(35):
            m.box((-5.7+i*.39,y,z-.07),(.056,.48,.045),"Oxidized")
        for i in range(6):
            x = -5.3+i*2.38
            for dy in (-.19,.19):
                m.rod((x,y+dy,z),(x,y+dy,8.0),.016,"Oxidized",6)
        for i in range(4):
            m.rod((-5.95,y-.13+i*.085,z+.025),(7.55,y-.13+i*.085,z+.025),.029,"Rubber")
    for i in range(16):
        x = rng.uniform(-4.15,5.55)
        width = rng.uniform(.6,2.55)
        z,sag = rng.uniform(5.46,6.16),rng.uniform(.39,1.15)
        y = rng.uniform(.12,1.25)
        points = [(x+width*t/12,y+.28*math.sin(t*math.pi/12),
                   z-sag*4*t/12*(1-t/12)-.18*t/12) for t in range(13)]
        m.tube(points,rng.uniform(.019,.039),"Oxidized" if i%4==0 else "Rubber",8)
    for x in (-3.8,.7,4.9):
        m.tube([(x,.63,5.92),(x+.05,.52,5.31),(x+.26,.63,4.81),
                (x+.32,.61,4.26),(x+.24,.59,3.98)],.025,"Rubber",8)
    for x,y in ((-3.2,2.8),(.4,4.15),(4.65,2.44),(6.8,7.4)):
        for sx in (-.55,.55):
            m.rod((x+sx,y,4.55),(x+sx,y,7.92),.012,"Oxidized",6)
        m.box((x,y,4.52),(1.62,.30,.14),"Galvanized",.028)
        m.box((x,y,4.437),(1.43,.21,.028),"WorkLight",.016)
    for y,z in ((4.2,6.64),(8.9,5.82)):
        m.box((.55,y,z),(15.6,.78,.57),"Galvanized")
        for i in range(12):
            m.box((-6.56+i*1.28,y,z),(.057,.82,.62),"Oxidized")
    # Return air drops over the rows, with folded seams and flexible outlet boots.
    for x in (-3.3,1.8,6.8):
        m.box((x,4.20,5.74),(.62,.67,1.34),"Galvanized")
        for z in (5.19,5.46,6.14):
            m.box((x,4.2,z),(.66,.71,.055),"Patina")
        m.box((x,3.84,5.11),(.65,.85,.42),"ShadowSteel")
        louvers(m,x,3.39,5.11,.53,.34,6)
    # The return feeds remain clipped to the back wall above the last row.
    for z in (2.94,3.22,3.50):
        m.tube([(-8.1,11.36,.49),(-8.1,11.36,z-.28),(-7.81,11.36,z),
                (8.65,11.36,z),(8.95,11.36,z-.29),(8.95,11.36,.49)],.064,"Galvanized",10)
    for x in (-3.8,.8,5.4):
        m.box((x,11.38,4.21),(2.32,.09,.77),"Cabinet",.025)
        m.sign(x-1.0,11.317,3.98,2.0,.45,(.51,.79,.97,.96))
    return m.finish()


def relay_house():
    m = Model("RelayHouse","complex",nanite=True)
    for side in (-1,1):
        for row in range(3):
            for i in range(3):
                m.box((i*2.2-2.2,side*2.7,1.24+row*2.5),(2.18,.30,2.48),"Precast")
                m.box((side*3.18,i*1.8-1.8,1.24+row*2.5),(.28,1.79,2.48),"Precast")
    m.box((0,0,7.49),(6.79,5.83,.21),"Patina",.025)
    m.box((0,-2.88,1.38),(1.53,.14,2.76),"Oxidized",.035)
    m.box((0,-2.97,1.36),(1.36,.06,2.56),"Cabinet")
    m.box((.48,-3.04,1.19),(.17,.08,.045),"Patina")
    m.sign(-2.95,-2.873,4.96,2.8,1.05,(.50,.5,.85,.75))
    for x in (-2.24,2.17):
        louvers(m,x,-2.873,3.47,1.21,.69,10)
    for x in (2.45,2.89):
        m.rod((x,-2.99,.08),(x,-2.99,7.49),.103,"Oxidized")
        for z in (1.24,3.73,6.23):
            m.rod((x,-2.99,z),(x,-2.99,z+.086),.14,"Galvanized")
    rail(m,(-3.05,-2.59),(3.05,-2.59),7.61)
    return m.finish()
