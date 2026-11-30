"""Open-frame torso, actuators, segmented limb armour, hands and feet."""
from math import sin, cos, sqrt, pi
from geometry import V,TAU,PAINT,IRON,OXIDE,SCAN,body_point,body_uv,axes,lerp_curve
from rig import JOINTS


def facing(fn,u,v):
    p=fn(u,v)
    n=(fn(u+.04,v)-p).cross(fn(u,v+.04)-p).normalized()
    if n.y>0:n.negate()
    return p,n


def sleeve_chart(a,end,radius,depth):
    def position(u,v):
        p=body_point(u,v,0)
        f=max(0,min(1,(p.z-a.z)/(end.z-a.z)))
        axis=a.lerp(end,f)
        x=(p.x-axis.x)/radius
        p.y=axis.y-depth*sqrt(max(.07,1-min(.975,abs(x))**2))
        return p
    return position


def front_shell(g,bone,outline,fn,s=1,thick=.50,bulge=.36):
    pts=[(96+s*(x-96),y) for x,y in outline]
    g.shell(bone,SCAN,pts,lambda u,v:facing(fn,u,v),lambda u,v:body_uv(body_point(u,v,0)),thick,bulge)


def barrel_case(g,b,m,a,end,r,t0,t1,angle,span,scale0,scale1):
    a,end=V(a),V(end)
    axis=(end-a).normalized()
    front=(V((0,-1,0))-axis*axis.dot(V((0,-1,0)))).normalized()
    side=axis.cross(front)
    def pt(theta,t):
        radial=front*cos(theta)+side*sin(theta)
        width=scale0+(scale1-scale0)*(t-t0)/(t1-t0)
        return a.lerp(end,t)+radial*r*width,radial
    g.shell(b,m,[(angle-span*.72,t0),(angle-span,t0+.055),(angle-span*.94,t1-.065),
                 (angle-span*.52,t1+.008),(angle+span*.49,t1),(angle+span,t1-.055),
                 (angle+span*.84,t0+.045),(angle+span*.43,t0-.009)],pt,None,.45,.32,.8)


def frame_limb(g,b,r,s):
    a,end,_=JOINTS[b]
    d=end-a
    tangent=d.normalized()
    side=V((s,0,0))
    fore=V((0,-1,0))
    g.rod(b,IRON,a+d*.048,end-d*.04,r*.72,r*.55,20)
    for off,sz in ((-.49,.29),(.47,.22)):
        start=a+d*.14+fore*off*r-side*r*.24
        finish=end-d*.105+fore*off*r-side*r*.34
        delta=finish-start
        g.rod(b,OXIDE,start, start+delta*.57,r*sz*1.22,r*sz*1.11)
        g.rod(b,IRON,start+delta*.55,finish,r*sz*.74,r*sz*.65)
        g.turn(b,IRON,start+delta*.54,tangent,[(-.62,r*sz*1.31),(.1,r*sz*1.30),(.65,r*sz*.92)],14)
    for j in range(3):
        q=V((s*(.32+j*.22)*r,r*(.35+j*.08),0))
        p=g.cable(b,IRON,[a+d*.08+q*.6,a+d*.23+q*1.23,
                  a+d*.58+q*1.04,end-d*.08+q*.7],.25+j*.075,8,5,j==1)
        g.turn(b,OXIDE,p[5],tangent,[(-.37,.60),(.37,.60)],9)
    for t in (.18,.76):
        g.turn(b,OXIDE,a+d*t,tangent,[(-.65,r*.76),(-.39,r*.87),(.39,r*.86),(.63,r*.73)],20)


def torso(g):
    g.loft("pelvis",IRON,[(0,.5,105.5,4,4.8),(0,1.2,110,7,5.8),(0,1,117,11,6.6),(0,.3,121.1,9,5.3)],26)
    g.loft("chest",IRON,[(0,2,127,3.2,3.1),(0,1.4,139,5.5,4.6),(0,1,150,10.4,6.9),
                         (0,1,157.6,14,7.8),(0,.7,162.4,8.4,5.1)],28)
    # Floating vertebral rings remain visible through the open abdomen.
    for i in range(11):
        z=117+i*3.8
        b="pelvis" if z<129 else "chest"
        r=2.9+.13*i
        g.turn(b,OXIDE,(0,1.8,z),(0,0,1),[(-1.2,r*.8),(-.78,r*1.1),(-.32,r*1.14),(.03,r*.86),(.95,r*.71)],20)
        for s in (-1,1):
            g.block(b,IRON,(s*(r+.5),2.6,z),(2.2,4.3,2.15),.32)
    for i in range(5):
        z=163+i*2.12
        g.turn("neck",IRON,(0,-1.8,z),(0,0,1),[(-.75,3.6),(-.33,4.35),(.36,4.23),(.81,3.36)],26)
    for s,side in ((1,"r"),(-1,"l")):
        g.hub("pelvis",(s*12.4,.6,117.7),(s,0,0),4.8)
        # Curved costal struts arch from the dorsal rail into the central front spine.
        for i in range(7):
            z=128.5+i*3.75
            width=7.0+i*1.56
            g.cable("chest",OXIDE if i%3==0 else IRON,[(s*3.1,5.8,z+2.5),(s*(width-1),7,z+1.4),
                (s*width,2.6,z),(s*(width-.8),-3.7,z-1.5),(s*(width*.66),-6.5,z-3.5),
                (s*2.2,-5.5,z-4.7)],.68+i*.055,10,4)
            g.block("chest",IRON,(s*2.1,-5.2,z-4.2),(2,3,1.5),.30)
        for i in range(7):
            x=1.8+i*.91
            path=g.cable("chest",IRON if i%4 else OXIDE,[(s*(x+2.9),-6.7,155),(s*(x+5.1),-7.8+i*.20,146.8),
                    (s*(x+3.4),-7.6+i*.22,138),(s*(x+.2),-5.7-i*.14,130.5),(s*x,-4.6,121.1)],
                    .53+(i%3)*.13,10,6,i in (0,4))
            if i in (1,4,5):
                g.turn("chest",OXIDE,path[14],path[15]-path[14],[(-.59,.89),(-.38,1.01),(.39,1.01),(.64,.82)],12)
        for i in range(4):
            g.cable("neck",OXIDE if i==1 else IRON,[(s*(2.4+i*.60),-3.0,175.7),(s*(2.1+i*.71),-3.9,171.5),
                    (s*(3.1+i*.61),-2.3,165.9),(s*(5.6+i*.8),-1.5,161.5)],.32+i*.07,8,5)
        def rib_surface(u,v):
            p=body_point(u,v,0)
            r=lerp_curve([(54,13),(68,18.8),(92,19),(108,15),(129,12)],v)
            p.y=-1.2-9.4*sqrt(max(.055,1-min(.976,abs(p.x)/r)**2))
            return p
        for outline in [
            [(98,78),(106,73),(116,70),(124,74),(128,82),(127,93),(121,96),(117,103),
             (111,102),(106,107),(99,106),(97,97)],
            [(120,105),(126,98),(129,95),(129,104),(124,113),(116,121),(115,115)],
            [(99,109),(106,109),(112,104),(114,107),(111,116),(105,123),(101,120)],
        ]:
            pts=[(96+s*(u-96),v) for u,v in outline]
            g.shell("chest",PAINT,pts,lambda u,v:facing(rib_surface,u,v),None,.81,.67)
        for i in range(3):
            p=V((s*(10.0+i*2.2),-8+i*.8,155.6-i*1.3))
            g.bolt("chest",p,V((s*.25,-1,0)),.33)
        def pelvis_face(u,v):
            p=body_point(u,v,0)
            p.y=-1.3-6.8*sqrt(max(.08,1-min(.96,abs(p.x)/14.8)**2))
            return p
        for outline in (
            [(97.1,161),(104,160),(111,157),(109,167),(104,179),(101,192),(97.1,193)],
            [(111.8,157.8),(123,151),(125,153),(125.6,159.2),(116,164),(109.6,168)],
        ):front_shell(g,"pelvis",outline,pelvis_face,s,.65,.46)
        g.rod("chest",IRON,(s*6,1,157.5),(s*19.8,0,163.8),3.35,3.72,18)


def limbs(g):
    for s,side in ((1,"r"),(-1,"l")):
        upper,fore,thigh,shin,foot=[p+"_"+side for p in ("upperarm","forearm","thigh","shin","foot")]
        for name,r in ((upper,4.60),(fore,3.65),(thigh,5.98),(shin,4.9)):
            frame_limb(g,name,r,s)
        a,elbow,_=JOINTS[upper]
        _,wrist,_=JOINTS[fore]
        hip,knee,_=JOINTS[thigh]
        _,ankle,_=JOINTS[shin]
        for b,p,r in ((upper,a,5.75),(fore,elbow,3.85),(thigh,hip,5.5),(shin,knee,5.5),(foot,ankle,3.95)):
            g.rod(b,IRON,p-V((s*r*.85,0,0)),p+V((s*r*.70,0,0)),r*.83,r*.78,22)
            g.hub(b,p+V((s*r*.68,0,0)),(s,0,0),r*.76)
            g.hub(b,p-V((s*r*.72,0,0)),(-s,0,0),r*.56,.85)
        # Shoulders have open undersides, two overhanging shells and an exposed pivot.
        for i in range(4):
            angle=(-1.08+i*.71)*s
            barrel_case(g,upper,PAINT,a-V((0,0,-4.2)),elbow,7.1,.015,.38,angle,.38,.91,1.03)
        shoulder_fn=sleeve_chart(a+V((0,0,6)),elbow,8.1,6.55)
        for outline in (
            [(135,61.2),(140,62.5),(147,66.4),(153,73.8),(154.6,81.7),(150,78.2),(146,76),(141,69.5),(134,66.2)],
            [(140.3,70.1),(145,74.8),(151.2,83.4),(155.1,89.4),(154.2,96),(150,93.2),(144,85.0),(139.2,80.8)]
        ):front_shell(g,upper,outline,shoulder_fn,s,.66,.56)
        upper_fn=sleeve_chart(a,elbow,5.5,4.7)
        for outline in (
            [(143,92),(148,94),(152.9,105),(153.6,115.7),(150,119.3),(146,112),(142,102)],
            [(152,96),(155.7,100),(159,116),(157.4,122.6),(154.4,119),(154.5,110)]
        ):front_shell(g,upper,outline,upper_fn,s)
        barrel_case(g,upper,PAINT,a,elbow,4.7,.37,.80,pi*s,.59,1.05,.83)
        ffn=sleeve_chart(elbow,wrist,4.9,3.95)
        for outline in (
            [(157,141),(162,140),(166.7,149),(166.5,157.6),(162.3,161.8),(159.2,155)],
            [(165.7,159.5),(169.3,156.5),(171.6,165.2),(175,189.6),(172,191.2),(168.5,179)],
            [(158.8,161.5),(162.9,163.7),(167.3,181.5),(169.6,190.5),(166.5,191),(162.3,177)]
        ):front_shell(g,fore,outline,ffn,s,.44,.33)
        barrel_case(g,fore,PAINT,elbow,wrist,3.9,.20,.68,pi*s,.76,1.24,.90)
        g.turn(fore,IRON,wrist-(wrist-elbow).normalized()*2.1,wrist-elbow,
               [(-1.3,2.75),(-.85,3.25),(.11,3.34),(.54,2.72),(1.2,2.55)],18)
        thigh_fn=sleeve_chart(hip,knee,6.7,5.75)
        for outline in (
            [(121.6,170.3),(126.1,165.6),(131.1,169.0),(135.4,177),(136,191),(132.1,196.1),(123.3,193.2),(120.1,186.4)],
            [(133.6,165.7),(137,164),(140.4,175.5),(142.5,193.4),(139.6,199.1),(137.6,193.2),(137,181.8)],
            [(123.4,196),(131.9,198.4),(136.3,195.8),(139.8,201.8),(139.6,216.6),(134.8,224.5),(125,221.2),(121.7,211.2)],
            [(125.1,223.5),(134.5,226.2),(139,220.8),(139.7,229.6),(138.9,243.4),(127,245.3),(124.4,238)]
        ):front_shell(g,thigh,outline,thigh_fn,s,.65,.46)
        barrel_case(g,thigh,PAINT,hip,knee,6.2,.24,.78,pi*s,.83,1.01,.69)
        g.cable(thigh,IRON,[hip+V((s*2,4,-5)),hip.lerp(knee,.39)+V((s*5,5,0)),
                hip.lerp(knee,.71)+V((s*3.6,3.3,0)),knee+V((s*2,.5,4.5))],.63,9,7,True)
        sfn=sleeve_chart(knee,ankle,6.95,5.9)
        for outline in (
            [(129,259.3),(135,258),(141.7,261.2),(143.6,270.2),(140.6,278.3),(130.3,280.5),(127.2,272.7)],
            [(128.7,289),(134,292.1),(142,288.6),(145,293),(145.7,308.7),(142.7,319.6),(136.5,321.5),(131.3,311.8)],
            [(135,322.4),(142.8,319.9),(144.9,325.4),(144.9,351.7),(146.6,365.4),(138.6,367),(135.4,361.6),(137,344.9)],
            [(146.5,289.3),(149.5,297),(149.4,313.6),(146.8,326.8),(145,322.9),(146.8,309.1)]
        ):front_shell(g,shin,outline,sfn,s,.59,.39)
        barrel_case(g,shin,PAINT,knee,ankle,5.3,.19,.51,pi*s,.70,1.16,.92)
        barrel_case(g,shin,PAINT,knee,ankle,3.85,.51,.92,(pi*.82)*s,.56,1.00,.75)
        # The calf piston runs behind the shin shield into the ankle bearing.
        top=knee.lerp(ankle,.19)+V((s*1.65,3.75,0))
        heel=ankle+V((s*1.0,3.1,1.6))
        mid=top.lerp(heel,.55)+V((s*.3,1.15,0))
        g.rod(shin,IRON,top,mid,1.58,1.36,16)
        g.turn(shin,OXIDE,mid,heel-mid,[(-1.1,1.51),(-.61,1.78),(.63,1.71),(1,1.36)],16)
        g.rod(shin,IRON,mid,heel,1.01,.96,14)
        barrel_case(g,shin,IRON,knee,ankle,4.3,.55,.91,-pi*.35*s,.69,1.05,.76)
        for t in (.87,.92,.97):
            g.turn(shin,OXIDE,knee.lerp(ankle,t),ankle-knee,[(-.41,3.02),(-.22,3.43),(.23,3.34),(.45,2.97)],18)
        for t in (.28,.48,.76):
            p=knee.lerp(ankle,t)+V((s*2.1,-4.8,0))
            g.bolt(shin,p,(s*.10,-1,0),.36)
        foot_parts(g,foot,ankle,s)
        hand_parts(g,side,s)


def foot_parts(g,b,ankle,s):
    x=ankle.x
    # Tarsal frame, heel cup, hinged vamp and three separately plated toe blocks.
    g.loft(b,IRON,[(x,-2.6,1,5.4,10.5),(x,-2.6,2.5,5.6,11.2),(x,-2.1,5.3,5.6,10.6),
                   (x,.2,8.9,4.3,7.5),(x,1.2,14.3,3.5,4.1)],24)
    g.loft(b,OXIDE,[(x,5.7,.8,3.95,3.4),(x,5.5,3.3,4.55,4.05),(x,5.2,7.25,4.08,3.15),
                    (x,4.5,9.4,3.45,2.4)],18)
    g.rod(b,IRON,ankle,(x,.5,6.4),2.7,3.3)
    g.turn(b,OXIDE,ankle-V((0,0,5.2)),(0,0,1),
           [(-.85,2.91),(-.45,3.25),(.42,3.25),(.80,2.89)],18)
    for j in range(3):
        ox=(j-1)*3.65
        y=-14.3-.7*(1-abs(j-1))
        g.loft(b,IRON,[(x+ox,y,.65,1.77,4.0),(x+ox,y,1.5,1.87,4.9),
                       (x+ox,y+.5,4,1.8,4.15),(x+ox,y+1.1,5.4,1.4,3.25)],12)
        g.loft(b,PAINT,[(x+ox,y-.2,2.1,1.85,4.3),(x+ox,y+.1,4.08,1.83,4.15),
                         (x+ox,y+.85,5.75,1.24,3.12)],14)
    for off in (-1,1):
        g.cable(b,IRON,[ankle+V((off*2.3,1.5,0)),(x+off*3.1,3.3,17),
                (x+off*4.3,3.7,12),(x+off*4.7,1.2,7.5),
                (x+off*3.9,-7.6,4.8)],.51,8,5,True)
    for j in range(3):
        y=-9.7+j*3.3
        g.loft(b,PAINT,[(x,y,3.8+j*1.6,4.8,2.7),(x,y,5.6+j*1.65,5.1,2.6),
                         (x,y+.48,6.8+j*2.0,4.2,2.2)],16)
    g.hub(b,(x+s*4.7,3.6,7.5),(s,0,0),2.08,.8)


def hand_parts(g,side,s):
    b="hand_"+side
    wrist=JOINTS[b][0]
    def at(x,y,z):return wrist+V((s*x,y,z))
    g.oval(b,IRON,at(.42,.15,-3.25),(2.9,1.57,3.65),16)
    for j in range(4):
        p=at((j-1.5)*1.26,-.05,-.4)
        g.cable(b,OXIDE,[p,p+V((s*.4,-.8,-1.7)),p+V((s*.7,-1.25,-4.7)),p+V((s*.9,-.65,-6.5))],.31,7,3)
    surface=lambda x,z:(at(x,-1.45,z),V((0,-1,0)))
    for j in range(3):
        x=-1.95+j*1.52
        g.shell(b,PAINT,[(x,-1.15),(x+1.25,-1.38),(x+1.63,-4.85),(x+.55,-5.6),(x-.12,-4.3)],surface,None,.20,.15)
    for finger in ("index","middle","ring","little","thumb"):
        for j in range(1,3 if finger=="thumb" else 4):
            bone=f"{finger}_{j}_{side}"
            a,end,_=JOINTS[bone]
            d=end-a
            radius=(.84 if finger=="thumb" else .68)*(1-.12*(j-1))
            g.turn(bone,IRON,a,d,[(0,radius*.82),(.19,radius),(.53,radius*.85),(d.length*.8,radius*.63)],10)
            g.rod(bone,OXIDE,a+V((s*radius,0,0)),a-V((s*radius,0,0)),radius*.54,n=10)
            g.turn(bone,PAINT,a+d*.19,d,[(0,radius*.76),(.24,radius*.91),
                   (d.length*.51,radius*.79),(d.length*.64,radius*.51)],10)
            if j==(2 if finger=="thumb" else 3):
                g.rod(bone,IRON,a+d*.71,end+d*.10,radius*.64,.19,9)
