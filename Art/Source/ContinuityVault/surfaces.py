"""Bake the DC-07 surface library into the FBX exchange. Run with NumPy and Pillow."""
import math
from pathlib import Path
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0,str(Path(__file__).resolve().parent))
from drainage import bed

OUT = Path(__file__).resolve().parents[3] / "Saved/ArtExchange/DC07"
OUT.mkdir(parents=True, exist_ok=True)
rng = np.random.default_rng(7041)
N = 1024


def field(cols, rows=None):
    """Smooth periodic noise, with independent horizontal and vertical wavelengths."""
    rows = rows or cols
    values = rng.integers(0, 256, (rows, cols), dtype=np.uint8)
    img = Image.fromarray(np.pad(values, 2, mode="wrap"))
    img = img.resize((N, N), Image.Resampling.BICUBIC, box=(2, 2, cols+2, rows+2))
    return np.asarray(img, dtype=np.float32) / 255


def unit(a):
    return np.clip(a, 0, 1)


def mix(a, b, t):
    t = t[..., None]
    return np.asarray(a) * (1-t) + np.asarray(b) * t


def save(name, data):
    Image.fromarray(np.uint8(unit(data)*255 + .49)).save(OUT / (name + ".png"), compress_level=4)


def surface(name, diffuse, height, roughness, metallic=0, ao=1):
    save(name+"_Base", diffuse / 255)
    dx = np.roll(height, 1, 1) - np.roll(height, -1, 1)
    dy = np.roll(height, -1, 0) - np.roll(height, 1, 0)
    norm = np.sqrt(1 + dx*dx + dy*dy)
    save(name+"_Normal", np.stack((dx/norm, dy/norm, 1/norm), -1)*.5+.5)
    save(name+"_ORM", np.stack(np.broadcast_arrays(ao, roughness, metallic, height)[:3], -1))


def concrete():
    cloud = .5*field(5) + .29*field(17) + .21*field(54)
    grain = field(420)
    runoff = unit((.6*field(65, 3)+.4*field(144, 8)-.53)*3)
    stain = runoff*(.26 + .74*field(7, 3))
    pits = unit((grain + field(175)*.42 - .97)*4)
    eroded = unit((.56*field(9) + .20*field(35) + .24*grain - .62)*7)
    fissures = Image.new("L", (N, N))
    pen = ImageDraw.Draw(fissures)

    def crack(x, y, angle, length, branches):
        for k in range(length):
            angle += rng.normal(0, .25)
            step = rng.uniform(3, 16)
            nx, ny = x+step*math.cos(angle), y+step*math.sin(angle)
            for ox in (-N, 0, N):
                for oy in (-N, 0, N):
                    pen.line((x+ox,y+oy,nx+ox,ny+oy), fill=145+int(85*k/length),
                             width=max(1, int((1-k/length)*2.4)))
            x, y = nx, ny
            if branches and k in (7, 19):
                crack(x,y,angle+rng.choice([-.9,.9]),length//3,False)
    for _ in range(5):
        crack(rng.uniform(0,N),rng.uniform(0,N),rng.uniform(0,6.28),rng.integers(18,61),True)
    crack_mask = np.asarray(fissures)/255
    color = mix((113,99,83),(208,197,172),unit((cloud-.14)*1.45))
    color = mix(color,(101,65,37),stain*.7)
    color = mix(color, mix((92,88,80),(174,157,133),grain), eroded*.83)
    height = .45*cloud + .19*grain - .52*pits - .50*eroded - .83*crack_mask
    surface("Formwork", color + ((grain-.5)*23 - pits*36 - crack_mask*66)[...,None],
            height, .68 + .24*grain, ao=1-.32*pits-.46*crack_mask)


def ferrous():
    patches = .47*field(6) + .24*field(23) + .18*field(71) + .11*field(350)
    bare = unit((patches-.48)*16)
    oxide = .46*field(11) + .34*field(83) + .20*field(433)
    grain = field(330)
    rust = mix((54,36,29),(194,109,48),unit((oxide-.26)*2.1))
    runoff = unit((field(91,5)-.44)*1.45)*field(10)
    plate = mix((109,112,106),(190,181,151),field(11)) - (runoff*56)[...,None]
    color = mix(plate,rust,bare)
    surface("Oxide",color+((grain-.5)*19)[...,None],.22*grain+bare*(oxide*.66-.43),
            .46 + .39*bare+.08*grain, .47*(1-bare)+.04, 1-.2*bare*(1-grain))
    surface("Iron",mix((49,49,46),(132,75,42),unit((patches-.30)*2.3))+
            ((grain-.5)*23)[...,None],grain*.26+oxide*.19,.47+.36*oxide,.68-.56*oxide)
    scuff = unit((.72*field(8,295)+.28*grain-.79)*5)*field(10)
    coat = mix((36,44,49),(64,71,73),patches)
    surface("Powdercoat",mix(coat,(117,121,118),scuff),.15*grain-.31*scuff,.41+.17*grain,.24+.47*scuff)


def geology():
    cloud = .52*field(7)+.30*field(29)+.18*field(117)
    grain = field(460)
    y, x = np.mgrid[0:N,0:N]/N
    phase = 2*np.pi*(y*17+x*3+field(4)*1.6 + field(13)*.22)
    ripples = (.5+.5*np.cos(phase))**2.8 * (.32+.68*field(7))
    gravel = unit((field(252)*.66+field(94)*.34-.75)*6)
    color = mix((151,111,78),(216,178,127),unit(cloud*1.2))
    # Embedded angular grit has a separate height field and occluded crevices.
    stones = Image.new("L",(N,N))
    draw = ImageDraw.Draw(stones)
    for _ in range(8900):
        px,py = rng.uniform(0,N,2)
        r = .6+rng.pareto(3.3)*2.1
        r = min(r,11)
        a = rng.uniform(0,6.28)
        points = [(px+r*math.cos(a+k*1.257),py+r*.71*math.sin(a+k*1.257)) for k in range(5)]
        for dx in ((0,N) if px<r else (0,-N) if px>N-r else (0,)):
            for dy in ((0,N) if py<r else (0,-N) if py>N-r else (0,)):
                draw.polygon([(u+dx,v+dy) for u,v in points],fill=int(rng.uniform(60,220)))
    flint = np.asarray(stones)/255
    color += ((grain-.5)*29 + ripples*12 - gravel*34 - flint*47)[...,None]
    surface("Alluvium",color,.36*grain+.85*ripples+.75*gravel+.74*flint,.82+.15*grain,ao=1-.18*gravel-.2*flint)
    layers = (.5+.5*np.cos(2*np.pi*(y*21+x*2+field(4)*1.2)))**7
    matrix = unit((.62*cloud+.38*grain-.24)*2.25)
    surface("Bedding",mix((100,78,67),(190,153,118),matrix) - (layers*15)[...,None],
            .74*matrix+.30*layers,.74+.21*grain,ao=.86+.14*matrix)
    aggregate = unit((field(96)+.45*field(249)-.68)*3.75)
    cavities = unit((.61*field(63)+.39*grain-.68)*5.5)
    cement = mix((79,74,68),(158,149,133),cloud)
    color = mix(cement,mix((54,50,44),(201,191,173),grain),aggregate)
    color *= (1-.41*cavities)[...,None]
    surface("Core",color,.48*matrix+aggregate*.89-cavities*.64,.82+.14*grain,
            ao=1-.20*(1-aggregate)*grain-.27*cavities)
    ripple = np.sin(2*np.pi*(y*31+x*5+.40*field(6))) * (.10+.30*field(7))
    surface("Ripple",mix((25,24,20),(44,39,32),cloud),ripple*.11,.045+.043*cloud)


def yard_survey():
    # UV1 covers a unique 64m square. UV0 supplies repeating grain underneath.
    global N
    N = 2048
    yy,xx = np.mgrid[0:N,0:N].astype(np.float32)
    x,y = (xx+.5)*64/N-32,32-(yy+.5)*64/N
    coarse,medium,fine = field(17),field(72),field(469)
    wear = unit((.55*coarse+.28*medium+.17*fine-.38)*2.1)
    color = mix((254,250,237),(169,166,160),wear*.82)
    for center in (-3.65,-1.88,2.32,4.09):
        axis = center+.46*y+.009*y*y+.20*np.sin(y*.37)
        d = x-axis
        width = np.exp(-(d/.19)**4)
        bars = .5+.5*np.cos((y*6.45+abs(d)*2.4)*2*np.pi)
        color *= (1-width*(.035+.16*bars)*(.26+.74*medium))[...,None]
    b = bed(x,y,np.sin)
    moisture = unit((1.55-b+.30*medium+.18*coarse)*.9)
    color = mix(color,(93,89,80),moisture*(.69+.23*fine))
    # Feather to neutral beyond the review yard so the clamped border is continuous.
    interior = unit((32-np.maximum(abs(x),abs(y)))/4)
    save("WashSurvey",mix((255,255,255),color,interior)/255)
    N = 1024


def weathering():
    y,x = np.mgrid[0:N,0:N]/N
    u = (x%.5)*2
    fine,mid,large = field(450),field(90),field(11)
    broken = .55*large+.25*mid+.20*fine
    edge = 1-((u-.5)/.48)**2-((y-.48)/.45)**2
    patch = unit((edge-.35+1.85*(broken-.52))*7)
    core = mix((78,75,68),(159,150,129),unit((fine*.58+mid*.42-.2)*1.5))
    rust = unit((field(80,3)*.67+field(217,8)*.33-.34)*2.7)
    streak = unit((1-abs(u-.48)*2.2)*2)*unit((1-y-rust*.36)*2)*rust
    streak *= unit(y*19)*unit((1-y)*9)
    color = np.where((x<.5)[...,None],core,mix((100,70,42),(155,98,48),field(39,4)))
    alpha = np.where(x<.5,patch,streak)
    save("Scars",np.dstack((color/255,alpha)))


def rack_faces():
    """Drive carriers and switch faceplates share one full-size equipment trim sheet."""
    albedo = Image.new("RGB",(N,N),(61,68,71))
    relief = Image.new("L",(N,N),145)
    paint,cut = ImageDraw.Draw(albedo),ImageDraw.Draw(relief)
    ink_color,metal = (187,189,176),(111,119,118)
    try:
        font = ImageFont.truetype("consola.ttf",16)
    except OSError:
        font = ImageFont.load_default(size=16)
    for row in range(2):
        for col in range(2):
            x,y = col*512,row*256
            paint.rounded_rectangle((x+9,y+9,x+502,y+246),radius=15,outline=metal,width=5)
            for j in range(8):
                for k in range(13):
                    px,py = x+87+k*18+(j%2)*8,y+40+j*19
                    hole = (px,py,px+9,py+8)
                    paint.ellipse(hole,fill=(18,23,24))
                    cut.ellipse(hole,fill=44)
            paint.rounded_rectangle((x+326,y+46,x+464,y+148),radius=9,fill=(35,39,39),outline=metal,width=3)
            paint.text((x+337,y+53),("SAS","NVMe")[row],font=font,fill=ink_color)
            paint.text((x+337,y+79),("3.84 TB","7.68 TB")[col],font=font,fill=ink_color)
            for j in range(39):
                px = x+336+j*3
                if rng.random()<.68:
                    paint.line((px,y+110,px,y+134),fill=ink_color,width=1+j%2)
            paint.text((x+88,y+202),f"DC07  /  FRU  48{row}7-{col}1",font=font,fill=ink_color)
            for px,py in ((x+35,y+37),(x+477,y+218)):
                paint.ellipse((px-7,py-7,px+7,py+7),fill=metal)
                paint.line((px-4,py,px+4,py),fill=(27,29,29),width=2)
                cut.ellipse((px-6,py-6,px+6,py+6),fill=184)
    for i in range(4):
        y = 512+i*128
        paint.rectangle((0,y,1023,y+127),fill=(46+i*3,52+i*3,53+i*3))
        paint.line((12,y+117,1012,y+117),fill=metal,width=2)
        paint.text((35,y+19),("RESERVE COMPUTE","FABRIC SWITCH","STORAGE NODE","POWER SHELF")[i],
                   font=font,fill=ink_color)
        for j in range(32):
            x = 46+j*24
            paint.rounded_rectangle((x,y+66,x+15,y+85),radius=3,fill=(19,22,23),outline=metal)
            cut.rectangle((x+2,y+68,x+13,y+83),fill=35)
        paint.text((848,y+55),f"DC-07 / {i+1:02d}",font=font,fill=ink_color)
    fine = field(460)
    color = np.asarray(albedo,dtype=np.float32)+((fine-.5)*11)[...,None]
    depth = np.asarray(relief,dtype=np.float32)/255
    surface("RackFascia",color,.08*fine+1.8*depth,.42+.18*fine,.54,.70+.29*depth)


def ink():
    # Four signs share one masked map. Artwork is baked at build time.
    atlas = Image.new("RGBA",(2048,1024))
    d = ImageDraw.Draw(atlas)
    def label(x,y,s,size,color):
        for family in ("bahnschrift.ttf","DejaVuSans-Bold.ttf"):
            try:
                font = ImageFont.truetype(family,size)
                break
            except OSError:
                font = ImageFont.load_default(size=size)
        d.text((x,y),s,font=font,fill=color,anchor="lt")
    black = (49,48,43,255)
    ivory = (213,202,166,255)
    # Striped peak with a negative-space break, painted onto the original concrete.
    for points in [[(45,421),(133,268),(166,326),(111,421)],
                   [(147,244),(206,142),(365,421),(303,421),(206,252),(182,301)],
                   [(179,354),(208,305),(276,421),(216,421)]]:
        d.polygon(points,fill=black)
    label(395,105,"DC-07",300,black)
    label(407,399,"DESERT DATA CENTER",82,black)
    label(29,553,"COOLANT RETURN   /   04",64,ivory)
    label(32,656,"EMERGENCY RESERVE",34,ivory)
    label(30,793,"CAUTION",65,black)
    label(31,892,"LIVE BUS   //   480 V",37,black)
    label(1056,591,"B  /  07",106,ivory)
    label(1056,820,"AISLE   03",72,ivory)
    rgba = np.array(atlas)
    wear = .65*field(400)+.35*field(26)
    opacity = 1-unit((wear-.55)*4)
    rgba[:,:,3] = (rgba[:,:,3]*np.tile(opacity,(1,2))*.92).astype(np.uint8)
    Image.fromarray(rgba).save(OUT/"Stencil.png")


if __name__ == "__main__":
    concrete()
    ferrous()
    geology()
    ink()
    weathering()
    yard_survey()
    rack_faces()
    from sky import bake
    bake(OUT/"BasinDaylight.hdr")
