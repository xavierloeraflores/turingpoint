"""Desert landforms, wind deposits, wash bed and collapsed structural fragments."""
import math
import random

from mathutils import Vector, noise

from drainage import bed, channel_x
from mesh_library import Model


def n(x,y,z=0):
    return noise.noise_vector(Vector((x,y,z)),noise_basis="PERLIN_ORIGINAL").x


def elevation(x,y):
    # Keep the poured foundations at grade. Fine relief returns immediately
    # outside the apron as wind collects sand against the service elevations.
    apron = max(0,-y,y-12,-21-x,x-11)
    outer = min(1,apron/19)
    z = -.042+outer*(.16*n(x*.36,y*.36)+.33*n(x*.079,y*.079))
    z += max(0,apron-15)*.034*(.45+n(x*.034,y*.034))
    if -25<x<13 and -4<y<0:
        z += .53*math.exp(-((y+.42)/1.38)**2)*(.58+.42*math.sin(x*.71))*min(1,abs(x-1.8)/2.5)
    b = bed(x,y)
    if b<3:
        weight = min(1,(3-b)/1.5)
        silt = -.29+.15*b+.081*n(x*1.47,y*1.47)+.052*math.cos(y*2.4)*math.sin(x*.9)
        # Two low gravel bars break the waterline where sediment lodged across the wash.
        for cx,cy in ((-11.6,-11.7),(-6.95,-8.07)):
            silt += .135*math.exp(-((x-cx)/.85)**2-((y-cy)/.53)**2)
        z += (silt-z)*weight
    return z


def ground():
    m = Model("ServiceWash","complex",nanite=True)
    # Finer tessellation around the shallow pool and the traversable rubble toe.
    outer = [30,33,37,42,48,56,65,77,96,122,160,205,260,340,440,540,640]
    axis = [-x for x in reversed(outer)] + [i*.3 for i in range(-96,97)] + outer
    verts = [(x,y,elevation(x,y)) for y in axis for x in axis]
    size = len(axis)
    faces = []
    for iy in range(size-1):
        for ix in range(size-1):
            a = iy*size+ix
            faces.extend(((a,a+1,a+size+1),(a,a+size+1,a+size)))
    m.geometry(verts,faces,"Sand",True)
    return m.finish()


def pool():
    m = Model("ResidualBrine")
    # The waterline is a level plane. Intersection with the actual bed cuts
    # the irregular, shallow shore naturally; a puddle has no raised rim.
    steps = 64
    # Follow the curving channel in ribbons, avoiding concave fan triangulation.
    verts, faces = [],[]
    for i in range(steps+1):
        dy = (2*i/steps-1)*6.1
        y = -9.1+dy
        radius = 2.38*math.sqrt(max(.0001,1-(dy/6.11)**2))
        x = channel_x(y)
        verts.extend([(x-radius,y,-.175),(x+radius,y,-.175)])
        if i:
            faces.append((2*i-2,2*i-1,2*i+1,2*i))
    m.geometry(verts,faces,"Brine")
    return m.finish()


def ridges():
    m = Model("BasinRanges","complex",nanite=True)
    # Continuous eroded ranges surround the basin. Angular samples share
    # vertices so gullies cross the spurs and dissolve into the sand fans.
    for belt,(base,depth,alt) in enumerate(((89,107,33),(220,145,66),(404,160,99))):
        verts,faces = [],[]
        steps,rows = 540,42
        for row in range(rows):
            t = row/(rows-1)
            for i in range(steps):
                a = i*math.tau/steps
                u,v = math.cos(a),math.sin(a)
                s = n(2.1*u,2.1*v,2.4+belt)
                radius = base+depth*t+14*s+7*n(6*u,6*v,belt)
                x,y = u*radius,v*radius
                peak = .52+.11*n(4*u,4*v,belt)
                slope = max(0,1-abs(t-peak)/(.53 if t<peak else .48))
                macro = .66+.48*n(4.2*u,4.2*v,belt+7)+.27*n(13*u,13*v,belt)
                spine = 1-abs(n(x*.033,y*.033,belt))**.70
                height = alt*(slope**1.22)*(macro*(.51+.45*spine)+.115*n(x*.084,y*.084,3))
                height += slope*(1.9*n(x*.24,y*.24,5)+.65*n(x*.51,y*.51,9))
                # A continuous rock escarpment closes the far side of the basin.
                # The steep face is part of the same geometry the player collides with.
                if belt==2 and row>=16:
                    height += (22+3*s)*max(0,1-(row-16)/15)
                verts.append((x,y,-2.24+height))
        for row in range(rows-1):
            for i in range(steps):
                j = (i+1)%steps
                a,b,c,d = row*steps+i,row*steps+j,(row+1)*steps+j,(row+1)*steps+i
                faces.extend(((a,d,c),(a,c,b)))
        m.geometry(verts,faces,"DistantStone",True)
    return m.finish()


def sky_dome():
    m = Model("BasinSky")
    width,rings = 48,20
    verts,faces = [],[]
    for j in range(rings+1):
        a = -.19 + (math.pi*.5+.1899)*j/rings
        for i in range(width):
            b = math.tau*i/width
            verts.append((1800*math.cos(a)*math.cos(b),1800*math.cos(a)*math.sin(b),1800*math.sin(a)))
    for j in range(rings):
        for i in range(width):
            k = (i+1)%width
            faces.append((j*width+i,(j+1)*width+i,(j+1)*width+k,j*width+k))
    m.geometry(verts,faces,"Daylight",True)
    return m.finish()


def fragment(index, concrete):
    rng = random.Random(519+index+int(concrete)*60)
    m = Model(("Slab" if concrete else "Talus")+str(index+1),"simple",cull=80)
    count = rng.randint(7,11)
    ax,ay,h = (1.0,.48,.36) if concrete else (.65,.46,.43)
    rings = []
    angles = [math.tau*(i+rng.uniform(-.24,.24))/count for i in range(count)]
    radii = [rng.uniform(.72,1.14) for i in angles]
    tilt = rng.uniform(-.20,.24)
    for row,(r,z) in enumerate(((.78,-.11),(1,.03),(.97,h*.68),(.66,h))):
        ring = []
        for a,scale in zip(angles,radii):
            x = r*ax*scale*math.cos(a)+rng.uniform(-.08,.08)
            y = r*ay*scale*math.sin(a)+rng.uniform(-.045,.045)
            ring.append((x,y,z+tilt*x+rng.uniform(-.06,.06)))
        rings.append(ring)
    proxy = rings[1]+rings[3]
    hull_faces = [tuple(reversed(range(count))),tuple(range(count,2*count))]
    hull_faces += [(i,(i+1)%count,count+(i+1)%count,count+i) for i in range(count)]
    m.hulls.append((proxy,hull_faces))
    # Subdivide the fracture faces with shared midpoints. Stone chips break the
    # silhouette at arm's length; the reduced LODs recover the large planes.
    verts = [Vector(p) for ring in rings for p in ring]
    faces = []
    for row in range(3):
        for i in range(count):
            j = (i+1)%count
            a,b,c,d = row*count+i,row*count+j,(row+1)*count+j,(row+1)*count+i
            faces.extend(((a,b,c),(a,c,d)))
    underside = len(verts)
    verts.extend((Vector((0,0,-.105)),Vector((.04,0,h+.045))))
    faces.extend((underside,(i+1)%count,i) for i in range(count))
    top_start = len(faces)
    faces.extend((underside+1,3*count+i,3*count+(i+1)%count) for i in range(count))
    for amplitude in (.065,.028):
        mids = {}
        def midpoint(a,b):
            key = (min(a,b),max(a,b))
            if key not in mids:
                point = (verts[a]+verts[b])*.5
                normal = Vector((point.x/ax,point.y/ay,(point.z-.12)/h)).normalized()
                point += normal*rng.uniform(-amplitude,amplitude)
                mids[key] = len(verts)
                verts.append(point)
            return mids[key]
        parts = []
        for a,b,c in faces:
            ab,bc,ca = midpoint(a,b),midpoint(b,c),midpoint(c,a)
            parts.extend(((a,ab,ca),(ab,b,bc),(ca,bc,c),(ab,bc,ca)))
        faces = parts
        top_start *= 4
    if concrete:
        m.geometry(verts,faces[:top_start],"Spalled")
        m.geometry(verts,faces[top_start:],"Precast")
    else:
        m.geometry(verts,faces,"Sandstone",True)
    if concrete and index in (0,3):
        for y in (-.16,.17):
            m.tube([(.62,y,.17),(.92,y+.02,.19),(1.12,y+.06,.22),(1.21,y+.08,.14)],
                   .012,"Oxidized",7)
    return m.finish()


def scrub(index):
    rng = random.Random(120+index)
    m = Model("Saltbush"+str(index+1),cull=40)
    for _ in range(35):
        a = rng.random()*math.tau
        r,h = rng.uniform(.08,.35),rng.uniform(.17,.40)
        tip = Vector((r*math.cos(a),r*math.sin(a),h))
        root = Vector((rng.uniform(-.046,.046),rng.uniform(-.046,.046),0))
        bend = tip*.51+Vector((0,0,.018))
        m.tube([root,bend,tip],.0045,"Straw",4)
        for j in range(3):
            start = bend.lerp(tip,j*.27)
            b = a+rng.uniform(-1.5,1.5)
            end = start+Vector((.078*math.cos(b),.078*math.sin(b),rng.uniform(.044,.115)))
            mid = start.lerp(end,.6)
            wing = Vector((-.011*math.sin(b),.011*math.cos(b),.012))
            m.geometry([start,mid+wing,end,mid-wing,mid+Vector((0,0,.015))],
                       [(0,1,4),(1,2,4),(2,3,4),(3,0,4)],"Sage" if j==1 else "Straw")
            # Paired short leaves cluster on last season's finer branchlets.
            for side in (-1,1):
                foot = mid.lerp(end,.25 if side<0 else .56)
                tip_leaf = foot + Vector((-.025*math.sin(b)*side,.025*math.cos(b)*side,.028))
                keel = foot.lerp(tip_leaf,.45) + Vector((0,0,.004))
                m.geometry([foot,keel+wing*.34,tip_leaf,keel-wing*.34],[(0,1,2),(2,3,0)],"Sage")
    return m.finish()
