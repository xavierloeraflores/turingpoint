"""Build the original DC-07 Blender scene, FBX kit, collision and placement manifest."""
from pathlib import Path
import math
import random
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
import bpy
from mathutils import Vector

import architecture
import equipment
import landscape
from mesh_library import EXCHANGE, Model, SOURCE, manifest, place, scene


rng = random.Random(7307)
place(landscape.sky_dome())
scene.objects["SM_BasinSky"].hide_render = True
for factory in (landscape.ground,landscape.pool,landscape.ridges,architecture.building,architecture.services):
    place(factory())

rack = equipment.rack()
for y in (2.03,5.24,8.53):
    for i in range(15):
        if i in (6,7,10) or (i==1 and y<3):
            continue
        stagger = .13*(i%5) if y<3 else 0
        place(rack,(-4.3+i*.90,y+stagger,.451),-10 if i>=5 and y<3 else 5 if y<3 else 0)

relay = architecture.relay_house()
place(relay,(13.5,3.48,.0),0,(1,1,1.38))
place(relay,(25.4,-10.25,0),-58,(1.03,.94,.81))
place(relay,(45,18,0),-27,(.74,.74,.76))
place(equipment.pipebridge(),(10.98,-.15,0),-40,(1.13,1,1))
mast = equipment.mast()
for p,s in [((5.1,7.3,8.26),1),((34.0,11,0),1.33),((51,21,0),1.51),((67,16,0),1.16)]:
    place(mast,p,18,(s,s,s))
place(equipment.dish(),(13.48,3.04,10.46),-27,(1.10,1.10,1.10))
chiller = equipment.chiller()
for p,a in [((-12.0,-2.05,0),0),((-16.6,-2.00,0),0),((-11,3.1,8.26),0),
            ((-5.7,3.1,8.26),0),((26,-3.58,0),-90)]:
    place(chiller,p,a)
cab = equipment.switchgear()
for p,a in [((-8.48,-1.03,.0),4),((9.44,-1.25,0),0),
            ((15,-2.35,0),-18),((4.59,-13.5,0),-118),
            ((29.0,5.5,0),177)]:
    place(cab,p,a)
disconnect = equipment.disconnect()
place(disconnect,(-6.52,-1.17,.0),-7)
place(disconnect,(-11.04,-4.68,.0),-14,(.83,.83,.83))
transformer = equipment.transformer()
place(transformer,(4.16,-11.86,0),-68)
place(transformer,(22.6,3.2,0),8)

barrier = equipment.barrier()
for x,y,a in ((-12.35,-5.12,7),(-14.92,-5.13,4),(7.59,-8.87,-33),(9.72,-7.42,-33),
              (16,2.15,90),(23.4,1.8,-75)):
    place(barrier,(x,y,landscape.elevation(x,y)),a)
drum = equipment.drum()
for x,y in ((-12.77,-5.99),(-13.53,-5.91),(-8.18,-2.22),(4.96,-13.87),
            (6.21,-10.16),(15.59,-2.92),(22.9,2.08)):
    place(drum,(x,y,landscape.elevation(x,y)),rng.uniform(0,360))
fence = equipment.fence()
for x,y,a in ((-14.3,-7.1,81),(-14.79,-10.11,81),(-15.25,-13.08,82),
              (9.08,-12.65,-48),(11.08,-14.85,-48),(13.10,-17.09,-48)):
    place(fence,(x,y,landscape.elevation(x,y)),a)

# Run the fractured wall stock out into a talus apron with a clear central
# path into the first rack aisle. Largest pieces sit nearest the source.
slabs = [landscape.fragment(i,True) for i in range(5)]
rocks = [landscape.fragment(i,False) for i in range(5)]
for i in range(325):
    x = rng.uniform(-5.49,7.38)
    y = .41-abs(rng.gauss(0,1.86))
    if abs(x-1.1)<1.15:
        continue
    toe = math.exp(-abs(y+.05)*.71)
    mass = min(1,abs(x-1.1)/3.3)*toe
    s = (.20+.92*rng.random()**2)*(.48+.85*mass)
    z = landscape.elevation(x,y)+mass*rng.uniform(.01,.65)
    place(rng.choice(slabs),(x,y,z),rng.uniform(0,360),(s,s*rng.uniform(.65,1.13),s*rng.uniform(.71,1.4)),
          (rng.uniform(-15,15),rng.uniform(-19,19)))
for x,y,s in ((-3.84,-1.18,1.74),(-3.1,-1.88,1.33),(5.05,-1.37,1.42),(4.41,-.82,1.54)):
    place(rng.choice(slabs),(x,y,.43),rng.uniform(-53,30),(s,s,s*1.21),(6,rng.uniform(19,33)))
place(slabs[3],(-3.93,-.62,.95),-54,(2.22,1.72,.94),(8,32))
place(slabs[0],(5.97,-.44,.79),81,(1.78,1.53,1.22),(-12,24))

for i in range(1300):
    x,y = rng.uniform(-31,36),rng.uniform(-29,16)
    if -21<x<11 and y>-.3 or landscape.bed(x,y)<.64:
        continue
    s = .04+.51*rng.random()**3.7
    if abs(x-.55*y)<3:
        s *= .54
    place(rng.choice(rocks),(x,y,landscape.elevation(x,y)-s*.05),rng.randrange(360),(s,s,s*rng.uniform(.5,.98)))
for x,y,s in ((-12.1,-13.25,.73),(-10.35,-12.11,.57),(-10.92,-12.88,.48),
              (1.73,-10.65,.70),(3.39,-9.71,.56),(12.18,-5.74,.97)):
    place(rng.choice(rocks),(x,y,landscape.elevation(x,y)),rng.randrange(360),(s,s,s*.7))

# Sorted gravel collects along the high-water mark. Small grains share the
# existing stone instances and stay below the character's collision threshold.
for i in range(470):
    y = rng.uniform(-13.6,-4.7)
    x = landscape.channel_x(y) + rng.choice((-1,1))*rng.uniform(.46,2.14)
    if not .5 < landscape.bed(x,y) < 2.45:
        continue
    s = rng.uniform(.032,.18) * (.72+1.1*rng.random()**3)
    place(rng.choice(rocks),(x,y,landscape.elevation(x,y)-s*.045),rng.randrange(360),(s,s,s*.64))
for i in range(230):
    x,y = rng.uniform(-8,9),rng.uniform(-5.7,-.1)
    s = rng.uniform(.032,.19)
    place(rng.choice(slabs),(x,y,landscape.elevation(x,y)),rng.randrange(360),(s,s,s*.63))

bushes = [landscape.scrub(i) for i in range(3)]
for cx,cy,num in [(-12.3,-5.6,26),(-8.1,-2,19),(-13.6,-9,12),(7.5,-9,32),
                  (5.6,-12,21),(12.7,-2.5,18),(24.9,-8.2,34),(-20,-15,28),(33,8,56)]:
    for _ in range(num):
        x,y = rng.gauss(cx,1.05),rng.gauss(cy,.67)
        if y>-.4 and -21<x<11:
            continue
        s = rng.uniform(.45,1.29)
        place(rng.choice(bushes),(x,y,landscape.elevation(x,y)),rng.randrange(360),(s,s,s))

# A disused field manifold under the trestle explains the brine in the wash.
m = Model("CoolantReturn","simple")
m.hull((0,0,.62),(2.84,.92,1.24))
m.box((0,0,.13),(3.21,1.18,.26),"Precast",.05)
for x in (-1.03,1.03):
    m.box((x,0,.46),(.22,.73,.45),"Patina")
m.rod((-1.53,0,.85),(1.57,0,.85),.24,"Oxidized",28)
for x in (-1.48,-.67,.67,1.48):
    m.rod((x,0,.85),(x+.082,0,.85),.31,"Galvanized",24)
    for i in range(8):
        a = i*math.tau/8
        y,z = .274*math.cos(a),.85+.274*math.sin(a)
        m.rod((x-.01,y,z),(x+.10,y,z),.022,"Oxidized",6)
m.rod((0,0,.87),(0,0,1.38),.078,"Galvanized")
equipment.hoop(m,(0,0,1.41),.22,.024,"SafetyOchre")
for i in range(3):
    a = i*math.tau/3
    m.rod((0,0,1.41),(.22*math.cos(a),.22*math.sin(a),1.41),.015,"Oxidized")
m.box((0,-.29,.53),(1.21,.035,.27),"Cabinet")
m.sign(-.58,-.31,.419,1.17,.235,(0,.51,.49,.72))
place(m.finish(),(8.14,-2.31,0),-12)

eye,target = (-14.3,-15.8,1.66),(-.55,0,2.69)
manifest(eye,target)
camera = bpy.data.cameras.new("Service yard arrival")
cam = bpy.data.objects.new(camera.name,camera)
scene.collection.objects.link(cam)
cam.location = eye
cam.rotation_euler = (Vector(target)-Vector(eye)).to_track_quat("-Z","Y").to_euler()
camera.lens, camera.clip_end = 23,2400
scene.camera = cam
# The source scene includes review lighting and packed textures for offline editing.
scene.world = bpy.data.worlds.new("Dry afternoon")
scene.world.use_nodes = True
world = scene.world.node_tree
sky = world.nodes.new("ShaderNodeTexEnvironment")
sky.image = bpy.data.images.load(str(EXCHANGE/"BasinDaylight.hdr"))
world.links.new(sky.outputs[0],world.nodes.get("Background").inputs["Color"])
world.nodes.get("Background").inputs["Strength"].default_value = .00023
sun_data = bpy.data.lights.new("Afternoon sun","SUN")
sun_data.energy,sun_data.angle,sun_data.color = 3.6,math.radians(.65),(1,.80,.62)
sun_object = bpy.data.objects.new(sun_data.name,sun_data)
scene.collection.objects.link(sun_object)
sun_object.rotation_euler = Vector((-.55,.76,-.62)).to_track_quat("-Z","Y").to_euler()
scene.render.engine = "CYCLES"
scene.cycles.samples = 24
scene.cycles.use_denoising = True
scene.render.resolution_x,scene.render.resolution_y = 1440,810
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = "JPEG"
scene.render.filepath = "//ContinuityVault.jpg"
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.file.pack_all()
bpy.ops.wm.save_as_mainfile(filepath=str(SOURCE/"ContinuityVault.blend"),compress=True)
if "--render-review" in sys.argv:
    bpy.ops.render.render(write_still=True)
