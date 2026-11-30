"""Blender source for the Revenant chassis, five loadouts and their shared animation rig.

blender -b -P forge.py -- <exchange directory containing the three baked texture maps>
All dimensions are centimetres. The robot faces -Y in the authoring scene.
"""
from math import cos, sin, pi, radians
from pathlib import Path
import random
import sys

import bmesh
import bpy
from mathutils import Euler, Vector

OUT = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"
scene.unit_settings.scale_length = .01
scene.render.fps = 30
tau = 2*pi
V = Vector
ARMOR, BLACK, STEEL, CLOTH, EYE = range(5)

surface = bpy.data.materials.new("Salvage")
surface.use_nodes = True
nodes = surface.node_tree.nodes
shader = nodes.get("Principled BSDF")
for suffix in ("Base", "Normal", "ORM"):
    tex = nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(str(OUT / f"T_Revenant_{suffix}.png"))
    if suffix == "Base":
        surface.node_tree.links.new(tex.outputs["Color"], shader.inputs["Base Color"])
    else:
        tex.image.colorspace_settings.name = "Non-Color"
        node = nodes.new("ShaderNodeNormalMap" if suffix == "Normal" else "ShaderNodeSeparateColor")
        surface.node_tree.links.new(tex.outputs["Color"], node.inputs["Color"])
        if suffix == "Normal":
            surface.node_tree.links.new(node.outputs["Normal"], shader.inputs["Normal"])
        else:
            for channel, target in [("Green", "Roughness"), ("Blue", "Metallic")]:
                surface.node_tree.links.new(node.outputs[channel], shader.inputs[target])
optic = bpy.data.materials.new("HotOptic")
optic.diffuse_color = (1, .009, .003, 1)
optic.use_nodes = True
glass = optic.node_tree.nodes.get("Principled BSDF")
glass.inputs["Base Color"].default_value = (.65,.006,.001,1)
glass.inputs["Emission Color"].default_value = (1,.009,.002,1)
glass.inputs["Emission Strength"].default_value = 5

# The hand and muzzle markers also locate the in-game contact sweeps and muzzle FX.
bones = {}
def joint(name, head, tail, parent=None):
    bones[name] = (V(head), V(tail), parent)

joint("root", (0,0,0), (0,0,12))
joint("pelvis", (0,0,90), (0,0,109), "root")
joint("chest", (0,0,109), (0,-2,151), "pelvis")
joint("neck", (0,-2,151), (0,-4,161), "chest")
joint("head", (0,-4,161), (0,-6,189), "neck")
for side, s in (("r",1),("l",-1)):
    shoulder = (s*23,0,148)
    elbow = (28,-1,118) if s==1 else (-23,-13,121)
    wrist = (6,-21,127) if s == 1 else (4,-43,130)
    knuckle = (wrist[0],wrist[1]-7,wrist[2]+.4)
    hip, knee, ankle = (s*11,0,94), (s*13,-4,54), (s*14,2,12)
    for name, a, b, par in [
        ("upperarm",shoulder,elbow,"chest"), ("forearm",elbow,wrist,"upperarm_"+side),
        ("hand",wrist,knuckle,"forearm_"+side), ("thigh",hip,knee,"pelvis"),
        ("shin",knee,ankle,"thigh_"+side), ("foot",ankle,(s*14,-16,5),"shin_"+side)
    ]:
        joint(name+"_"+side,a,b,par)
for name,y in (("muzzle_ar",-74),("muzzle_sg",-71),("muzzle_sn",-87)):
    joint(name,(5,y,136),(5,y-2,136),"hand_r")
joint("edge", (9,-62,134), (9,-64,134), "forearm_r")
joint("knuckle", (6,-32,128), (6,-34,128), "hand_r")

rigdata = bpy.data.armatures.new("Revenant")
rig = bpy.data.objects.new("Armature",rigdata)
scene.collection.objects.link(rig)
bpy.context.view_layer.objects.active = rig
bpy.ops.object.mode_set(mode="EDIT")
for name,(a,b,parent) in bones.items():
    bone = rigdata.edit_bones.new(name)
    bone.head,bone.tail = a,b
    if parent:
        bone.parent = rigdata.edit_bones[parent]
bpy.ops.object.mode_set(mode="OBJECT")


class Shell:
    """Accumulate skinned parametric surfaces in two draw sections per character."""
    def __init__(self):
        self.verts, self.weights, self.polys, self.uvs, self.slots, self.smooth = [],[],[],[],[],[]
        self.rng = random.Random(1471)

    def grid(self, bone, tile, rows, wrap=False, caps=False, smooth=True, projection=None):
        first, n, m = len(self.verts), len(rows[0]), len(rows)
        self.verts.extend([v for row in rows for v in row])
        self.weights.extend([bone]*(n*m))
        length = self.rng.uniform(.48,.91)
        u0, v0 = (self.rng.uniform(.015,.98-length) for _ in range(2))
        def face(indices, uv):
            if projection:
                uv=[projection(V(self.verts[first+i])) for i in indices]
            self.polys.append([first+i for i in indices])
            self.uvs.append([((tile%2+u0+u*length)*.5,(1-(tile//2)%2+v0+v*length)*.5) for u,v in uv])
            self.slots.append(int(tile == EYE))
            self.smooth.append(smooth)
        steps = n if wrap else n-1
        for j in range(m-1):
            for i in range(steps):
                k=(i+1)%n
                face((j*n+i,j*n+k,(j+1)*n+k,(j+1)*n+i),
                     ((i/steps,j/(m-1)),((i+1)/steps,j/(m-1)),((i+1)/steps,(j+1)/(m-1)),(i/steps,(j+1)/(m-1))))
        if caps:
            uv=[(.5+.48*cos(tau*i/n),.5+.48*sin(tau*i/n)) for i in range(n)]
            face(list(reversed(range(n))),list(reversed(uv)))
            face([(m-1)*n+i for i in range(n)],uv)

    def loft(self,b,t,rings,n=18):
        self.grid(b,t,[[(x+rx*cos(i*tau/n),y+ry*sin(i*tau/n),z) for i in range(n)]
                       for x,y,z,rx,ry in rings],True,True)

    def oval(self,b,t,center,radii,n=16):
        x,y,z=center
        rx,ry,rz=radii
        self.loft(b,t,[(x,y,z+rz*sin(a),rx*max(.02,cos(a)),ry*max(.02,cos(a)))
                       for a in [-pi/2,-1.26,-.94,-.6,-.3,0,.3,.6,.94,1.26,pi/2]],n)

    def tube(self,b,t,points,radii,n=10):
        points=list(map(V,points))
        rows=[]
        for i,(p,r) in enumerate(zip(points,radii)):
            d=(points[min(i+1,len(points)-1)]-points[max(i-1,0)]).normalized()
            axis=V((1,0,0)) if abs(d.x)<.90 else V((0,1,0))
            u=d.cross(axis).normalized()
            v=d.cross(u)
            rows.append([p+r*(u*cos(j*tau/n)+v*sin(j*tau/n)) for j in range(n)])
        self.grid(b,t,rows,True,True)

    def plate(self,b,t,outline,bulge=1.4):
        # Chamfered rim, convex face and dark gap between adjacent plates.
        pts=list(map(V,outline))
        mid=sum(pts,V())/len(pts)
        normal=(pts[1]-pts[0]).cross(pts[-1]-pts[0]).normalized()
        # Project sheet metal in its own plane. Radial UVs would pull every scratch
        # into a starburst at the centre of a brow or breastplate.
        u=(pts[1]-pts[0]).normalized()
        v=normal.cross(u)
        extent=max(max(abs((p-mid).dot(axis)) for p in pts) for axis in (u,v)) * 2.15
        def uv(p):
            return (.5+(p-mid).dot(u)/extent,.5+(p-mid).dot(v)/extent)
        self.grid(b,t,[[mid+(p-mid)*scale+normal*depth for p in pts]
                        for scale,depth in ((.93,-.9),(1,0),(.91,.66),(.58,bulge),(.08,bulge+.28))],
                  True,True,False,uv)

    def block(self,b,t,c,dim,cut=.14):
        x,y,z=c
        w,l,h=[v/2 for v in dim]
        profile=[(-1+cut,-1),(1-cut,-1),(1,-1+cut),(1,1-cut),
                 (1-cut,1),(-1+cut,1),(-1,1-cut),(-1,-1+cut)]
        self.grid(b,t,[[(x+i*w*s,y+j*l*s,z+k*h) for i,j in profile]
                       for k,s in ((-1,.93),(-.84,1),(.84,1),(1,.93))],True,True,False)

    def finish(self,name):
        mesh=bpy.data.meshes.new(name)
        mesh.from_pydata(self.verts,[],self.polys)
        mesh.materials.append(surface)
        mesh.materials.append(optic)
        uv=mesh.uv_layers.new(name="Atlas")
        for p,coords,slot,smooth in zip(mesh.polygons,self.uvs,self.slots,self.smooth):
            p.material_index,p.use_smooth=slot,smooth
            for idx,xy in zip(p.loop_indices,coords):
                uv.data[idx].uv=xy
        bm=bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.recalc_face_normals(bm,faces=bm.faces)
        bm.to_mesh(mesh)
        bm.free()
        mesh.update()
        ob=bpy.data.objects.new(name,mesh)
        scene.collection.objects.link(ob)
        ob.parent=rig
        for bone in bones:
            ids=[i for i,n in enumerate(self.weights) if n==bone]
            group=ob.vertex_groups.new(name=bone)
            if ids: group.add(ids,1.,"REPLACE")
        mod=ob.modifiers.new("Hydraulics","ARMATURE")
        mod.object=rig
        return ob


def faceplate(g,s,coords):
    pts=[(s*x,y,z) for x,y,z in coords]
    g.plate("head",ARMOR,pts if s==1 else pts[::-1],.75)


def skull(g):
    b="head"
    g.loft(b,BLACK,[(0,-6,159,4,4),(0,-7,163,7,6),(0,-5,171,10,8),
                    (0,-4,180,12,9),(0,-3,187,10,8),(0,-3,191,6,5)],24)
    for s in (-1,1):
        # Individually broken brow, temple, zygomatic plate and mandible.
        faceplate(g,s,[(.6,-15,176),(4,-16.4,177),(10.4,-13.4,180.2),(11.8,-8,186),
                       (8,-6,190.5),(3,-7.4,191.8),(.5,-10.6,190),(1.2,-13.6,184)])
        faceplate(g,s,[(8.4,-10.6,177),(12,-6,181),(11.5,-1.3,187),(8,-.4,190),
                       (8,-5,190),(11.8,-9,184)])
        faceplate(g,s,[(3.1,-15,168),(6.6,-13.6,167),(10,-10,174.7),
                       (9.2,-12.7,176.8),(6.4,-14.3,173),(3.6,-15.3,172)])
        faceplate(g,s,[(1.1,-14.2,160.3),(4.2,-13.6,160.8),(8.3,-10.5,165.8),
                       (9.1,-9.6,171),(6.3,-13,169),(4.2,-14.6,163.9),(1.8,-14.6,165)])
        g.oval(b,BLACK,(s*5.6,-13,175.8),(4.25,2,2.65))
        g.oval(b,STEEL,(s*5.6,-14.4,175.65),(2.7,1.05,1.95))
        g.oval(b,BLACK,(s*5.6,-15.05,175.65),(2.24,.69,1.67))
        g.oval(b,EYE,(s*5.6,-15.54,175.7),(1.3,.45,.94))
        faceplate(g,s,[(1.3,-15.7,176.2),(4.3,-16.35,176.6),(8.5,-14.55,178.2),
                       (9.4,-12.5,180.1),(4.6,-15.2,178.6)])
        faceplate(g,s,[(.8,-14.8,165.7),(1.5,-15.7,166.9),(2.8,-15.5,172.9),(2.2,-15,174.6)])
        for x,y,z in ((9.1,-9.8,183.1),(4.3,-14.2,171.3),(5.3,-13.7,166.4)):
            g.tube(b,BLACK,[(s*x,y+.4,z),(s*x,y-.4,z)],[.59,.52],8)
        g.tube(b,STEEL,[(s*10.5,-4,176.8),(s*12.1,-3.9,176.8)],[2.2,2.05],14)
        g.tube(b,BLACK,[(s*11.9,-3.9,176.8),(s*12.5,-3.9,176.8)],[1.38,1.3],8)
        for i in range(3):
            p0=V((s*(9+i*.65),-1,184-i*.8))
            p1=V((s*(11+i*.65),2.3+i,175))
            p2=V((s*(9+i*.7),4+i*.35,164))
            p3=V((s*(3+i*.5),1,158.5))
            g.tube(b,BLACK,[p0,p1,p2,p3],[.62,.78,.8,.63],10)
            for frac in (.14,.59,.87):
                p=p1.lerp(p2,frac)
                g.tube(b,STEEL,[p,p+(p2-p1).normalized()*.65],[.89,.89],10)
        g.tube(b,STEEL,[(s*7,-8,164),(s*9,-9,170)],[1.25,1.25])
        for i in range(3):
            g.tube(b,STEEL,[(s*(1.5+i*1.25),-13.7,168.4),(s*(1.3+i*1.2),-13.8,165.2)],
                   [.65,.38],6)
    g.plate(b,ARMOR,[(-2.6,-14.5,177),(0,-16.5,173.5),(1,-16.2,169.4),(2.6,-14.4,176),(0,-15.5,180)],.8)
    for s in (-1,1):
        g.plate(b,ARMOR,[(s*.5,-4,191),(s*6,-5,191.8),(s*11,1,187),(s*9,4,183),
                          (s*3,5,187),(s*.6,3,189)],.8)


def mantle(g,role):
    # A continuous folded shoulder cowl with a scalloped, torn hem and unravelled yarn.
    n=78
    rng=random.Random(37)
    rows=[[] for _ in range(6)]
    long=12 if role=="Marksman" else 3
    for i in range(n):
        a=tau*i/n
        side=max(0,-cos(a))
        back=max(0,sin(a))
        tear=rng.uniform(0,3.3)+(5 if i%13==0 else 0)
        drop=6+side*12+back*long+tear
        for j,row in enumerate(rows):
            t=j/(len(rows)-1)
            fold=sin(a*13+t*2)*.95+sin(a*23-t)*.48
            rx=9+t*(11+side*11)+fold
            ry=7+t*(5+back*6)+fold*.65
            row.append((rx*cos(a),-1+ry*sin(a),155+2*sin(a*2)-drop*t+2*sin(t*pi)))
        if i%3==0:
            p=V(rows[-1][-1])
            g.tube("chest",CLOTH,[p,p+V((.5*cos(a),.4*sin(a),-1.7)),
                   p+V((cos(a),sin(a),-rng.uniform(2.5,5)))],[.23,.2,.07],4)
    # closed hem for two-sided cloth with one opaque material
    g.grid("chest",CLOTH,rows+[[(x*.97,y*.97,z+.35) for x,y,z in row] for row in reversed(rows)],True)


def chassis(g,role):
    skull(g)
    g.loft("pelvis",BLACK,[(0,0,86,8,7),(0,0,92,15,10),(0,0,102,14,9),(0,0,106,9,7)])
    for i in range(4):
        g.loft("chest",STEEL,[(0,2,104+4*i,7,5),(0,2,105+4*i,9,7),(0,2,107+4*i,8,6)])
    g.loft("chest",BLACK,[(0,1,113,10,7),(0,1,124,16,9),(0,1,139,22,12),
                          (0,1,147,20,10),(0,0,151,9,7)],22)
    for i in range(6):
        z=114+i*3.8
        g.block("chest",STEEL,(0,-9-(i*.4),z),(3.8,2.7,2.3),.28)
    for i in range(4):
        g.loft("neck",STEEL,[(0,-2.8,151+2*i,5.3,4.8),(0,-2.8,152+2*i,6.3,5.6)])
    for s,side in [(-1,"l"),(1,"r")]:
        def plate(b,t,points,h=1.4):
            p=[(s*x,y,z) for x,y,z in points]
            g.plate(b,t,p if s==1 else p[::-1],h)
        plate("chest",ARMOR,[(1,-12.4,139),(5,-13,132),(14,-11.2,131),
               (20,-8,138),(21,-5,146),(14,-8,149),(4,-11.5,147),(1.7,-12.5,143)],2.1)
        for i in range(3):
            z=115+5*i
            plate("chest",ARMOR,[(2,-9,z),(5,-10.7,z-1),(13+i,-7.6,z+2),
                                 (16+i,-4,z+5),(12,-8,z+5),(3,-11,z+3)],.9)
        plate("pelvis",ARMOR,[(.8,-10,100),(7,-11,89),(13,-7,90),(15,-3,100),(10,-7,104),(2,-9,104)],1.0)
        plate("thigh_"+side,ARMOR,[(6,-6,94),(8,-8.3,84),(13,-7.6,81),(18,-3.8,89),(17,-2,97)],1.1)
        plate("shin_"+side,ARMOR,[(8.7,-6,55),(10,-10.3,49),(14,-11,47.6),
                                 (18.4,-8,52),(17.5,-6.1,58),(12,-6,60)],1.3)
        for i in range(3):
            g.tube("pelvis",BLACK,[(s*(5+i*1.9),-5,113),(s*(6+i*2),-8,108),(s*(8+i*1.3),-6,101)],
                   [1,1.15,1],8)
        g.tube("chest",STEEL,[(s*9,8,116),(s*12,12,123),(s*14,12,142)],[2.1,2.5,2.2])
        for i in range(6):
            g.block("chest",BLACK,(s*13,12,126+i*2.2),(8,6,1.2))
        for i in range(3):
            g.tube("chest",BLACK,[(s*(8+i*2),2,146),(s*(15+i*2),6,136),
                   (s*(12+i*2),7,121),(s*(8+i*2),4,108)],[1,1.4,1.2,1],8)
        for part,r in [("upperarm",5.3),("forearm",4.6),("thigh",7.3),("shin",5.5)]:
            b=part+"_"+side
            a,end,_=bones[b]
            d=end-a
            lateral=V((s,0,0))
            g.oval(b,BLACK,a,(r*1.13,r*1.15,r*1.12))
            g.tube(b,BLACK,[a+d*.06,a+d*.18,a+d*.76,end],[r*.65,r,r*.72,r*.55],14)
            for off in (-1,1):
                q=lateral*r*.57+V((0,off*r*.54,0))
                g.tube(b,STEEL,[a+d*.17+q,a+d*.59+q,a+d*.91+q],[1.15,1.4,.95],10)
            # Overlapping tapered shells leave the pistons visible from behind.
            tangent=d.normalized()
            basis=tangent.cross(V((0,-1,0))).normalized()
            front=basis.cross(tangent).normalized()
            for start,finish,width in ((.13,.50,1.17),(.49,.81,.95)):
                def surface_at(frac,ang,scale):
                    return a+d*frac+(front*cos(ang)+basis*sin(ang))*r*scale
                rows=[]
                for t,k in ((0,.87),(.09,1.04),(.63,1),(.95,.91),(1,.76)):
                    rows.append([surface_at(start+(finish-start)*t,ang,width*k)
                                 for ang in (-1.97,-1.29,-.64,0,.64,1.29,1.97)])
                rows+= [[p+(a+d*finish-p).normalized()*.75 for p in row] for row in reversed(rows)]
                g.grid(b,ARMOR,rows,False)
            g.tube(b,STEEL,[a-lateral*r*1.04,a+lateral*r*1.04],[r*.49,r*.49],12)
            g.tube(b,BLACK,[a-lateral*r*1.12,a-lateral*r*1.03],[r*.25,r*.27],8)
            for fraction in (.33,.70):
                p=a+d*fraction+front*r*1.02
                g.tube(b,STEEL,[p,p+front*.7],[.66,.66],8)
        b="upperarm_"+side
        size=1.22 if role=="Mauler" or (role=="Cleaver" and s==1) else 1
        g.oval(b,BLACK,(s*24,0,146),(8.1*size,9*size,7*size))
        # The pauldron overlaps the upper arm on a dark articulated lip.
        rows=[]
        for z,w,d in ((139,8.5,9.3),(140,10,10.6),(144,10.8,11.1),(148,9.8,10),
                      (151,7.6,8),(153,4,5),(153.4,1,1.4)):
            row=[]
            for j in range(24):
                a=tau*j/24
                outer=cos(a)
                row.append((s*(23.5+w*size*outer),d*size*sin(a),
                            z-2*outer-1.8*max(0,outer)*max(0,(147-z)/8)+.6*sin(3*a)))
            rows.append(row)
        g.grid(b,ARMOR,rows,True,True)
        plate(b,ARMOR,[(27,-9,143),(32,-6,137),(34,-1,135),(34,4,140),(32,3,146),(30,-4,149)],1.0)
        for y in (-5,3):
            g.tube(b,STEEL,[(s*32,y,143),(s*33,y,143)],[1.1,.85],10)
        b="foot_"+side
        g.block(b,BLACK,(s*14,-3,4),(13.5,26,6),.35)
        for j in range(3):
            g.block(b,STEEL,(s*14+(j-1)*4,-15,4),(3.8,6.8,4),.29)
        g.loft(b,ARMOR,[(s*14,-5,5,7,14),(s*14,-5,8,7.3,14),(s*14,-2,12,5.5,9)],16)
        b="hand_"+side
        w=bones[b][0]
        g.block(b,BLACK,(w.x,w.y-3,w.z),(8,8,6))
        for j in range(4):
            p=w+V(((j-1.5)*1.75,-6,1.3))
            g.tube(b,STEEL,[p,p+V((0,-3.5,-.3)),p+V((0,-4.8,-3)),p+V((0,-3.8,-4.5))],
                   [1.02,1.04,.9,.72],8)
        g.tube(b,STEEL,[w+V((-s*3,-1,0)),w+V((-s*5,-3,-2)),w+V((-s*4,-6,-2))],[1.4,1.2,.9])
        for z in (126,138,144):
            g.oval("chest",STEEL,(s*(14 if z!=126 else 9),-10.3,z),(.85,.9,.85),8)
    mantle(g,role)


def loadout(g,role):
    if role=="Mauler":
        for side in ("r","l"):
            b="hand_"+side
            w=bones[b][0]
            g.block(b,ARMOR,(w.x,w.y-4,w.z+1.6),(13,15,9),.26)
            for i in range(4):
                g.block(b,STEEL,(w.x+(i-1.5)*2.9,w.y-11,w.z+1),(2.6,4,5))
        return
    if role=="Cleaver":
        g.tube("forearm_r",BLACK,[(25,-6,121),(11,-20,128),(9,-28,128)],[3.4,3.9,3.3],12)
        g.plate("forearm_r",STEEL,[(10,-19,132),(9,-32,140),(9,-64,134),(9,-44,126),(12,-24,125)],1.2)
        return
    # Compact, fictional receiver and interchangeable game-prop silhouettes.
    b="hand_r"
    first_vertex=len(g.verts)
    g.block(b,BLACK,(11,-32,131),(6.2,9,10))
    g.block(b,STEEL,(11,-42,136),(7.8,30,7))
    g.block(b,BLACK,(11,-21,135.5),(6,17,6.5))
    g.block(b,ARMOR,(11,-9,135),(7,11,8))
    if role=="Scattergun":
        for x in (8.7,13.3):
            g.tube(b,BLACK,[(x,-52,136),(x,-79,136)],[2.4,2.25],14)
        g.block(b,ARMOR,(11,-58,132),(8.5,15,5.7))
        for i in range(5):
            g.block(b,BLACK,(11,-53-i*2.2,132),(8.8,.85,6))
    elif role=="Marksman":
        g.tube(b,BLACK,[(11,-52,136),(11,-76,136),(11,-94,136)],[2.9,1.65,1.6],14)
        g.tube(b,STEEL,[(11,-89,136),(11,-95,136)],[2.4,2.4],12)
        g.block(b,BLACK,(11,-42,141),(3.2,12,5))
        g.tube(b,BLACK,[(11,-32,144),(11,-36,144),(11,-46,144),(11,-54,144)],
               [3.1,2.2,2.2,3.9],16)
        g.oval(b,EYE,(11,-54,144),(2.2,.26,2.2))
    else:
        g.block(b,BLACK,(11,-58,135.8),(6.5,19,7))
        g.tube(b,STEEL,[(11,-66,136),(11,-82,136)],[2.2,1.8],12)
        g.block(b,BLACK,(11,-43,128),(5,8,13))
        for i in range(5):
            g.block(b,STEEL,(11,-52-i*2.8,138.8),(6.8,1.05,1.5))
    # Recess the muzzle face so the blued bore reads at gameplay distances.
    n={"Scattergun":-79,"Marksman":-95,"Rifleman":-82}[role]
    for x in ((8.7,13.3) if role=="Scattergun" else (11,)):
        radius=2.26 if role=="Scattergun" else (2.42 if role=="Marksman" else 1.88)
        g.tube(b,STEEL,[(x,n+.6,136),(x,n-.35,136)],[radius,radius],16)
        g.tube(b,BLACK,[(x,n-.36,136),(x,n-.46,136)],[radius*.72,radius*.71],16)
    for i in range(first_vertex,len(g.verts)):
        g.verts[i]=V(g.verts[i])+V((-6,8,0))


def export(path,objects,animation=False):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects: obj.select_set(True)
    bpy.context.view_layer.objects.active=rig
    bpy.ops.export_scene.fbx(filepath=str(path),use_selection=True,add_leaf_bones=False,
        bake_anim=animation,bake_anim_use_all_actions=False,bake_anim_use_nla_strips=False,
        bake_anim_simplify_factor=0.,axis_forward="-Y",axis_up="Z",use_mesh_modifiers=True,
        mesh_smooth_type="FACE",path_mode="STRIP")


for role in ("Mauler","Cleaver","Scattergun","Marksman","Rifleman"):
    geometry=Shell()
    chassis(geometry,role)
    loadout(geometry,role)
    obj=geometry.finish("SK_"+role)
    export(OUT/("SK_"+role+".fbx"),[rig,obj])
    if role=="Rifleman" and "--inspection-scene" in sys.argv:
        bpy.ops.wm.save_as_mainfile(filepath=str(OUT/"Inspection.blend"))
    bpy.data.objects.remove(obj,do_unlink=True)

# Animation curves are authored in chassis space, then converted to each joint's local axes.
sys.path.insert(0,str(Path(__file__).parent))
sys.dont_write_bytecode = True
from motion import clips, pose_at

for name,frames in clips.items():
    rig.animation_data_clear()
    for p in rig.pose.bones: p.matrix_basis.identity()
    scene.frame_start,scene.frame_end=0,frames
    for f in range(frames+1):
        angles,offset=pose_at(name,f/frames)
        for p in rig.pose.bones:
            axes=p.bone.matrix_local.to_quaternion()
            delta=Euler(tuple(radians(v) for v in angles.get(p.name,(0,0,0)))).to_quaternion()
            p.rotation_quaternion=axes.inverted() @ delta @ axes
            p.keyframe_insert(data_path="rotation_quaternion",frame=f)
            if p.name=="pelvis":
                p.location=axes.inverted() @ V(offset)
                p.keyframe_insert(data_path="location",frame=f)
    rig.animation_data.action.name="A_"+name
    export(OUT/("A_"+name+".fbx"),[rig],True)
