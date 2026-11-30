"""Centimetre-scale mesh construction for the articulated Revenant master."""
from math import cos, sin, pi, ceil
import random

import bmesh
import bpy
from mathutils import Vector

V=Vector
TAU=2*pi
PAINT, IRON, OXIDE, WEAVE, SCAN, LENS, SCAN_CLOTH = range(7)
SLOTS=("Foundry","RevenantPlates","Mantle","Lens","Drapery")


def body_point(x,v,depth):
    return V(((x-96)*.48,depth,(420-v)*.48))


def body_uv(p):
    x,y,z=p
    return (.5+.25*((x/.48+96)/189),1-(420-z/.48)/425)


def back_uv(p):
    x,y,z=p
    return (.75+.25*((88-x/.48)/183),1-(420-z/.48)/425)


def face_uv(u,v):
    return (u/102*.5,1-v/145*.5)


def side_uv(u,v):
    return (u/129*.5,.5-v/157*.5)


def lerp_curve(points,t):
    for (a,v),(b,w) in zip(points,points[1:]):
        if t<=b:
            return v+(w-v)*max(0,(t-a)/(b-a))
    return points[-1][1]


def spline(points,resolution):
    points=list(map(V,points))
    result=[]
    for i in range(len(points)-1):
        a,b,c,d=points[max(0,i-1)],points[i],points[i+1],points[min(len(points)-1,i+2)]
        for j in range(resolution):
            t=j/resolution
            result.append(.5*((2*b)+(-a+c)*t+(2*a-5*b+4*c-d)*t*t+(-a+3*b-3*c+d)*t*t*t))
    return result+[points[-1]]


def axes(direction):
    d=V(direction).normalized()
    a=d.cross(V((1,0,0)) if abs(d.x)<.85 else V((0,1,0))).normalized()
    return a,d.cross(a)


class Geometry:
    def __init__(self,seed=804):
        self.rng=random.Random(seed)
        self.vertices,self.bones,self.faces,self.uv,self.slots,self.smooth=[],[],[],[],[],[]

    def grid(self,bone,material,rows,wrap=False,cap=False,smooth=True,uv=None,skip=None):
        rows=[list(map(V,row)) for row in rows]
        n,m=len(rows[0]),len(rows)
        base=len(self.vertices)
        for row in rows:
            self.vertices.extend(row)
            self.bones.extend([bone(v) for v in row] if callable(bone) else [bone]*n)
        slot={SCAN:1,WEAVE:2,LENS:3,SCAN_CLOTH:4}.get(material,0)
        u0,v0=self.rng.uniform(.035,.20),self.rng.uniform(.035,.20)
        texel_span=self.rng.uniform(.54,.76)
        def tex(i,j,u,v):
            if uv: return uv[j][i]
            tile=material if material<=WEAVE else 0
            return ((tile%2+u0+u*texel_span)*.5,(1-tile//2+v0+v*texel_span)*.5)
        def polygon(indices,coords):
            self.faces.append(tuple(base+i for i in indices))
            self.uv.append(coords)
            self.slots.append(slot)
            self.smooth.append(smooth)
        steps=n if wrap else n-1
        for j in range(m-1):
            for i in range(steps):
                if skip and skip(i,j):continue
                k=(i+1)%n
                polygon((j*n+i,j*n+k,(j+1)*n+k,(j+1)*n+i),
                        [tex(a,b,u/steps,b/(m-1)) for a,b,u in
                         ((i,j,i),(k,j,i+1),(k,j+1,i+1),(i,j+1,i))])
        if cap:
            for j,order in ((0,list(reversed(range(n)))),(m-1,list(range(n)))):
                if cap=="end" and j==0:continue
                polygon([j*n+i for i in order],[tex(i,j,.5+.47*cos(i*TAU/n),.5+.47*sin(i*TAU/n)) for i in order])

    def loft(self,b,m,rings,n=24):
        self.grid(b,m,[[(x+rx*cos(i*TAU/n),y+ry*sin(i*TAU/n),z) for i in range(n)]
                       for x,y,z,rx,ry in rings],True,True)

    def oval(self,b,m,p,r,n=16):
        x,y,z=p
        rx,ry,rz=r
        self.loft(b,m,[(x,y,z+rz*sin(a),rx*max(.022,cos(a)),ry*max(.022,cos(a)))
                       for a in [-pi/2,-1.24,-.92,-.6,-.3,0,.3,.6,.92,1.24,pi/2]],n)

    def turn(self,b,m,origin,axis,profile,n=20):
        p,d=V(origin),V(axis).normalized()
        u,v=axes(d)
        self.grid(b,m,[[p+d*offset+(u*cos(j*TAU/n)+v*sin(j*TAU/n))*radius for j in range(n)]
                       for offset,radius in profile],True,True)

    def rod(self,b,m,a,c,r0,r1=None,n=12):
        a,c=V(a),V(c)
        self.turn(b,m,a,c-a,[(0,r0),((c-a).length,r1 if r1 is not None else r0)],n)

    def cable(self,b,m,points,r,n=9,samples=5,ribbed=False):
        path=spline(points,samples)
        u,_=axes(path[1]-path[0])
        rows=[]
        for i,p in enumerate(path):
            d=(path[min(i+1,len(path)-1)]-path[max(0,i-1)]).normalized()
            u=(u-u.dot(d)*d).normalized()
            v=d.cross(u)
            radius=r*(1.13 if ribbed and i%3==1 else 1.)
            rows.append([p+radius*(u*cos(j*TAU/n)+v*sin(j*TAU/n)) for j in range(n)])
        self.grid(b,m,rows,True,True)
        return path

    def bolt(self,b,p,axis,r):
        self.turn(b,OXIDE,p,axis,[(-.20,r*1.29),(.08,r*1.30),(.23,r*1.07)],14)
        self.turn(b,IRON,p,axis,[(.1,r),(.38,r),(.47,r*.87),(.47,r*.43),(.36,r*.42)],6)

    def hub(self,b,p,axis,r,depth=1.7):
        d=V(axis).normalized()
        p=V(p)
        self.turn(b,IRON,p,d,[(-depth,r*.86),(-.65*depth,r),(0,r),(.2,r*.96),
                  (.23,r*.79),(.05,r*.76),(.06,r*.69),(.38,r*.66)],28)
        self.turn(b,OXIDE,p,d,[(.30,r*.63),(.50,r*.65),(.64,r*.57),(.60,r*.49)],28)
        self.turn(b,IRON,p,d,[(.48,r*.48),(.72,r*.46),(.76,r*.33)],18)
        u,v=axes(d)
        for i in range(6):
            a=(i+.5)*TAU/6
            self.turn(b,IRON,p+(u*cos(a)+v*sin(a))*r*.87,d,[(.17,r*.071),(.30,r*.062)],6)

    def shell(self,b,m,outline,point,texture=None,thickness=.52,bulge=.58,chips=.65):
        """A chipped plate with a solid oxidised edge and a curved, UV-projected outer face.

        Outline and point() share a local 2D chart. point() returns (position, outward normal).
        """
        points=[V(p) for p in outline]
        center=sum(points,V((0,0)))/len(points)
        boundary=[]
        for i,p in enumerate(points):
            q=points[(i+1)%len(points)]
            length=(point(*q)[0]-point(*p)[0]).length
            steps=max(1,ceil(length/1.4))
            for k in range(steps):
                t=k/steps
                xy=p.lerp(q,t)
                if k and self.rng.random()<.46:
                    xy=xy.lerp(center,self.rng.uniform(.01,.10)*chips)
                boundary.append(xy)
        rows,uvs=[],[]
        for scale,height in ((1,0),(.964,.14),(.79,.62),(.53,.91),(.25,.99),(.035,1)):
            row,row_uv=[],[]
            for xy in boundary:
                flat=center.lerp(xy,scale)
                p,normal=point(*flat)
                row.append(p+normal*(height*bulge))
                if texture:row_uv.append(texture(*flat))
            rows.append(row)
            uvs.append(row_uv)
        # A dark bevel physically separates the shards, including their silhouette.
        back=[point(*xy)[0]-point(*xy)[1]*thickness for xy in boundary]
        self.grid(b,OXIDE,[back,rows[0]],True)
        # Chart projection for a flat material also avoids radial texture pinching.
        if not texture:
            low=V((min(p.x for p in points),min(p.y for p in points)))
            high=V((max(p.x for p in points),max(p.y for p in points)))
            dim=max((high-low).x,(high-low).y,.001)
            ox,oy=self.rng.uniform(.03,.17),self.rng.uniform(.03,.17)
            def local(xy):return ((m%2+ox+.75*(xy.x-low.x)/dim)*.5,(1-m//2+oy+.75*(xy.y-low.y)/dim)*.5)
            uvs=[[local(center.lerp(xy,s)) for xy in boundary] for s in (1,.964,.79,.53,.25,.035)]
        self.grid(b,m,rows,True,"end",True,uvs)

    def block(self,b,m,c,dim,cut=.20):
        x,y,z=c
        w,l,h=[v/2 for v in dim]
        xy=[(-1+cut,-1),(1-cut,-1),(1,-1+cut),(1,1-cut),(1-cut,1),(-1+cut,1),(-1,1-cut),(-1,-1+cut)]
        self.grid(b,m,[[(x+i*w*s,y+j*l*s,z+k*h) for i,j in xy]
                       for k,s in ((-1,.91),(-.88,1),(.88,1),(1,.91))],True,True,False)

    def finish(self,name,rig,materials):
        mesh=bpy.data.meshes.new(name)
        mesh.from_pydata(self.vertices,[],self.faces)
        used=sorted(set(self.slots))
        for slot in used:mesh.materials.append(materials[SLOTS[slot]])
        uv=mesh.uv_layers.new(name="Surface")
        for p,coords,slot,smooth in zip(mesh.polygons,self.uv,self.slots,self.smooth):
            p.material_index=used.index(slot)
            p.use_smooth=smooth
            for i,xy in zip(p.loop_indices,coords):uv.data[i].uv=xy
        bm=bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.recalc_face_normals(bm,faces=bm.faces)
        bm.to_mesh(mesh)
        bm.free()
        mesh.update()
        ob=bpy.data.objects.new(name,mesh)
        bpy.context.scene.collection.objects.link(ob)
        ob.parent=rig
        groups={}
        for i,bind in enumerate(self.bones):
            weights=bind if isinstance(bind,dict) else {bind:1.}
            for b,w in weights.items():
                if w<=0:continue
                if b not in groups:groups[b]=ob.vertex_groups.new(name=b)
                groups[b].add([i],w,"REPLACE")
        mod=ob.modifiers.new("Articulation","ARMATURE")
        mod.object=rig
        return ob
