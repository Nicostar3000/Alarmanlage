import math, os, sys
import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Poly3DCollection

OUT = sys.argv[1]
MOD = os.path.join(OUT, "modelle")
IMG = os.path.join(OUT, "bilder")
os.makedirs(MOD, exist_ok=True)
os.makedirs(IMG, exist_ok=True)

# ---------- Geometrie (mm; x quer durch die Tuer, y Tiefe, z hoch) ----------
def box(x0, x1, y0, y1, z0, z1):
    v = [(x0,y0,z0),(x1,y0,z0),(x1,y1,z0),(x0,y1,z0),
         (x0,y0,z1),(x1,y0,z1),(x1,y1,z1),(x0,y1,z1)]
    q = [(0,3,2,1),(4,5,6,7),(0,1,5,4),(2,3,7,6),(1,2,6,5),(3,0,4,7)]
    tris = []
    for a,b,c,d in q:
        tris.append((v[a],v[b],v[c]))
        tris.append((v[a],v[c],v[d]))
    return tris

def cyl(c, r, length, axis, n=28):
    """Zylinder, Start bei c, Richtung axis ('x','y','z', mit Vorzeichen '+x','-y')."""
    sign = -1 if axis[0] == "-" else 1
    ax = axis[-1]
    idx = {"x": (1,2,0), "y": (0,2,1), "z": (0,1,2)}[ax]
    def p(u, v, w):
        pt = [0,0,0]
        pt[idx[0]], pt[idx[1]], pt[idx[2]] = u, v, w
        return tuple(pt[i] + c[i] for i in range(3))
    tris = []
    for i in range(n):
        a0, a1 = 2*math.pi*i/n, 2*math.pi*(i+1)/n
        u0, v0 = r*math.cos(a0), r*math.sin(a0)
        u1, v1 = r*math.cos(a1), r*math.sin(a1)
        L = sign*length
        tris.append((p(u0,v0,0), p(u1,v1,0), p(u1,v1,L)))
        tris.append((p(u0,v0,0), p(u1,v1,L), p(u0,v0,L)))
        tris.append((p(0,0,L), p(u0,v0,L), p(u1,v1,L)))
        tris.append((p(0,0,0), p(u1,v1,0), p(u0,v0,0)))
    return tris

class Model:
    def __init__(self): self.parts = []   # (name, color, tris)
    def add(self, name, color, tris): self.parts.append((name, color, tris))
    def extend(self, other):
        self.parts += other.parts

def write_stl(path, model, name):
    with open(path, "w", newline="\n") as f:
        f.write(f"solid {name}\n")
        for _, _, tris in model.parts:
            for a, b, c in tris:
                n = np.cross(np.subtract(b, a), np.subtract(c, a))
                l = np.linalg.norm(n)
                n = n / l if l else n
                f.write(f" facet normal {n[0]:.4f} {n[1]:.4f} {n[2]:.4f}\n  outer loop\n")
                for p in (a, b, c):
                    f.write(f"   vertex {p[0]:.2f} {p[1]:.2f} {p[2]:.2f}\n")
                f.write("  endloop\n endfacet\n")
        f.write(f"endsolid {name}\n")

# ---------- Bauteile ----------
C_WALL, C_FRAME = "#cfd3d8", "#a8744a"
C_PCB, C_BLK, C_METAL = "#1d5fa8", "#2b2b2f", "#b9bec6"
C_GREEN, C_RED, C_YEL = "#2e8b57", "#d64545", "#e8b83a"
C_BEAM = "#e8453c"
HOEHEN = [300, 700, 1100, 1500]

def hcsr04(cx, cy, cz, d="+x"):
    """HC-SR04: Platine 45x20x15, zwei Schallwandler Ø16 + Pins (Blickrichtung d)."""
    m = Model()
    if d == "+x":
        m.add("hcsr04_platine", C_PCB, box(cx, cx+4, cy-22.5, cy+22.5, cz-10, cz+10))
        for s in (-1, 1):
            m.add("hcsr04_wandler", C_METAL, cyl((cx+4, cy+s*12.5, cz), 8, 12, "+x"))
            m.add("hcsr04_wandler_front", C_BLK, cyl((cx+16, cy+s*12.5, cz), 6.2, 1, "+x"))
        m.add("hcsr04_pins", C_YEL, box(cx-8, cx, cy-5, cy+5, cz-9, cz+9))
    return m

def tuerrahmen():
    m = Model()
    # Wand links/rechts/oben
    m.add("wand_links",  C_WALL, box(-500, -100, -60, 60, 0, 2300))
    m.add("wand_rechts", C_WALL, box(1000, 1500, -60, 60, 0, 2300))
    m.add("wand_oben",   C_WALL, box(-100, 1000, -60, 60, 2100, 2300))
    # Zarge
    m.add("zarge_links",  C_FRAME, box(-100, 0, -66, 66, 0, 2100))
    m.add("zarge_rechts", C_FRAME, box(900, 1000, -66, 66, 0, 2100))
    m.add("zarge_oben",   C_FRAME, box(-100, 1000, -66, 66, 2000, 2100))
    m.add("boden", "#8c9097", box(-500, 1500, -300, 300, -20, 0))
    return m

def sensoren():
    m = Model()
    for h in HOEHEN:
        m.extend(hcsr04(0, 0, h))
    return m

def strahlen():
    m = Model()
    for h in HOEHEN:
        m.add("messlinie", C_BEAM, box(20, 900, -2, 2, h-2, h+2))
    return m

def aussenkasten():
    m = Model()
    cx = 1140
    y0 = -66
    m.add("gehaeuse", "#3a3d44", box(cx-85, cx+85, y0-45, y0, 990, 1330))
    # Kamera
    m.add("kamera_ring", C_BLK, cyl((cx, y0-45, 1270), 18, 8, "-y"))
    m.add("kamera_linse", "#101820", cyl((cx, y0-53, 1270), 11, 4, "-y"))
    m.add("kamera_glanz", "#6fa8ff", cyl((cx, y0-57, 1270), 4, 1, "-y"))
    # Klingel
    m.add("klingel_ring", C_METAL, cyl((cx, y0-45, 1190), 14, 4, "-y"))
    m.add("klingel_knopf", C_YEL, cyl((cx, y0-49, 1190), 10, 6, "-y"))
    # Tastenfeld 4x4
    for r in range(4):
        for c in range(4):
            x = cx + (c-1.5)*34
            z = 1120 - r*32 + 0
            col = "#e8e8ea"
            if (r, c) == (3, 0): col = C_RED
            if (r, c) == (3, 2): col = C_GREEN
            m.add("taste", col, box(x-12, x+12, y0-52, y0-45, z-12, z+12))
    return m

def innenseite():
    m = Model()
    cx = 1140
    y0 = 66
    m.add("hauptknoten", "#3a3d44", box(cx-110, cx+110, y0, y0+55, 1280, 1420))
    m.add("buzzer", C_BLK, cyl((cx-60, y0+55, 1350), 11, 9, "+y"))
    m.add("buzzer_loch", "#555", cyl((cx-60, y0+64, 1350), 2, 1, "+y"))
    m.add("status_led", C_GREEN, cyl((cx+60, y0+55, 1350), 4, 3, "+y"))
    m.add("innentaster_platte", "#3a3d44", box(cx-30, cx+30, y0, y0+14, 1040, 1100))
    m.add("innentaster", C_RED, cyl((cx, y0+14, 1070), 12, 6, "+y"))
    return m

def wegweiser_kabel():
    return Model()

def breadboard():
    m = Model()
    # Breadboard 165 x 55
    m.add("breadboard", "#e9e6dc", box(0, 165, 0, 55, 0, 9))
    m.add("rille", "#c9c5b6", box(2, 163, 25.5, 29.5, 9, 9.3))
    for y0, col in ((52, C_RED), (47, "#2a4fd6")):
        m.add("schiene", col, box(4, 161, y0, y0+0.8, 9, 9.4))
    for y0, col in ((3, "#2a4fd6"), (8, C_RED)):
        m.add("schiene", col, box(4, 161, y0, y0+0.8, 9, 9.4))
    # NodeMCU
    m.add("nodemcu", C_BLK, box(8, 57, 15, 41, 9, 11))
    m.add("nodemcu_usb", C_METAL, box(3, 15, 22, 34, 11, 15))
    m.add("nodemcu_wifi", "#d8d8d8", box(44, 56, 20, 36, 11, 12.5))
    # PCF8574
    for i, x in enumerate((75, 108)):
        m.add("pcf8574", C_PCB, box(x, x+30, 16, 40, 9, 11))
        m.add("pcf8574_chip", C_BLK, box(x+8, x+22, 24, 32, 11, 13))
        for k in range(3):
            m.add("jumper", C_YEL, box(x+22+k*2.2, x+22+k*2.2+1.8, 18, 21, 11, 15))
    # Spannungsteiler
    for i in range(4):
        x = 125 + i*9
        m.add("r1", "#c9a46a", box(x, x+5, 31, 46, 9, 12))
        m.add("r2", "#c9a46a", box(x, x+5, 12, 27, 9, 12))
    # Kabel (dekorativ)
    cols = [C_RED, C_GREEN, C_YEL, "#6a3fd1", "#e8801a", "#1b9bd1", "#8b4a2b", "#d63fa5"]
    for i, c in enumerate(cols):
        x = 60 + i*3
        m.add("jumper", c, box(x, x+1, 10+i*2.5, 12+i*2.5, 9, 24))
    return m

def esp32cam_modul():
    m = Model()
    m.add("esp32cam", C_BLK, box(0, 27, 0, 40, 0, 4))
    m.add("esp32cam_sd", C_METAL, box(2, 25, 24, 38, 4, 6))
    m.add("esp32cam_kamera", "#222", box(7, 20, 6, 19, 4, 11))
    m.add("esp32cam_linse", "#6fa8ff", cyl((13.5, 12.5, 11), 3.5, 1.5, "+z"))
    m.add("esp32cam_antenne", "#ddd", box(16, 25, 33, 38.5, 4, 5))
    return m

# ---------- Rendering (eigener Z-Buffer, orthographisch) ----------
from PIL import Image, ImageDraw, ImageFont

def render(model, path, elev, azim, xl, yl, zl, title=None, size=(10, 8),
           transparent_names=(), dpi=170, light=(0.4, -0.6, 0.9), ss=2):
    W, H = int(size[0]*dpi*ss/1.0*0.6), int(size[1]*dpi*ss/1.0*0.6)
    el, az = math.radians(elev), math.radians(azim)
    # Kamera: Blick von (az, el); rechts/oben-Vektoren
    d = np.array([math.cos(el)*math.cos(az), math.cos(el)*math.sin(az), math.sin(el)])  # zur Kamera
    right = np.array([-math.sin(az), math.cos(az), 0.0])
    up = np.cross(d, right)
    ctr = np.array([(xl[0]+xl[1])/2, (yl[0]+yl[1])/2, (zl[0]+zl[1])/2])
    corners = np.array([[x, y, z] for x in xl for y in yl for z in zl]) - ctr
    px, py = corners @ right, corners @ up
    scale = min(W*0.92/(px.max()-px.min()), H*0.92/(py.max()-py.min()))
    L = np.array(light) / np.linalg.norm(light)
    img = np.ones((H, W, 3))
    zbuf = np.full((H, W), -1e18)
    opaque, trans = [], []
    for name, color, tris in model.parts:
        base = np.array(matplotlib.colors.to_rgb(color))
        for t in tris:
            a, b, c = (np.array(p, dtype=float) for p in t)
            n = np.cross(b-a, c-a); ln = np.linalg.norm(n)
            if ln == 0: continue
            n /= ln
            if np.dot(n, d) < 0: n = -n
            s = 0.40 + 0.60*max(0.0, np.dot(n, L)) * 0.7 + 0.25*abs(np.dot(n, d))
            col = np.clip(base*min(s, 1.15), 0, 1)
            (trans if name in transparent_names else opaque).append((a, b, c, col))
    def project(p):
        q = p - ctr
        return np.array([W/2 + (q@right)*scale, H/2 - (q@up)*scale, q@d])
    def raster(tri, col, alpha):
        A, B, C = (project(p) for p in tri)
        minx = max(int(math.floor(min(A[0], B[0], C[0]))), 0)
        maxx = min(int(math.ceil(max(A[0], B[0], C[0]))), W-1)
        miny = max(int(math.floor(min(A[1], B[1], C[1]))), 0)
        maxy = min(int(math.ceil(max(A[1], B[1], C[1]))), H-1)
        if minx > maxx or miny > maxy: return
        den = (B[1]-C[1])*(A[0]-C[0]) + (C[0]-B[0])*(A[1]-C[1])
        if abs(den) < 1e-12: return
        xs, ys = np.meshgrid(np.arange(minx, maxx+1)+0.5, np.arange(miny, maxy+1)+0.5)
        w0 = ((B[1]-C[1])*(xs-C[0]) + (C[0]-B[0])*(ys-C[1]))/den
        w1 = ((C[1]-A[1])*(xs-C[0]) + (A[0]-C[0])*(ys-C[1]))/den
        w2 = 1-w0-w1
        m = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
        if not m.any(): return
        z = w0*A[2] + w1*B[2] + w2*C[2]
        sub = zbuf[miny:maxy+1, minx:maxx+1]
        vis = m & (z > sub)
        if not vis.any(): return
        im = img[miny:maxy+1, minx:maxx+1]
        if alpha >= 1:
            sub[vis] = z[vis]
            im[vis] = col
        else:
            im[vis] = im[vis]*(1-alpha) + col*alpha
    for a, b, c, col in opaque: raster((a, b, c), col, 1.0)
    for a, b, c, col in trans:  raster((a, b, c), col, 0.55)
    out = Image.fromarray((img*255).astype("uint8"))
    out = out.resize((W//ss, H//ss), Image.LANCZOS)
    # Zuschneiden auf Inhalt
    arr = np.asarray(out).astype(int)
    mask = (arr.sum(axis=2) < 760)
    ys, xs = np.where(mask)
    if len(xs):
        pad = 14
        out = out.crop((max(xs.min()-pad, 0), max(ys.min()-pad, 0),
                        min(xs.max()+pad, out.width), min(ys.max()+pad, out.height)))
    out.save(path)

# ---------- Szenen ----------
if __name__ == "__main__":
    rahmen = tuerrahmen()
    sens = sensoren()
    beams = strahlen()
    aussen = aussenkasten()
    innen = innenseite()

    gesamt = Model()
    for part in (rahmen, sens, aussen, innen):
        gesamt.extend(part)
    write_stl(os.path.join(MOD, "alarmanlage_gesamt.stl"), gesamt, "alarmanlage_gesamt")
    write_stl(os.path.join(MOD, "tuerrahmen_mit_sensoren.stl"), _m := (lambda: (m := Model(), m.extend(rahmen), m.extend(sens))[0])(), "tuerrahmen_mit_sensoren")
    write_stl(os.path.join(MOD, "messlinien.stl"), beams, "messlinien")
    write_stl(os.path.join(MOD, "aussenkasten.stl"), aussen, "aussenkasten")
    write_stl(os.path.join(MOD, "innenseite.stl"), innen, "innenseite")
    write_stl(os.path.join(MOD, "sensor_hcsr04.stl"), hcsr04(0, 0, 0), "sensor_hcsr04")
    write_stl(os.path.join(MOD, "breadboard_hauptknoten.stl"), breadboard(), "breadboard_hauptknoten")
    write_stl(os.path.join(MOD, "esp32cam_modul.stl"), esp32cam_modul(), "esp32cam_modul")

    voll = Model(); voll.extend(gesamt); voll.extend(beams)
    X, Y, Z = (-500, 1500), (-300, 300), (0, 2300)

    # 1. Gesamtansicht schraeg von aussen
    render(voll, os.path.join(IMG, "01_gesamt_aussen.png"), 18, -52, (-500, 1500), (-500, 500), (0, 2300),
           size=(10, 9), transparent_names=("messlinie",))
    # 2. Gesamtansicht schraeg von innen
    render(voll, os.path.join(IMG, "02_gesamt_innen.png"), 18, 125, (-500, 1500), (-500, 500), (0, 2300),
           size=(10, 9), transparent_names=("messlinie",))
    # 3. Messebenen von oben
    render(voll, os.path.join(IMG, "03_draufsicht.png"), 90, -90, (-300, 1300), (-200, 200), (0, 2300),
           size=(11, 4), transparent_names=("messlinie",))
    # 4. Frontalansicht Tuerrahmen mit Sensor-Hoehen
    render(voll, os.path.join(IMG, "04_front_sensorhoehen.png"), 0, -90, (-500, 1500), (-300, 300), (0, 2300),
           size=(8, 9), transparent_names=("messlinie",))
    # 5. Aussenkasten
    ak = Model(); ak.extend(aussen)
    render(ak, os.path.join(IMG, "05_aussenkasten.png"), 12, -62, (1000, 1280), (-200, 20), (960, 1360),
           size=(6, 7))
    # 6. Innenseite
    ik = Model(); ik.extend(innen)
    render(ik, os.path.join(IMG, "06_innenseite.png"), 12, 118, (1000, 1280), (40, 160), (1000, 1460),
           size=(6, 6))
    # 7. Sensor
    render(hcsr04(0, 0, 0), os.path.join(IMG, "07_hcsr04.png"), 20, -35, (-10, 30), (-30, 30), (-15, 15),
           size=(5, 4))
    # 8. Breadboard
    render(breadboard(), os.path.join(IMG, "08_breadboard.png"), 38, -70, (0, 170), (0, 60), (0, 30),
           size=(10, 5))
    # 9. ESP32-CAM
    render(esp32cam_modul(), os.path.join(IMG, "09_esp32cam.png"), 35, -50, (0, 27), (0, 40), (0, 14),
           size=(4, 4))
    print("fertig")
