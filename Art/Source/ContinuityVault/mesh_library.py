"""Small indexed-mesh authoring tools. Blender space is metres, the yard faces -Y."""
import json
import math
from pathlib import Path

import bpy
from mathutils import Vector


SOURCE = Path(__file__).resolve().parent
EXCHANGE = SOURCE.parents[2] / "Saved/ArtExchange/DC07"
EXCHANGE.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"
assets, placements, materials, specs = {}, [], {}, {}


def material(name, family="", tint=(1,1,1), rough=.7, metal=0, glow=0, tile=2):
    spec = dict(family=family, color=tint, rough=rough, metal=metal, glow=glow, tile=tile)
    specs[name] = spec
    mat = bpy.data.materials.new(name)
    materials[name] = mat
    mat.diffuse_color = (*tint,1)
    mat.use_nodes = True
    tree = mat.node_tree
    bsdf = tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*tint,1)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    def texture(file, raw=False):
        node = tree.nodes.new("ShaderNodeTexImage")
        node.image = bpy.data.images.load(str(EXCHANGE/(file+".png")),check_existing=True)
        if raw:
            node.image.colorspace_settings.name = "Non-Color"
        return node
    if family=="Panorama":
        # The source scene uses this same HDR environment on its world shader.
        pass
    elif family in ("Stencil","Scars"):
        tex = texture(family)
        tree.links.new(tex.outputs["Color"],bsdf.inputs["Base Color"])
        tree.links.new(tex.outputs["Alpha"],bsdf.inputs["Alpha"])
    elif family:
        color = texture(family+"_Base")
        tint_node = tree.nodes.new("ShaderNodeMixRGB")
        tint_node.blend_type = "MULTIPLY"
        tint_node.inputs[0].default_value = 1
        tint_node.inputs[2].default_value = (*tint,1)
        tree.links.new(color.outputs[0],tint_node.inputs[1])
        diffuse = tint_node.outputs[0]
        if name == "Sand":
            survey = texture("WashSurvey")
            survey.extension = "EXTEND"
            uv = tree.nodes.new("ShaderNodeUVMap")
            uv.uv_map = "WashSurvey"
            tree.links.new(uv.outputs[0],survey.inputs[0])
            mix = tree.nodes.new("ShaderNodeMixRGB")
            mix.blend_type = "MULTIPLY"
            mix.inputs[0].default_value = 1
            tree.links.new(diffuse,mix.inputs[1])
            tree.links.new(survey.outputs[0],mix.inputs[2])
            diffuse = mix.outputs[0]
        tree.links.new(diffuse,bsdf.inputs["Base Color"])
        normal = tree.nodes.new("ShaderNodeNormalMap")
        tree.links.new(texture(family+"_Normal",True).outputs[0],normal.inputs["Color"])
        tree.links.new(normal.outputs[0],bsdf.inputs["Normal"])
        channels = tree.nodes.new("ShaderNodeSeparateColor")
        tree.links.new(texture(family+"_ORM",True).outputs[0],channels.inputs[0])
        for pin, prop in (("Green","Roughness"),("Blue","Metallic")):
            tree.links.new(channels.outputs[pin],bsdf.inputs[prop])
    if glow:
        bsdf.inputs["Emission Color"].default_value = (*tint,1)
        bsdf.inputs["Emission Strength"].default_value = glow


material("Precast","Formwork",tile=4.7)
material("Spalled","Core",tile=1.16)
material("Patina","Oxide",tile=2.4)
material("Galvanized","Oxide",(.52,.55,.56),tile=1.3)
material("Oxidized","Iron",tile=1.35)
material("SafetyOchre","Oxide",(1,.57,.14),tile=1.9)
material("Cabinet","Powdercoat",tile=.85)
material("EquipmentTrim","RackFascia")
material("Floor","Formwork",(.42,.43,.41),tile=3)
material("Rubber",tint=(.018,.022,.021),rough=.78)
material("ShadowSteel",tint=(.034,.041,.044),rough=.44,metal=.57)
material("PatchLead",tint=(.026,.078,.12),rough=.56)
material("BlueDiode",tint=(.028,.37,1),rough=.24,glow=5)
material("AmberDiode",tint=(1,.23,.025),rough=.25,glow=3)
material("WorkLight",tint=(.66,.84,1),rough=.31,glow=6)
material("Sand","Alluvium",tile=2.5)
material("Sandstone","Bedding",tile=3.7)
material("DistantStone","Bedding",(.82,.76,.81),tile=21)
material("Brine","Ripple",tile=1.9)
material("Straw",tint=(.32,.205,.078),rough=.92)
material("Sage",tint=(.16,.145,.073),rough=.91)
material("Ink","Stencil")
material("Scaling","Scars")
material("Daylight","Panorama")


class Model:
    def __init__(self, name, collision="none", nanite=False, cull=0):
        self.name = "SM_"+name
        self.spec = dict(collision=collision, nanite=nanite, cull=cull)
        self.vertices, self.faces, self.face_materials, self.uvs = [], [], [], []
        self.smooth, self.slots, self.hulls = [], [], []

    def geometry(self, verts, faces, mat, smooth=False, uvs=None):
        offset = len(self.vertices)
        self.vertices.extend(verts)
        if mat not in self.slots:
            self.slots.append(mat)
        for i, face in enumerate(faces):
            self.faces.append(tuple(v+offset for v in face))
            self.face_materials.append(self.slots.index(mat))
            self.smooth.append(smooth)
            self.uvs.append(uvs[i] if uvs else None)

    def box(self, pos, size, mat, bevel=0):
        """Chamfer long manufactured edges; match end caps to the eight-sided section."""
        x,y,z = pos
        a,b,c = (v/2 for v in size)
        e = min(bevel,a*.45,b*.45,c*.45)
        corners = [(x-a,y-b),(x+a,y-b),(x+a,y+b),(x-a,y+b)]
        if e:
            corners = [(x-a+e,y-b),(x+a-e,y-b),(x+a,y-b+e),(x+a,y+b-e),
                       (x+a-e,y+b),(x-a+e,y+b),(x-a,y+b-e),(x-a,y-b+e)]
        n = len(corners)
        verts = [(u,v,z+h) for h in (-c,c) for u,v in corners]
        faces = [tuple(reversed(range(n))),tuple(range(n,2*n))]
        faces.extend((i,(i+1)%n,n+(i+1)%n,n+i) for i in range(n))
        self.geometry(verts, faces, mat)

    def hull(self, pos, size):
        hull = Model("proxy")
        hull.box(pos,size,"Precast")
        self.hulls.append((hull.vertices,hull.faces))

    def tube(self, path, radius, mat, sides=10):
        points = [Vector(p) for p in path]
        verts, faces = [], []
        previous = None
        for i,p in enumerate(points):
            tangent = (points[min(i+1,len(points)-1)]-points[max(i-1,0)]).normalized()
            if previous is None:
                previous = tangent.cross(Vector((0,0,1) if abs(tangent.z)<.85 else (1,0,0))).normalized()
            u = (previous-tangent*previous.dot(tangent)).normalized()
            v = tangent.cross(u)
            previous = u
            for k in range(sides):
                a = k*math.tau/sides
                verts.append(tuple(p+radius*(math.cos(a)*u+math.sin(a)*v)))
            if i:
                for k in range(sides):
                    j = (k+1)%sides
                    faces.append(((i-1)*sides+k,(i-1)*sides+j,i*sides+j,i*sides+k))
        self.geometry(verts,faces,mat,True)
        self.geometry(verts[:sides], [tuple(reversed(range(sides)))],mat)
        self.geometry(verts[-sides:],[tuple(range(sides))],mat)

    def rod(self,a,b,r,mat,sides=10):
        self.tube((a,b),r,mat,sides)

    def sign(self, x,y,z,w,h, section=(0,0,1,.5), mat="Ink"):
        u0,v0,u1,v1 = section  # Bounds in the atlas measured from the upper left.
        verts = [(x,y,z),(x+w,y,z),(x+w,y,z+h),(x,y,z+h)]
        self.geometry(verts,[(0,1,2,3)],mat,uvs=[[(u0,1-v1),(u1,1-v1),(u1,1-v0),(u0,1-v0)]])

    def finish(self):
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata(self.vertices,[],self.faces)
        mesh.update()
        obj = bpy.data.objects.new(self.name,mesh)
        scene.collection.objects.link(obj)
        for mat in self.slots:
            mesh.materials.append(materials[mat])
        uv = mesh.uv_layers.new(name="Surface")
        for i,poly in enumerate(mesh.polygons):
            poly.material_index, poly.use_smooth = self.face_materials[i], self.smooth[i]
            axes = ((1,2),(0,2),(0,1))[max(range(3),key=lambda k:abs(poly.normal[k]))]
            scale = specs[self.slots[poly.material_index]]["tile"]
            for j,loop in enumerate(poly.loop_indices):
                p = self.vertices[mesh.loops[loop].vertex_index]
                uv.data[loop].uv = self.uvs[i][j] if self.uvs[i] else (p[axes[0]]/scale,p[axes[1]]/scale)
        if self.name == "SM_ServiceWash":
            survey = mesh.uv_layers.new(name="WashSurvey")
            for loop in mesh.loops:
                p = self.vertices[loop.vertex_index]
                survey.data[loop.index].uv = (.5+p[0]/64,.5+p[1]/64)
            mesh.uv_layers.active_index = 0
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        collisions = []
        for i,(vertices,faces) in enumerate(self.hulls):
            data = bpy.data.meshes.new("proxy")
            data.from_pydata(vertices,[],faces)
            proxy = bpy.data.objects.new(f"UCX_{self.name}_{i:02d}",data)
            scene.collection.objects.link(proxy)
            proxy.select_set(True)
            collisions.append(proxy)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.export_scene.fbx(filepath=str(EXCHANGE/(self.name+".fbx")),use_selection=True,
                                 axis_forward="-Y",axis_up="Z",object_types={"MESH"},mesh_smooth_type="FACE",
                                 use_triangles=True,use_tspace=True)
        assets[self.name] = self.spec
        mesh.use_fake_user = True
        for item in [obj]+collisions:
            bpy.data.objects.remove(item,do_unlink=True)
        return self.name


def place(name,pos=(0,0,0),yaw=0,scale=(1,1,1),tilt=(0,0)):
    obj = bpy.data.objects.new(name,bpy.data.meshes[name])
    scene.collection.objects.link(obj)
    obj.location, obj.scale = pos,scale
    obj.rotation_euler = tuple(math.radians(a) for a in (*tilt,yaw))
    placements.append(dict(mesh=name,pos=pos,yaw=yaw,tilt=tilt,scale=scale))


def manifest(eye, target):
    (EXCHANGE/"scene.json").write_text(json.dumps(dict(materials=specs,models=assets,
            placements=placements,eye=eye,target=target),indent=2))
