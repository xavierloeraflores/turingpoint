"""Build two PBR atlases and a repeating linen weave from the turnaround sheet.

Usage: python bake.py <output directory>
"""
from pathlib import Path
import sys

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates
from scipy.interpolate import LinearNDInterpolator

OUT = Path(sys.argv[1])
OUT.mkdir(parents=True, exist_ok=True)
sheet = Image.open(Path(__file__).with_name("Turnaround.png")).convert("RGB")
rng = np.random.default_rng(6707)
LANCZOS = Image.Resampling.LANCZOS


def field(shape, spacing):
    h,w=shape
    grid=rng.integers(0,256,(max(2,h//spacing),max(2,w//spacing)),dtype=np.uint8)
    return np.asarray(Image.fromarray(grid).resize((w,h), Image.Resampling.BICUBIC),np.float32)/255


def luminance(rgb):
    return rgb[...,0]*.27+rgb[...,1]*.56+rgb[...,2]*.17


def normal_map(height, strength):
    dy,dx=np.gradient(height)
    xyz=np.stack((-dx*strength,dy*strength,np.ones_like(dx)),-1)
    return (xyz/np.linalg.norm(xyz,axis=-1,keepdims=True)*.5+.5)*255


def as_image(data):
    return Image.fromarray(np.clip(data,0,255).astype(np.uint8))


def fine_grain(shape):
    return field(shape,3)*.42+field(shape,11)*.27+field(shape,28)*.14+rng.random(shape,dtype=np.float32)*.17


def photo_tile(box, size=1024):
    # Overlapping, mirrored patches preserve the actual pores/pigment of the sample
    # while breaking up its small repeat. Feather in linear space.
    swatch=sheet.crop(box)
    total=np.zeros((size,size,3),np.float32)
    coverage=np.zeros((size,size,1),np.float32)
    stride=size//4
    width=stride*2
    window=np.maximum(np.outer(np.hanning(width),np.hanning(width)),.0001).astype(np.float32)[...,None]
    for y in range(-stride,size,stride):
        for x in range(-stride,size,stride):
            patch=swatch.rotate(90*int(rng.integers(4)),expand=True)
            if rng.integers(2): patch=patch.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
            patch=np.asarray(patch.resize((width,width),LANCZOS),np.float32)
            y0,x0=max(0,y),max(0,x)
            y1,x1=min(y+width,size),min(x+width,size)
            sect=np.s_[y0-y:y1-y,x0-x:x1-x]
            total[y0:y1,x0:x1]+=patch[sect]*window[sect]
            coverage[y0:y1,x0:x1]+=window[sect]
    return total/coverage


def save_atlas(name, size, regions):
    maps=[Image.new("RGB",size) for _ in range(3)]
    for offset,data in regions:
        for atlas,channel in zip(maps,data):
            atlas.paste(as_image(channel),offset)
    for atlas,suffix in zip(maps,("Base","Normal","ORM")):
        atlas.save(OUT/f"T_{name}_{suffix}.png",compress_level=4)


def tile_material(tile):
    n=1024
    shape=(n,n)
    grit=fine_grain(shape)
    y,x=np.mgrid[:n,:n]
    boxes=[(937,767,1018,847),(1042,768,1120,846),(833,768,914,846),(1145,768,1225,845)]
    base=photo_tile(boxes[tile],n)
    lum=luminance(base)
    rel=lum/np.maximum(gaussian_filter(lum,22),10)
    grain=(grit-.48)*15
    if tile==0:
        # Bone-coloured enamel, exposed primer, dark iron and oxidised pits.
        rust=np.clip((base[...,0]-base[...,2]-14)/32+(85-lum)/80,0,1)
        base=base*1.18+np.array([16,16,14])+grain[...,None]
        rough=.48+.36*rust+.14*grit
        metal=.12+.38*np.exp(-((lum-62)/15)**2)*(1-rust)
        height=rel*.75+(1-rust)*.55+grit*.32
    elif tile==1:
        base=base*1.04+np.array([13,14,14])+grain[...,None]*.55
        rough=.28+.37*grit+.11*(1-np.clip(rel,0,1))
        metal=.79+grit*.17
        height=rel*.32+grit*.16
    elif tile==2:
        base=base*1.12+np.array([8,7,6])+grain[...,None]*.6
        rough=.47+.37*grit
        metal=.42+.35*(1-grit)
        height=rel*.64+grit*.52
    else:
        thread=np.sin((x+1.35*np.sin(y*.12))*.92)*np.cos(y*.91)
        base=(base*1.30+[6,6,5])*(1+.13*thread)[...,None]+grain[...,None]*.4
        rough=.87+.12*grit
        metal=np.zeros(shape)
        height=.45*rel+.37*thread+grit*.19
    orm=np.stack((np.clip(.89+.10*rel,.68,1),rough,metal),-1)*255
    return base,normal_map(height,1.65),orm


# Front skull landmarks correspond to the orthographic head and the sheet's large
# three-quarter portrait. The latter supplies the fine damage on the face plates.
front_points=[
    (1,1),(100,1),(1,144),(101,144),(53,4),(32,12),(80,12),
    (12,38),(30,31),(57,22),(81,27),(93,36),(32,46),(49,58),(60,53),(86,50),
    (16,66),(31,72),(50,78),(61,80),(78,72),(91,67),(36,77),(75,77),
    (21,88),(42,90),(52,96),(57,99),(66,91),(86,86),
    (26,100),(39,105),(44,119),(52,118),(58,118),(73,111),(82,99),
    (34,126),(46,137),(54,140),(65,138),(74,124)]
portrait_points=[
    (26,-17),(286,-2),(46,319),(188,340),(172,-14),(111,-4),(210,-5),
    (65,69),(104,53),(164,34),(199,41),(232,54),(114,84),(149,130),(177,121),(222,127),
    (74,145),(105,158),(144,180),(170,189),(205,179),(229,170),(108,170),(198,190),
    (78,185),(118,202),(144,210),(157,218),(177,210),(213,203),
    (89,215),(113,229),(126,262),(134,262),(151,266),(175,244),(200,219),
    (99,275),(118,306),(135,310),(150,309),(164,280)]


def frontal(size):
    original=np.asarray(sheet.crop((15,516,117,661)).resize(size,LANCZOS),np.float32)
    portrait=np.asarray(sheet.crop((279,0,563,346)),np.float32)
    y,x=np.mgrid[:size[1],:size[0]]
    u,v=x*102/size[0],y*145/size[1]
    coords=LinearNDInterpolator(front_points,portrait_points)(u,v)
    mask=np.isfinite(coords[...,0])
    coords=np.nan_to_num(coords)
    aligned=np.stack([map_coordinates(portrait[...,i],[coords[...,1],coords[...,0]],order=1,mode="nearest") for i in range(3)],-1)
    mix=(mask*np.clip((v-8)/20,0,1)*.76)[...,None]
    # Preserve the front view's eye cavities, panel boundaries and silhouette.
    base_l=luminance(original)
    aligned_l=luminance(aligned)
    matched=aligned*(np.clip(gaussian_filter(base_l,17)/np.maximum(gaussian_filter(aligned_l,17),12),.62,1.48))[...,None]
    return original*(1-mix)+matched*mix


def projected(box, size, face=False):
    rgb=frontal(size) if face else np.asarray(sheet.crop(box).resize(size,LANCZOS),np.float32)
    lum=luminance(rgb)
    grit=fine_grain(lum.shape)
    # Lift the diffuse shadow floor and remove broad illumination. The normal and
    # packed response maps retain the chipped enamel / exposed substrate transition.
    broad=gaussian_filter(lum, max(8,size[0]/50))
    reflectance=rgb*(.72+.28*np.clip(94/np.maximum(broad,15),.66,2.5))[...,None]
    reflectance=reflectance*1.14+[11,10,8]
    cavity=np.clip((lum-7)/38,0,1)
    enamel=np.clip((lum-48)/60,0,1)
    rust=np.clip((rgb[...,0]-rgb[...,2]-9)/51,0,1)
    pock=np.clip((grit-.64)*4.5,0,1)
    reflectance=reflectance*(1-.25*pock[...,None])+((grit-.47)*21)[...,None]
    height=np.log1p(lum)*.33+enamel*.37+grit*.25-pock*.27
    ao=.69+.28*cavity+.05*grit
    rough=.43+.22*enamel+.20*rust+.11*grit
    metal=(1-enamel)*(.72-.35*rust)+.085*enamel
    return reflectance,normal_map(height,2.1),np.stack((ao,rough,metal),-1)*255


save_atlas("Foundry", (2048,2048), [(((i%2)*1024,(i//2)*1024),tile_material(i)) for i in range(4)])
save_atlas("RevenantPlates",(2048,2048),[
    ((0,0),projected(None,(1024,1024),True)),
    ((0,1024),projected((270,515,399,672),(1024,1024))),
    ((1024,0),projected((597,9,786,434),(512,2048))),
    ((1536,0),projected((1350,9,1533,434),(512,2048)))])


def woven_linen():
    n=1024
    y,x=np.mgrid[:n,:n]
    patch=photo_tile((1145,768,1225,845),n)
    # Feather the boundaries into the middle of the same swatch for tiling.
    for axis,pos in ((1,x),(0,y)):
        distance=np.minimum(pos,n-1-pos)
        blend=np.clip(distance/116,0,1)[...,None]
        patch=patch*blend+np.roll(patch,n//2,axis=axis)*(1-blend)
    fiber_x=np.cos(2*np.pi*x/8 + .57*np.sin(2*np.pi*y/64))
    fiber_y=np.cos(2*np.pi*y/8 + .66*np.sin(2*np.pi*x/128))
    crossing=np.sin(2*np.pi*(x+y)/16)
    weave=(fiber_x*(1+crossing)+fiber_y*(1-crossing))*.5
    fleck=rng.normal(0,.7,(n,n))
    luma=luminance(patch)
    base=(patch*.95 + [7,6,5])*(1+.13*weave[...,None]) + fleck[...,None]
    relief=weave*.29+.11*np.log1p(luma)+.037*fleck
    orm=np.stack((.91+.055*weave, .90+.055*fiber_x, np.zeros_like(x)),-1)*255
    return base,normal_map(relief,1.55),orm


save_atlas("Linen",(1024,1024),[((0,0),woven_linen())])
