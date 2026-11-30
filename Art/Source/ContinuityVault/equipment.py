"""DC-07 mechanical plant, switchgear and roof furniture, in metres."""
import math

from mesh_library import Model


def rail(m, a, b, z, height=1.04):
    dx,dy = b[0]-a[0], b[1]-a[1]
    count = max(1,math.ceil(math.hypot(dx,dy)/1.6))
    for i in range(count+1):
        x,y = a[0]+dx*i/count,a[1]+dy*i/count
        m.rod((x,y,z),(x,y,z+height),.032,"Oxidized",8)
        m.box((x,y,z+.045),(.13,.13,.09),"Oxidized")
    for level in (.49,height):
        m.rod((*a,z+level),(*b,z+level),.032,"SafetyOchre",10)


def hoop(m,center,r,wire,mat,axis="z",n=28):
    x,y,z = center
    points = []
    for i in range(n+1):
        a = i*math.tau/n
        u,v = r*math.cos(a),r*math.sin(a)
        points.append((x+u,y+v,z) if axis=="z" else (x+u,y,z+v))
    m.tube(points,wire,mat,6)


def louvers(m,x,y,z,w,h,count):
    m.box((x,y,z),(w,.08,h),"Rubber")
    for i in range(count):
        row = z-h*.5+(i+.5)*h/count
        # A folded lip catches light; the air gap stays dark at grazing angles.
        m.geometry([(x-w*.48,y-.047,row+.016),(x+w*.48,y-.047,row+.016),
                    (x+w*.48,y-.095,row-.014),(x-w*.48,y-.095,row-.014)],
                   [(0,3,2,1)],"Galvanized")
    for side in (-1,1):
        m.box((x+side*w*.5,y-.055,z),(.057,.13,h+.07),"Patina")
        m.box((x,y-.055,z+side*h*.5),(w,.13,.055),"Patina")


def rack():
    m = Model("ReserveRack","simple",cull=88)
    m.hull((0,0,1.11),(.83,1.06,2.22))
    m.box((0,0,.10),(.83,1.03,.20),"Rubber",.025)
    m.box((0,.03,1.19),(.79,.97,2.02),"Cabinet",.024)
    m.box((0,-.477,1.17),(.737,.066,1.99),"Rubber")
    for side in (-1,1):
        m.box((side*.375,-.514,1.18),(.041,.09,1.99),"Galvanized",.009)
    for i in range(16):
        z = .305+i*.108
        m.box((0,-.521,z),(.68,.075,.094),"ShadowSteel",.01)
        v = .5+.125*(i%4)
        m.sign(-.334,-.559,z-.044,.668,.088,(0,v,1,v+.125),"EquipmentTrim")
        if i%5 != 4:
            for j in range(4):
                x = -.254+j*.14
                m.box((x,-.566,z),(.124,.017,.061),"Cabinet",.006)
                u,v = ((i+j)%2)*.5,(j%2)*.25
                m.sign(x-.061,-.575,z-.029,.122,.058,(u,v,u+.5,v+.25),"EquipmentTrim")
                m.box((x-.041,-.579,z),(.009,.015,.04),"Galvanized")
                if (i+j)%5 in (1,3):
                    m.box((x+.037,-.578,z+.012),(.016,.005,.009),"BlueDiode")
        else:
            for j in range(13):
                m.box((-.245+j*.038,-.561,z),(.019,.007,.036),"Rubber")
        m.box((.291,-.568,z+.014),(.039,.012,.016),"AmberDiode" if i in (5,13) else "BlueDiode")
    m.box((0,-.51,2.035),(.67,.077,.117),"Cabinet",.01)
    m.box((-.087,-.554,2.035),(.37,.012,.021),"BlueDiode")
    for i in range(4):
        z = 1.77-i*.22
        # Jumper leads plug into the patch shelf and loop back to a side channel.
        x = -.21+i*.041
        m.box((x,-.581,z),(.035,.038,.028),"ShadowSteel")
        m.box((.34,-.549,z-.14),(.029,.035,.023),"Rubber")
        cable = []
        for j in range(17):
            t = j/16
            sag = math.sin(t*math.pi)
            cable.append((x+(.34-x)*t,-.598+.032*t-.060*sag,z-.14*t-(.10+.016*i)*sag))
        m.tube(cable,.0036,"PatchLead",6)
    for z in (.40,1.,1.60):
        louvers(m,0,.495,z,.62,.34,7)
    return m.finish()


def chiller():
    m = Model("AirCooledChiller","simple",nanite=True)
    m.hull((0,0,1.15),(4.32,1.93,2.30))
    for x in (-1.78,1.78):
        for y in (-.74,.74):
            m.box((x,y,.31),(.24,.26,.62),"Oxidized")
            m.box((x,y,.085),(.46,.45,.17),"Precast",.03)
    m.box((0,0,.65),(4.39,1.99,.19),"Oxidized",.03)
    m.box((0,0,1.46),(4.27,1.86,1.58),"Patina",.06)
    for x in (-1.54,-.52,.52,1.54):
        louvers(m,x,-.944,1.48,.95,1.31,27)
        for side in (-1,1):
            for z in (.91,2.04):
                m.rod((x+side*.44,-1.037,z),(x+side*.44,-1.059,z),.019,"ShadowSteel",6)
    for x in (-1.07,1.07):
        m.rod((x,0,2.25),(x,0,2.30),.70,"Rubber",40)
        for i in range(7):
            a = i*math.tau/7
            blade = [(x+r*math.cos(a+b),r*math.sin(a+b),2.307+dz)
                     for r,b,dz in ((.09,0,0),(.60,.08,.012),(.55,.60,.02),(.18,.52,0))]
            m.geometry(blade,[(0,1,2,3)],"Galvanized")
        for r in (.21,.34,.47,.60,.71):
            hoop(m,(x,0,2.35),r,.012,"Oxidized")
        for i in range(4):
            a = i*math.pi/4
            m.rod((x-.7*math.cos(a),-.7*math.sin(a),2.35),
                  (x+.7*math.cos(a),.7*math.sin(a),2.35),.012,"Galvanized",6)
        m.rod((x,0,2.3),(x,0,2.38),.14,"Patina")
    return m.finish()


def switchgear():
    m = Model("Switchgear","simple",cull=105)
    m.hull((0,0,.91),(1.84,.72,1.82))
    m.box((0,0,.1),(1.90,.8,.2),"Oxidized",.035)
    m.box((0,0,.96),(1.80,.68,1.65),"Galvanized",.025)
    for x in (-.59,0,.59):
        m.box((x,-.361,.96),(.562,.06,1.57),"Patina",.015)
        m.box((x,-.401,1.44),(.345,.04,.185),"Cabinet",.01)
        for dx in (-.08,.08):
            m.rod((x+dx,-.425,1.445),(x+dx,-.446,1.445),.048,"ShadowSteel",14)
        m.box((x+.17,-.416,.96),(.036,.065,.19),"Oxidized",.005)
        louvers(m,x,-.398,.41,.34,.23,5)
        for z in (.55,1.4):
            m.box((x-.246,-.398,z),(.04,.05,.13),"Galvanized")
    m.box((0,0,1.82),(1.90,.78,.08),"Oxidized",.024)
    m.box((.0,-.4,1.11),(.48,.022,.22),"SafetyOchre")
    m.sign(-.205,-.413,1.016,.43,.19,(0,.75,.32,.988))
    return m.finish()


def disconnect():
    """A stripped incoming cabinet, with an open bay alongside the sealed breaker."""
    m = Model("IncomingDisconnect","simple",cull=105)
    m.hull((0,0,.98),(1.34,.65,1.96))
    m.box((0,0,.13),(1.48,.80,.26),"Precast",.035)
    m.box((0,.24,1.10),(1.34,.12,1.72),"Cabinet")
    for side in (-1,1):
        m.box((side*.64,-.04,1.10),(.055,.61,1.73),"Galvanized",.014)
        m.box((0,-.04,1.10+side*.84),(1.34,.62,.069),"Galvanized")
    m.box((.32,-.36,1.10),(.58,.069,1.65),"Cabinet",.023)
    m.box((.11,-.425,1.07),(.045,.073,.23),"Galvanized")
    m.box((.32,-.402,1.53),(.37,.025,.24),"SafetyOchre")
    m.sign(.16,-.42,1.43,.33,.19,(0,.75,.32,.988))
    for i in range(3):
        x = -.49+i*.15
        m.box((x,.14,1.16),(.055,.075,1.36),"Oxidized")
        for z in (.88,1.40):
            m.rod((x,.13,z),(x,-.06,z),.049,"Rubber",10)
            for j in range(3):
                m.rod((x,.08-j*.047,z),(x,.06-j*.047,z),.071,"Cabinet",12)
        m.box((x,-.13,1.14),(.075,.12,.35),"ShadowSteel",.008)
        m.tube([(x,-.14,.94),(x,-.19,.75),(x+.031,-.18,.55),(x+.06,-.06,.30)],.028,"Rubber",10)
    for z in (.47,1.67):
        m.box((-.32,.061,z),(.58,.13,.078),"Galvanized")
    # The missing dead-front cover has been propped against the weather side.
    lid = [(-.71,-.48,.16),(-.71,.15,.16),(-.93,.11,1.17),(-.93,-.52,1.17)]
    m.geometry(lid+[(x-.025,y,z) for x,y,z in lid],
               [(0,1,2,3),(7,6,5,4),(0,4,5,1),(1,5,6,2),(2,6,7,3),(3,7,4,0)],"Patina")
    return m.finish()


def drum():
    m = Model("SalvageDrum","simple",cull=68)
    m.hull((0,0,.432),(.49,.49,.864))
    for z1,z2,r,mat in ((.012,.86,.286,"Oxidized"),(.018,.045,.299,"Patina"),
                         (.273,.301,.302,"Oxidized"),(.56,.588,.302,"Oxidized"),(.845,.874,.299,"Patina")):
        m.rod((0,0,z1),(0,0,z2),r,mat,28)
    m.rod((.13,.062,.871),(.13,.062,.884),.044,"ShadowSteel",8)
    return m.finish()


def transformer():
    m = Model("OilTransformer","simple",nanite=True)
    m.hull((0,0,1.15),(2.82,1.58,2.30))
    m.box((0,0,.14),(3.05,1.94,.28),"Precast",.065)
    m.box((0,0,1.16),(2.34,1.32,1.75),"Galvanized",.095)
    for side in (-1,1):
        for j in range(26):
            x = -.99+j*.079
            m.box((x,side*.79,1.16),(.039,.36,1.17),"Oxidized",.014)
        for z in (.60,1.71):
            m.rod((-1.08,side*.81,z),(1.08,side*.81,z),.064,"Galvanized",12)
        m.box((side*1.03,0,.35),(.15,1.47,.15),"Oxidized")
    m.box((0,0,2.06),(2.48,1.45,.106),"Patina",.044)
    for x in (-.83,-.18,.47):
        m.rod((x,.08,2.09),(x,.08,2.57),.072,"ShadowSteel",14)
        for j in range(5):
            z = 2.16+j*.077
            m.rod((x,.08,z),(x,.08,z+.038),.125-.006*j,"Cabinet",16)
        m.rod((x,.08,2.57),(x,.08,2.66),.034,"Oxidized")
        m.tube([(x,.08,2.64),(x+.08,.32,2.75),(x+.12,.66,2.56),
                (x+.17,.87,2.17),(x+.19,.85,1.69)],.022,"Rubber",8)
    m.box((1.22,-.08,1.67),(.29,.61,.70),"Patina",.03)
    m.box((.64,-.986,1.49),(.54,.035,.27),"SafetyOchre")
    m.sign(.39,-1.006,1.37,.49,.22,(0,.75,.32,.988))
    return m.finish()


def barrier():
    m = Model("BlastBarrier","complex",cull=100)
    profile = [(-.37,0),(.37,0),(.37,.15),(.18,.66),(.14,1.00),(-.14,1),(-.18,.66),(-.37,.15)]
    n = len(profile)
    verts = [(x,y,z) for x in (-1.18,1.18) for y,z in profile]
    faces = [tuple(reversed(range(n))),tuple(range(n,n*2))]
    faces += [(i,(i+1)%n,n+(i+1)%n,n+i) for i in range(n)]
    m.geometry(verts,faces,"Precast")
    for x in (-.75,.75):
        m.tube([(x-.075,0,.98),(x-.075,0,1.075),(x+.075,0,1.075),(x+.075,0,.98)],.017,"Oxidized",8)
    return m.finish()


def dish():
    m = Model("DownlinkDish","simple",nanite=True)
    m.hull((0,0,.68),(1,1,1.36))
    m.box((0,0,.10),(1.55,1.32,.20),"Precast",.05)
    m.rod((0,0,.2),(0,0,1.47),.18,"Oxidized")
    # Paraboloid in a tilted local frame. Formed petals meet at the rear hub.
    from mathutils import Vector
    center = Vector((0,0,1.81))
    axis = Vector((-.25,-.73,.635)).normalized()
    u = axis.cross(Vector((0,0,1))).normalized()
    v = axis.cross(u)
    def point(r,a,offset=0):
        return tuple(center+u*(r*math.cos(a))+v*(r*math.sin(a))+axis*(.178*r*r+offset))
    segments = 44
    rings = [.025,.36,.78,1.18,1.55,1.89]
    verts = [point(r,i*math.tau/segments) for r in rings for i in range(segments)]
    faces = [(k*segments+i,(k+1)*segments+i,(k+1)*segments+(i+1)%segments,k*segments+(i+1)%segments)
             for k in range(len(rings)-1) for i in range(segments)]
    m.geometry(verts,faces,"Patina",True)
    m.geometry([point(r,i*math.tau/segments,-.028) for r in rings for i in range(segments)],
               [tuple(reversed(f)) for f in faces],"Galvanized",True)
    for i in range(16):
        a = i*math.tau/16
        m.tube([point(r,a,.012) for r in rings],.009,"Oxidized",6)
        m.tube([point(r,a,-.052) for r in rings],.032,"Oxidized",6)
    m.tube([point(1.89,i*math.tau/segments) for i in range(segments+1)],.031,"Galvanized",8)
    focus = center+axis*1.58
    for i in range(3):
        m.rod(point(1.72,i*math.tau/3),focus,.026,"Galvanized")
    m.rod(focus-axis*.15,focus+axis*.16,.094,"ShadowSteel")
    return m.finish()


def mast():
    m = Model("RadioMast","none",cull=320)
    def leg(k,z):
        a = k*math.tau/3
        r = .64 - .033*z
        return r*math.cos(a), r*math.sin(a), z
    for k in range(3):
        m.rod(leg(k,0),leg(k,9.4),.061,"Galvanized",10)
        for i in range(10):
            z = i*.92
            m.rod(leg(k,z),leg(k+1,z),.035,"Oxidized",6)
            m.rod(leg(k,z),leg(k+1,z+.92),.032,"Oxidized",6)
            m.rod(leg(k+1,z),leg(k,z+.92),.024,"Oxidized",6)
    for i in (-1,1):
        m.rod((0,0,7.4),(i*.65,0,7.4),.04,"Galvanized")
        m.box((i*.65,0,7.85),(.23,.16,1.42),"Patina",.025)
    m.rod((0,0,8.7),(0,0,10.61),.031,"Oxidized")
    return m.finish()


def pipebridge():
    m = Model("PipeBridge","complex",nanite=True)
    length = 14
    m.box((length/2,0,4.71),(length,1.72,.13),"Galvanized")
    for y in (-.83,.83):
        rail(m,(0,y),(length,y),4.81)
        for z in (4.05,4.65):
            m.box((length/2,y,z),(length,.12,.15),"Oxidized")
        for i in range(10):
            x = i*1.4
            m.rod((x,y,4.12),(x+1.4,y,4.61),.050,"Oxidized",6)
            m.rod((x,y,4.12),(x,y,4.61),.052,"Patina",6)
    for y,r in ((-.47,.18),(.24,.25)):
        m.rod((0,y,3.85),(length,y,3.85),r,"Oxidized",18)
        for i in range(8):
            x = .45+i*1.83
            m.rod((x,y,3.85),(x+.075,y,3.85),r+.053,"Galvanized",18)
    for x in (.6,length-.6):
        for y in (-.75,.75):
            m.box((x,y,2.02),(.20,.19,4.04),"Oxidized")
            m.box((x,y,.18),(.54,.58,.36),"Precast",.025)
            m.rod((x,y,3.3),(x+(.64 if x<1 else -.64),y,4.06),.075,"Oxidized",6)
        m.box((x,0,3.52),(.18,1.84,.17),"Oxidized")
    return m.finish()


def fence():
    m = Model("PerimeterMesh","simple",cull=68)
    m.hull((0,0,.98),(3.02,.075,1.96))
    for x in (-1.5,1.5):
        m.tube([(x,0,0),(x,0,2.2),(x,-.13,2.43)],.046,"Galvanized")
    for z in (.10,2.13,2.41):
        m.rod((-1.5,-.12 if z>2.2 else 0,z),(1.5,-.12 if z>2.2 else 0,z),.021,"Oxidized")
    for d in (-1,1):
        for i in range(-14,26):
            x = i*.155
            lo,hi = sorted(((-1.48-x)/d,(1.48-x)/d))
            lo,hi = max(0,lo),min(2.04,hi)
            if hi-lo > .04:
                m.rod((x+d*lo,d*.009,lo+.08),(x+d*hi,d*.009,hi+.08),.007,"Galvanized",4)
    return m.finish()
