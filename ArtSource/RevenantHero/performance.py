"""Hero performances in rig centimetres. One locomotion cycle is two footfalls."""
from math import cos, pi, sin
from motion import curve, pose_at

# Clip lengths in frames at 30 Hz. Attack variants retain their kit's contact timing.
GAITS = {"Stalk": (32, 116, .60, 11), "Advance": (32, 116, .60, 11),
         "Run": (25, 196, .45, 23), "RunArmed": (25, 196, .45, 23),
         "Sprint": (22, 254, .35, 34), "SprintArmed": (22, 254, .35, 34)}
BRACED = {"BraceScatter": "Scatter", "BraceBurst": "Burst", "BraceSnipe": "Snipe"}
SECOND_STRIKES = {"Hook", "RisingCut"}
# The exported mesh's +X maps to the character's left after its actor-relative yaw.
ROLLS = {"RollRight": -1, "RollLeft": 1}
TRIPS = {"Trip", "TripArmed"}
CLIPS = {"Watch": 158, "Guard": 142, **{k: v[0] for k, v in GAITS.items()},
         "Crouch": 64, "Reload": 58, "RollRight": 30, "RollLeft": 30,
         "Trip": 38, "TripArmed": 38, "Hook": 26, "RisingCut": 33,
         "BraceScatter": 37, "BraceBurst": 27, "BraceSnipe": 54}


def look(t):
    # The optics settle on a bearing before leading the chassis to the next one.
    return curve(t, (0, 0), (.12, 0), (.24, 1), (.43, .94), (.59, -.76),
                 (.74, -.76), (.88, .10), (1, 0))


def step(t, span, stance, lift):
    # Constant-speed planted foot. The swing meets it with matching velocity.
    t %= 1
    if t < stance:
        return span * (t - stance / 2), 0, 0
    u = (t - stance) / (1 - stance)
    ease = u * u * (3 - 2 * u)
    y = span * (stance / 2 + (1 - stance) * u - ease)
    return y, lift * sin(pi * u) ** 2, 16 * sin(2 * pi * u) * sin(pi * u)


def trip_weights(t):
    pitch = curve(t, (0, 0), (.13, .35), (.39, 1), (.51, .97), (.75, .4), (1, 0))
    catch = curve(t, (0, 0), (.18, 0), (.39, 1), (.58, .91), (.82, 0), (1, 0))
    return pitch, catch


def roll_weights(t):
    tuck = curve(t, (0, 0), (.19, .80), (.34, 1), (.66, 1), (.84, .66), (1, 0))
    turn = curve(t, (0, 0), (.16, .035), (.80, .94), (1, 1))
    return tuck, turn


def body_pose(name, t):
    w = 2 * pi * t
    if name in ("Watch", "Guard"):
        angles, offset = pose_at(name, t)
        gaze = look(t)
        angles.update(chest=(4 + 1.2 * cos(2*w), .7*sin(w), 5*look((t-.035) % 1)),
                      neck=(-3, -2*gaze, 11*gaze), head=(-2+2*sin(w), 2*gaze, 25*gaze))
        return angles, offset
    if name in GAITS:
        fast = name.startswith("Sprint")
        running = fast or name.startswith("Run")
        lean = 16 if fast else 10 if running else 5
        twist = 9 if fast else 7 if running else 4
        gaze = sin(w) * (3 if fast else 5 if running else 10)
        angles = {"pelvis": (0, 2*sin(w), twist*cos(w)),
                  "chest": (lean, -3*sin(w), -1.65*twist*cos(w)),
                  "neck": (-lean*.43, sin(w), gaze*.4),
                  "head": (-lean*.46+1.4*cos(2*w), 0, gaze+.45*twist*cos(w))}
        # Sink over the planted foot, rise through the flight phase.
        return angles, (2.1*cos(w), 0, (-13 if running else -9) - (5 if running else 2)*sin(2*w))
    if name in SECOND_STRIKES:
        coil = curve(t, (0, 0), (.27, 1), (.50, 0), (1, 0))
        drive = curve(t, (0, 0), (.26, 0), (.56, 1), (.66, .92), (1, 0))
        return {"pelvis": (2*drive, 4*coil, -13*coil+14*drive),
                "chest": (7+11*coil-3*drive, -8*coil+6*drive, -24*coil+25*drive),
                "head": (-5-7*coil, 4*coil, 18*coil-18*drive)}, (3*coil, -11*drive, -8*coil-3*drive)
    if name in TRIPS:
        pitch, catch = trip_weights(t)
        return {"pelvis": (30*pitch, 9*catch, -8*catch), "chest": (26*pitch, 2*catch, 7*catch),
                "neck": (-12*catch, 0, 0), "head": (-16*catch, -6*catch, 0),
                "thigh_l": (-82*catch, -8*catch, 0), "shin_l": (118*catch, 0, 0),
                "thigh_r": (21*pitch, 5*catch, 0), "shin_r": (65*pitch, 0, 0),
                "foot_l": (-35*catch, 0, 0)}, (3*catch, -22*pitch, -38*pitch)
    if name in ROLLS:
        direction = ROLLS[name]
        tuck, turn = roll_weights(t)
        angles = {"pelvis": (31*tuck, direction*360*turn, 0), "chest": (53*tuck, direction*9*tuck, 0),
                  "head": (23*tuck, -direction*8*tuck, -direction*12*tuck), "neck": (29*tuck, 0, 0)}
        for s, side in ((1, "r"), (-1, "l")):
            angles["thigh_"+side] = (-(96+direction*s*8)*tuck, -s*8*tuck, 0)
            angles["shin_"+side] = ((128+direction*s*6)*tuck, 0, 0)
            angles["foot_"+side] = (-30*tuck, 0, 0)
        return angles, (0, 0, -48*tuck)
    if name in BRACED or name in ("Crouch", "Reload"):
        base = BRACED.get(name, "Watch")
        angles, _ = pose_at(base, t)
        depth = 1 if name != "Reload" else .91 + .09*sin(pi*t)**2
        angles["chest"] = (angles["chest"][0]+8*depth, -2*depth, angles["chest"][2])
        angles["head"] = (-9*depth, 2, (4*look(t) if name == "Crouch" else 0))
        if name == "Reload":
            attention = sin(pi*t)**2
            angles["head"] = (16*attention-7, -4*attention, -12*attention)
        return angles, (1.5, 2, -40*depth+.55*cos(2*w))
    return pose_at(name, t)
