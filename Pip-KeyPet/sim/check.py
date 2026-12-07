#!/usr/bin/env python3
"""Smoke check of the headless simulator: Pip follows the finger and the tilt, stays inside the round screen,
every reaction fires from its real input path (touch, accelerometer, buttons), and all 5 Starboy skins render cleanly.
Usage: python3 sim/check.py [path/to/pipsim]"""
import os, re, struct, subprocess, sys, tempfile, wave
from PIL import Image, ImageChops

exe = ".exe" if os.name == "nt" else ""
sim = sys.argv[1] if len(sys.argv) > 1 else os.path.join("build", "pipsim" + exe)
sim_dir = os.path.dirname(sim) or "build"
tmp = tempfile.mkdtemp()

def run(events, secs=1.5, name="x"):
    path = os.path.join(tmp, name + ".ppm")
    out = subprocess.run([sim, "--out", path, "--secs", str(secs), "--events", events],
                         check=True, capture_output=True, text=True).stdout
    status = dict(re.findall(r"(\w+)=(\S*)", out.splitlines()[-1]))
    rgb = Image.open(path).convert("RGB")
    r, g, b = rgb.split()
    out_img = ImageChops.lighter(ImageChops.lighter(r, g), b)
    out_img._rgb = rgb
    return out_img, status

def pupils(img):
    """centroid of the solid yellow Starboy iris or dark-grey classic pupil"""
    src = getattr(img, "_rgb", img)
    def is_pupil(x, y):
        px = src.getpixel((x, y))
        if isinstance(px, tuple):
            r, g, b = px
            if r > 200 and g > 180 and b < 100: return True
            px = max(r, g, b)
        return 12 < px < 45
    inside = lambda x, y: (x - 233) ** 2 + (y - 233) ** 2 < 225 ** 2
    pts = [(x, y) for y in range(3, 463, 2) for x in range(3, 463, 2) if inside(x, y) and all(is_pupil(x + dx, y + dy) for dx, dy in
           ((0, 0), (3, 0), (-3, 0), (0, 3), (0, -3)))]
    return (sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts)) if pts else (233, 233)

def eyes(img):
    """centroid x/y of bright pixels and the farthest one from the screen center"""
    pts = [(x, y) for y in range(0, 466, 2) for x in range(0, 466, 2) if img.getpixel((x, y)) > 128]
    if not pts: return 0, 0, 0
    far = max(((x + 0.5 - 233) ** 2 + (y + 0.5 - 233) ** 2) ** 0.5 for x, y in pts)
    return sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts), far

def check(name, cond, info):
    print(("ok  " if cond else "FAIL") + "  " + name + ("" if cond else f"  {info}"))
    return cond

ok = True
r = subprocess.run([os.path.join(sim_dir, "face_test" + exe)], capture_output=True, text=True)
ok &= check("renderer: no clipped eyes and byte-swap clean across fast and full paths (face_test)", r.returncode == 0, r.stderr.strip())

imgs = {n: run(e, name=n)[0] for n, e in [("left", "0:k5 0.1:d20,233"), ("right", "0:k5 0.1:d446,233"), ("up", "0:k5 0.1:d233,20")]}
left, right, up = (eyes(imgs[n]) for n in ("left", "right", "up"))
pl, pr, pu = (pupils(imgs[n]) for n in ("left", "right", "up"))
ok &= check("looks at the finger", pl[0] < 213 < 253 < pr[0] and pu[1] < 213, (pl, pr, pu))
ok &= check("stays inside the screen", all(e[2] < 231 for e in (left, right, up)), (left, right, up))

# tilt, 360-degree floating horizon, and energy saving
still, _ = run("0:a0,1,0", 1.5, "still")
tilted, _ = run("0:a0,1,0 0.5:a-0.5,0.87,0", 1.5, "tilted")
ok &= check("tilt moves the gaze downhill", pupils(tilted)[0] > pupils(still)[0] + 15, (pupils(still), pupils(tilted)))
side, st_side = run("0:a-1,0,0", 1.8, "side90")
side_pts = [(x, y) for y in range(0, 466, 3) for x in range(0, 466, 3) if side.getpixel((x, y)) > 128]
ok &= check("90-deg sideways: eyes float vertically aligned inside screen",
            bool(side_pts) and eyes(side)[2] < 231 and abs(eyes(side)[0] - 233) < 35 and (max(y for _, y in side_pts) - min(y for _, y in side_pts)) > 150,
            (eyes(side), len(side_pts)))
upside, st_inv = run("0:a0,-1,0", 3.5, "inv180")
ok &= check("180-deg upside down: settles back to upright floating Starboy eyes",
            st_inv["mood"] == "angry" and eyes(upside)[2] > 20 and eyes(upside)[2] < 231, (st_inv["mood"], eyes(upside)))
eco_still, _ = run("0:E1 0:a0,1,0", 1.5, "eco_still")
eco_tilted, _ = run("0:E1 0:a0,1,0 0.5:a-0.5,0.87,0", 1.5, "eco_tilted")
ok &= check("energy saving: the eyes ignore the tilt", abs(pupils(eco_tilted)[0] - pupils(eco_still)[0]) < 5, (pupils(eco_still), pupils(eco_tilted)))
_, st = run("0:E1 0.1:V35 0.5:Q", 1.5)
ok &= check("energy saving: no listening, blowing does nothing", st["reaction"] != "blown" and st["mic"] == "0" and st["eco"] == "1", st)
_, st = run("0.1:V35", 0.5)
ok &= check("without it the mic is wanted", st["mic"] == "1" and st["eco"] == "0", st)

# IMU, mic, battery, touch reactions
_, st = run("0.3:S 1.3:S", 1.6)
ok &= check("shake -> dizzy", st["mood"] == "dizzy", st)
_, st = run("0.2:a0,0,-1", 2.0)
ok &= check("face down -> asleep", st["mood"] == "asleep" and st["face_down"] == "1", st)
_, st = run("0.2:a0,0,-1 1.6:a0,1,0", 2.0)
ok &= check("turned back up -> surprised", st["mood"] == "surprised", st)
img, st = run("0.2:a0,0,-1", 3.0)
ok &= check("face down a second asleep -> the screen goes dark", st["display"] == "0" and eyes(img)[2] == 0, st)
img, st = run("0.2:a0,0,-1 2.6:a0,1,0", 3.0)
ok &= check("turned over -> the screen is back", st["display"] == "1" and eyes(img)[2] > 0, st)
_, st = run("0.2:a0,0,-1 2.6:P", 3.0)
ok &= check("a button wakes the dark screen and does nothing else", st["display"] == "1" and st["screen"] == "pip", st)
_, st = run("0.2:a0,0,-1 2.6:P", 8.5)
ok &= check("still face down: dark again 5 s later", st["display"] == "0", st)
_, st = run("0.2:W", 5.2)
ok &= check("walking counts steps (1.8/s for 5s)", 7 <= int(st["steps"]) <= 10, st)
_, st = run("0.1:V35 0.5:Q", 1.5)
ok &= check("blowing on the mic -> he screws his eyes up", st["reaction"] == "blown", st)
_, st = run("0.1:V85", 1.5)
ok &= check("a loud room is not breath", st["reaction"] != "blown", st)
_, st = run("0:A 0.1:J7", 1.0)
ok &= check("battery under 10% -> tired", st["mood"] == "tired", st)
_, st = run("0.1:J50 0.4:J50+", 1.0)
ok &= check("plugged in -> happy (dinner)", st["reaction"] == "charging", st)
_, st = run("0.2:W0.6", 5.2)
ok &= check("a hard walk, keys swinging, still counts (and is not a shake)", 7 <= int(st["steps"]) <= 10 and st["mood"] != "dizzy", st)
_, st = run("0.2:d233,233 0.25:u 0.5:d233,233 0.55:u 0.8:d233,233 0.85:u", 1.0)
ok &= check("three pokes -> fed up (angry)", st["reaction"] == "fed" and st["mood"] == "angry", st)
_, st = run("0.2:d233,233 0.25:u", 0.4)
ok &= check("one poke -> ouch", st["mood"] == "ouch", st)
stroke = " ".join(f"{0.2 + i * 0.05:.2f}:m{150 if i % 8 < 4 else 320},233" for i in range(70))
_, st = run("0.15:d150,233 " + stroke, 1.5)
ok &= check("stroke -> pet (happy)", st["mood"] == "happy", st)
_, st = run("0.15:d150,233 " + stroke, 3.8)
ok &= check("long stroke -> love", st["mood"] == "love", st)
_, st = run("0.2:p1", 1.0)
ok &= check("bottom button (BOOT) -> meet (curious)", st["mood"] == "curious", st)
_, st = run("0.2:p1", 2.0)
ok &= check("meet ends in like or dislike", st["reaction"] in ("likes", "dislikes", "shy", "wary"), st)

# pet logic & mood tree
r = subprocess.run([os.path.join(sim_dir, "pet_test" + exe)], capture_output=True, text=True)
ok &= check("pet logic over simulated days (pet_test)", r.returncode == 0, r.stderr.strip())
_, st = run("0.2:T8 0.5:F", 1.0)
ok &= check("feeding a hungry pet -> yum", st["reaction"] == "yum", st)
_, st = run("0.3:F", 0.8)
ok &= check("feeding a full pet -> too full", st["reaction"] == "too" and st["mood"] == "nauseous", st)
_, st = run("0:A 0.2:T13", 1.0)
ok &= check("01:00 -> asleep on its own", st["mood"] == "asleep" and st["asleep"] == "1", st)
_, st = run("0.2:T13 0.6:d233,233 0.65:u", 1.0)
ok &= check("poke at night wakes him up", st["reaction"] == "woken" and st["asleep"] == "0", st)
_, st = run("0.2:T21", 1.0)
ok &= check("a day of neglect shows in the mood", st["mood"] in ("angry", "furious", "annoyed", "belligerent", "lonely", "despondent", "hurt", "sad",
                                                                  "bored", "cynical", "gloomy", "nervous", "sick"), st)
_, st = run("0.2:nrage 0.4:A", 1.0)
ok &= check("A returns to the automatic mood", st["auto"] == "1" and st["mood"] != "rage", st)

def pokes(n, t=0.2):
    return " ".join(f"{t + i * 0.25:.2f}:d233,233 {t + i * 0.25 + 0.05:.2f}:u" for i in range(n))
_, st = run(pokes(6), 1.9)
ok &= check("poked on: the second fed-up is furious", st["reaction"] == "fed" and st["mood"] == "furious", st)
_, st = run(pokes(12), 3.4)
ok &= check("poked on and on: swearing", st["reaction"] == "fed" and st["mood"] == "swearing", st)
_, st = run("0:A " + pokes(3), 5.0)
ok &= check("fed up wears off as a minute of annoyed (aftertaste)", st["mood"] == "annoyed" and st["why"] == "3.3", st)
_, st = run("0.05:Kmeet_like=200 0.06:Kmeet_shy=1 0.2:p1", 2.0)
ok &= check("meet: liked, shy", st["reaction"] == "shy" and st["mood"] == "shy", st)
_, st = run("0.05:Kmeet_like=200 0.06:Kmeet_shy=0 0.2:p1", 2.0)
ok &= check("meet: liked -> love", st["reaction"] == "likes" and st["mood"] == "love", st)
_, st = run("0.05:Kmeet_like=-100 0.06:Kmeet_wary=1 0.2:p1", 2.0)
ok &= check("meet: disliked, wary -> suspicious", st["reaction"] == "wary" and st["mood"] == "suspicious", st)
_, st = run("0.05:Kmeet_like=-100 0.06:Kmeet_wary=0 0.2:p1", 2.0)
ok &= check("meet: disliked -> angry", st["reaction"] == "dislikes" and st["mood"] == "angry", st)
_, st = run("0.05:Kmeet_like=-100 " + pokes(3) + " 1.2:p1", 3.0)
ok &= check("meet while annoyed: disliked -> belligerent", st["mood"] == "belligerent", st)
_, st = run("0.1:V35 2.5:V95 2.9:V35", 3.2)
ok &= check("a bang (95 dB over a quiet room) -> shocked", st["reaction"] == "bang" and st["mood"] == "shocked", st)
_, st = run("0.1:V40 2.5:V80 2.9:V40", 3.2)
ok &= check("a smaller bang (80 dB) -> afraid", st["reaction"] == "bang" and st["mood"] == "afraid", st)
_, st = run("0:A 0.1:V35 2.5:V95 2.9:V35", 6.0)
ok &= check("after a bang he stays afraid a while (aftertaste)", st["mood"] == "afraid" and st["why"] == "3.0", st)
_, st = run("0.1:V35 2.5:Q 4:Q", 6.0)
ok &= check("blowing on the mic is no bang", st["base"] != "afraid", st)
_, st = run("0.2:a0,-1,0", 2.0)
ok &= check("held upside down -> puzzled", st["reaction"] == "upside" and st["mood"] == "puzzled", st)
_, st = run("0.2:a0,-1,0 2.0:a0,1,0", 2.6)
ok &= check("turned back over: puzzled no more", st["reaction"] != "upside" and st["mood"] != "puzzled", st)
_, st = run("0.3:a0,0,0 0.6:a0,1,0", 1.2)
ok &= check("dropped (free fall) -> shocked, then afraid", st["reaction"] == "dropped" and st["mood"] == "shocked" and st["base"] == "afraid", st)
_, st = run("0.2:a0,0,-1 1.6:a0,1,0 2.0:a0,0,-1 3.4:a0,1,0", 4.0)
ok &= check("put to bed and picked up twice in a row -> indignant", st["reaction"] == "woke" and st["mood"] == "indignant", st)
_, st = run("0:A 0.2:a0,0,-1 1.6:a0,1,0", 4.0)
ok &= check("just woken: sleepy for a while (situation)", st["mood"] == "sleepy" and st["why"] == "6.0", st)
_, st = run("0.2:T6 0.6:d233,233 0.65:u", 1.2)
ok &= check("back after 6 h, loved enough -> glad", st["reaction"] == "glad" and st["mood"] == "love" and st["base"] == "happy", st)
_, st = run("0.2:T10 0.6:d233,233 0.65:u", 1.2)
ok &= check("back after 10 h, neglected -> sulks (hurt)", st["reaction"] == "sulks" and st["mood"] == "hurt" and st["why"] == "3.1", st)
stroke_late = " ".join(f"{1.05 + i * 0.05:.2f}:m{150 if i % 8 < 4 else 320},233" for i in range(70))
_, st = run("0.2:T10 0.6:d233,233 0.65:u 1.0:d150,233 " + stroke_late, 5.0)
ok &= check("sulking, stroked -> made up", st["why"] != "3.1", st)
for card in ("stoned", "pinkeye"):
    _, st = run(f"0:A 0.2:R{card}", 1.0)
    ok &= check(f"rare card -> {card}", st["mood"] == card and st["why"].startswith("1."), st)
_, st = run("0:A 0.1:J15", 1.0)
ok &= check("battery 15% -> nervous", st["mood"] == "nervous" and st["why"] == "2.3", st)
_, st = run("0:A 0.1:J3", 1.0)
ok &= check("battery 3% -> sick", st["mood"] == "sick" and st["why"] == "2.0", st)
_, st = run("0:A 0.1:J50 0.4:J50+ 0.6:T0.05", 6.0)
ok &= check("on the charger a while -> comfy", st["mood"] == "comfy" and st["why"] == "6.2", st)
_, st = run("0:A 0.2:W", 20.0)
ok &= check("out on a walk -> curious / amazed", st["mood"] in ("curious", "amazed") and st["why"] == "6.1", st)
_, st = run("0.3:F 0.6:F", 1.0)
ok &= check("fed twice when full -> disgusted", st["reaction"] == "enough" and st["mood"] == "disgusted", st)
_, st = run("0.2:T8 0.5:G", 1.0)
ok &= check("bored, offered a game -> yes", st["reaction"] == "play" and st["mood"] == "yes", st)
_, st = run("0.2:T8.5", 1.0)
ok &= check("20:30 -> the evening palettes", st["why"].startswith("7.") and int(st["why"][2:]) >= 4, st)

# yes / no head swing
for name, axis in (("yes", 1), ("no", 0)):
    pos = [eyes(run(f"0:n{name}", 1.5 + i * 0.06, "sw")[0])[:2] for i in range(8)]
    swing = [max(p[k] for p in pos) - min(p[k] for p in pos) for k in (0, 1)]
    ok &= check(f"{name}: the eyes swing {'up and down' if axis else 'side to side'}", swing[axis] > 12 and swing[axis] > 2 * swing[1 - axis], swing)

# Permanent persona, custom RGB colors & mouthless Starboy checks
_, st = run("0.2:k1", 0.6)
ok &= check("default persona is angry with purple sclera and yellow iris", st["persona"] == "angry" and st["sc"] == "8B3DFF" and st["ir"] == "FFE135", st)
img_n, _ = run("0.1:fangry 0.2:nneutral", 1.2, "mouthless")
mouth_band = [img_n.getpixel((x, y)) for y in range(365, 405, 4) for x in range(200, 266, 4)]
white_glints = [1 for y in range(100, 340, 2) for x in range(40, 426, 2) if min(img_n._rgb.getpixel((x, y))) > 230]
ok &= check("no mouth drawn under Starboy eyes", max(mouth_band) == 0, max(mouth_band))
ok &= check("no white glints on Starboy eyes", not white_glints, len(white_glints))
img_c, st = run("0.1:cFF2A6D,00F0FF 0.2:fhappy", 1.2, "custom_colors")
ok &= check("custom colors and happy persona persist", st["persona"] == "happy" and st["sc"] == "FF2A6D" and st["ir"] == "00F0FF", st)

# Starboy pupils & heterochromia checks
for pup in ("normal", "cat", "small", "big", "star"):
    img_p, st = run(f"0.1:Y{pup}", 1.2, f"pup_{pup}")
    _, _, far = eyes(img_p)
    ok &= check(f"pupil preset {pup} renders", st["pupil"] == pup and far > 20 and far < 232, (st["pupil"], far))
for ik in range(1, 7):
    img_i, st = run(f"0.1:I{ik}", 1.4, f"idle_{ik}")
    _, _, far = eyes(img_i)
    ok &= check(f"idle skit {ik} renders cleanly", far > 20 and far < 231, (ik, far))
img_h, st = run("0.1:H1 0.12:c8B3DFF,FFE135 0.14:C0B3B1E,00F0FF", 1.2, "heterochromia")
left_red = sum(img_h._rgb.getpixel((x, 233))[0] for x in range(80, 200, 4))
right_red = sum(img_h._rgb.getpixel((x, 233))[0] for x in range(266, 386, 4))
right_cyan = sum(img_h._rgb.getpixel((x, 233))[1] + img_h._rgb.getpixel((x, 233))[2] for x in range(266, 386, 4))
ok &= check("heterochromia gives distinct left and right eye colors", st["hetero"] == "1" and left_red > right_red * 2 and right_cyan > 500, (left_red, right_red, right_cyan))

# Menu & kept apps navigation
swipe_up = "0.5:d233,360 0.6:m233,260 0.7:m233,150 0.75:u"
_, st = run(swipe_up, 1.2)
ok &= check("upward swipe on Pip opens menu", st["screen"] == "menu", st)
_, st = run("0.2:P 0.7:P", 1.2)
ok &= check("top button: Pip -> menu -> persona", st["screen"] == "persona", st)
_, st = run("0.2:P 0.7:P 1.2:B 1.7:B", 2.2)
ok &= check("bottom button: persona -> menu -> Pip", st["screen"] == "pip", st)
_, st = run("0.2:opersona 0.6:d153,181 0.65:u", 1.2)
ok &= check("persona app: tap 3rd card (happy) -> selects happy and returns to Pip", st["persona"] == "happy" and st["screen"] == "pip", st)
_, st = run("0.2:opupils 0.6:d321,105 0.65:u", 1.2)
ok &= check("pupils app: tap cat card -> selects cat and returns to Pip", st["pupil"] == "cat" and st["screen"] == "pip", st)
_, st = run("0.2:opupils 0.6:d233,233 0.65:u", 1.2)
ok &= check("pupils app: tap wide star card -> selects star and returns to Pip", st["pupil"] == "star" and st["screen"] == "pip", st)
_, st = run("0.2:opupils 0.6:d233,300 0.65:u", 1.2)
ok &= check("pupils app: tap heterochromia toggle -> enables heterochromia", st["hetero"] == "1", st)
for app in ("persona", "pupils", "care"):
    img, st = run(f"0.2:o{app}", 0.9, f"app_{app}")
    lit = sum(1 for y in range(0, 466, 6) for x in range(0, 466, 6) if img.getpixel((x, y)) > 40)
    ok &= check(f"app {app} opens and draws", st["screen"] == app and lit > 20, (st["screen"], lit))

# Sleep & wake
_, st = run("0.05:A", 33)
ok &= check("left alone 30 s: the screen sleeps", st["display"] == "0", st)
_, st = run("34:d233,233 34.1:u", 36)
ok &= check("asleep: a touch wakes him", st["display"] == "1", st)
_, st = run("0:a0,0,1 34:a0,0.6,0.8", 36)
ok &= check("asleep: picked up (turned) wakes him", st["display"] == "1", st)
img, st = run("0.3:Z", 40)
img = img.convert("RGB")
crop = img.crop((120, 170, 346, 210))
vals = crop.get_flattened_data() if hasattr(crop, "get_flattened_data") else crop.getdata()
ok &= check("updating: the notice stays lit until the reset", st["display"] == "1" and img.getpixel((233, 140)) == (0, 0, 0) and max(vals) > (200, 200, 200), st)

# Personas and custom color rendering across moods
for per in ("angry", "happy", "chill", "suspicious", "curious", "love", "rage"):
    for m in ("angry", "happy", "love", "surprised", "asleep"):
        img, st = run(f"0.05:f{per} 0.1:n{m}", 1.5, f"per_{per}_{m}")
        _, _, far = eyes(img)
        ok &= check(f"persona {per} renders mood {m}", st["persona"] == per and st["mood"] == m and far > 20 and far < 232, (st["persona"], st["mood"], far))

# Voice synth
r = subprocess.run([os.path.join(sim_dir, "voice_test" + exe)], capture_output=True, text=True)
ok &= check("voice: all sounds audible, ending, pitched right (voice_test)", r.returncode == 0, r.stderr.strip())
def loudness(events, secs, windows):
    path = os.path.join(tmp, "v.wav")
    subprocess.run([sim, "--out", os.path.join(tmp, "v.ppm"), "--wav", path, "--secs", str(secs), "--events", events], check=True, capture_output=True)
    w = wave.open(path)
    d = struct.unpack(f"<{w.getnframes()}h", w.readframes(w.getnframes()))
    return [(sum(x * x for x in d[int(a * 16000):int(b * 16000)]) / max(1, int((b - a) * 16000))) ** .5 for a, b in windows]
quiet, poked = loudness("0.5:d233,233 0.55:u", 1.0, [(0, .45), (.5, .8)])
ok &= check("silent at rest, a poke says eep", quiet < 50 and poked > 1000, (quiet, poked))
ticks = loudness("0.2:P 0.6:d233,330 0.63:m233,250 0.66:m233,180 0.7:u", 1.6, [(0.3, 0.55), (0.6, 1.2)])
ok &= check("the menu wheel clicks as rows pass, silent before", ticks[0] < 50 and ticks[1] > 200, ticks)
curse = loudness("0:nswearing", 11, [(0, 0.5), (1.2, 4.8), (5.0, 5.5), (6.2, 9.8), (10.0, 10.5)])
ok &= check("swearing: one curse and its beep every 5 s, quiet between", min(curse[0::2]) > 1000 and max(curse[1::2]) < 50, curse)

# All 46 moods render
names = subprocess.run([sim, "--list"], check=True, capture_output=True, text=True).stdout.split()
ok &= check(f"{len(names)} moods, all with a table entry", len(names) >= 40, names)
for n in names:
    img, st = run(f"0:n{n}", 2.0, "m")
    ok &= check(f"mood {n} renders", st["mood"] == n and eyes(img)[2] > 0, st)

print("ok" if ok else "FAILED")
sys.exit(0 if ok else 1)
