"""Photorealistic renders of the assembled tracker with Blender (Cycles).

Usage (after fit_check.py has exported stl/):
    blender -b -P render_photo.py -- [--samples N] [--size WxH] [--only day|night]

Writes renders/photo-day.png (studio light) and renders/photo-night.png
(dark, LEDs glowing through the ring). The case comes from stl/*.stl; the
board is modelled here as a green disc with its LEDs, USB-C receptacle and
switch, since only those show through the case. A few LEDs are lit in
different colours, as if pointing at four friends.
"""
import math
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "pcb"))
import design as D  # noqa: E402  (LED angles)

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
opt = {"--samples": "384", "--size": "1600x1200", "--only": ""}
for i in range(0, len(argv) - 1, 2):
    opt[argv[i]] = argv[i + 1]
SAMPLES = int(opt["--samples"])
W, H = (int(v) for v in opt["--size"].split("x"))

# Heights from case.scad (bat_t = 8)
FLOOR_T, BAT_T, BOARD_T = 1.6, 8.0, 1.6
BOARD_Z0 = FLOOR_T + BAT_T + 1.0
BOARD_Z1 = BOARD_Z0 + BOARD_T
BODY = "#e4572e"
# lit LEDs: (index into LED_THETA, colour, relative brightness)
LIT = [(2, "#2bff6a", 1.0), (12, "#2f7bff", 0.7), (20, "#ff2bd0", 0.45), (25, "#ffd21f", 0.25)]

S = 0.001  # mm -> m
LED_W = {False: 4.0, True: 0.25}  # spotlight power of a fully lit LED by day / night (Blender watts, by eye)


def srgb(h):
    h = h.lstrip("#")
    c = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return tuple(((v + 0.055) / 1.055) ** 2.4 if v > 0.04045 else v / 12.92 for v in c) + (1.0,)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.unit_settings.system = "METRIC"
    sc.render.engine = "CYCLES"
    sc.cycles.samples = SAMPLES
    sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = W, H
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    try:
        prefs.compute_device_type = "METAL"
        prefs.get_devices()
        for d in prefs.devices:
            d.use = True
        sc.cycles.device = "GPU"
    except Exception:
        sc.cycles.device = "CPU"
    return sc


def node_mat(name):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    return m, m.node_tree.nodes, m.node_tree.links, m.node_tree.nodes["Principled BSDF"]


def set_in(bsdf, name, value):
    if name in bsdf.inputs:
        bsdf.inputs[name].default_value = value


def plastic(name, color, rough=0.38, layer_lines=True):
    m, n, l, b = node_mat(name)
    set_in(b, "Base Color", srgb(color))
    set_in(b, "Roughness", rough)
    set_in(b, "Subsurface Weight", 0.15)
    set_in(b, "Subsurface Radius", (1.0 * S, 0.4 * S, 0.25 * S))
    set_in(b, "Coat Weight", 0.15)
    if layer_lines:  # 0.2 mm FDM layers
        tc = n.new("ShaderNodeTexCoord")
        wave = n.new("ShaderNodeTexWave")
        wave.wave_type = "BANDS"
        wave.bands_direction = "Z"
        wave.inputs["Scale"].default_value = 250.0
        wave.inputs["Distortion"].default_value = 0.3
        bump = n.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = 0.08
        bump.inputs["Distance"].default_value = 0.02 * S
        l.new(tc.outputs["Object"], wave.inputs["Vector"])
        l.new(wave.outputs["Fac"], bump.inputs["Height"])
        l.new(bump.outputs["Normal"], b.inputs["Normal"])
    return m


def translucent(name):
    """Natural PETG: frosted, light scatters inside it."""
    m, n, l, b = node_mat(name)
    set_in(b, "Base Color", srgb("#f2f4f2"))
    set_in(b, "Roughness", 0.75)
    set_in(b, "Transmission Weight", 0.92)
    set_in(b, "IOR", 1.57)
    # light fades over a few mm inside the plastic, so each LED shows as its own spot
    vol = n.new("ShaderNodeVolumeAbsorption")
    vol.inputs["Density"].default_value = 350.0
    vol.inputs["Color"].default_value = srgb("#f6f6f2")
    l.new(vol.outputs["Volume"], n["Material Output"].inputs["Volume"])
    return m


def simple(name, color, rough=0.5, metal=0.0, emit=None, strength=0.0):
    m, n, l, b = node_mat(name)
    set_in(b, "Base Color", srgb(color))
    set_in(b, "Roughness", rough)
    set_in(b, "Metallic", metal)
    if emit:
        set_in(b, "Emission Color", srgb(emit))
        set_in(b, "Emission Strength", strength)
    return m


def import_stl(path, mat):
    before = set(bpy.data.objects)
    bpy.ops.wm.stl_import(filepath=path)
    ob = (set(bpy.data.objects) - before).pop()
    ob.scale = (S, S, S)
    ob.data.materials.append(mat)
    bpy.context.view_layer.objects.active = ob
    ob.select_set(True)
    try:
        bpy.ops.object.shade_auto_smooth(angle=math.radians(35))
    except Exception:
        bpy.ops.object.shade_smooth_by_angle(angle=math.radians(35))
    ob.select_set(False)
    return ob


def box(name, size, loc, rot_z=0.0, mat=None, bevel=0.0):
    bpy.ops.mesh.primitive_cube_add(size=1)
    ob = bpy.context.active_object
    ob.name = name
    ob.scale = tuple(v * S for v in size)
    ob.location = tuple(v * S for v in loc)
    ob.rotation_euler = (0, 0, rot_z)
    if mat:
        ob.data.materials.append(mat)
    if bevel:
        bpy.ops.object.transform_apply(scale=True)
        mod = ob.modifiers.new("bevel", "BEVEL")
        mod.width = bevel * S
        mod.segments = 3
    return ob


def radial_box(name, theta, w, r0, r1, z0, z1, mat, bevel=0.0):
    """Box centred on the radial line at theta (clockwise from 12 o'clock), like rbox() in case.scad."""
    rc = (r0 + r1) / 2
    x, y = rc * math.sin(math.radians(theta)), rc * math.cos(math.radians(theta))
    return box(name, (w, r1 - r0, z1 - z0), (x, y, (z0 + z1) / 2), -math.radians(theta), mat, bevel)


def build_board():
    bpy.ops.mesh.primitive_cylinder_add(radius=34.0 * S, depth=BOARD_T * S, vertices=192,
                                        location=(0, 0, (BOARD_Z0 + BOARD_T / 2) * S))
    pcb = bpy.context.active_object
    pcb.data.materials.append(simple("solder mask", "#1f4a2a", rough=0.3))
    led_off = simple("LED package", "#e9e6dc", rough=0.35)
    lit = {k: (c, s) for k, c, s in LIT}
    for k, t in enumerate(D.LED_THETA):
        radial_box(f"LED{k}", t, 2.0, D.LED_R - 1.0, D.LED_R + 1.0, BOARD_Z1, BOARD_Z1 + 0.84, led_off)
        if k in lit:
            c, s = lit[k]
            radial_box(f"LED{k} die", t, 1.3, D.LED_R - 0.65, D.LED_R + 0.65, BOARD_Z1 + 0.84, BOARD_Z1 + 0.86,
                       simple(f"glow{k}", "#ffffff", emit=c, strength=400 * s))
            # the light itself: a 120 degree cone, like the LED's viewing angle
            x, y = D.LED_R * math.sin(math.radians(t)), D.LED_R * math.cos(math.radians(t))
            bpy.ops.object.light_add(type="SPOT", location=(x * S, y * S, (BOARD_Z1 + 0.9) * S))
            li = bpy.context.active_object
            li.data.spot_size = math.radians(120)
            li.data.spot_blend = 1.0
            li.data.shadow_soft_size = 0.6 * S
            li.data.energy = LED_W[NIGHT] * s
            li.data.color = srgb(c)[:3]
    metal = simple("tin", "#c9ccd0", rough=0.25, metal=1.0)
    radial_box("USB-C", 180, 8.94, 34.55 - 7.35, 34.55, BOARD_Z1, BOARD_Z1 + 3.26, metal, bevel=0.6)
    radial_box("USB-C mouth", 180, 7.6, 34.5, 34.6, BOARD_Z1 + 0.5, BOARD_Z1 + 2.76, simple("dark", "#111111"))
    radial_box("switch", 135, 6.7, 29.8, 33.0, BOARD_Z1, BOARD_Z1 + 1.4, metal, bevel=0.2)
    radial_box("lever", 135, 1.2, 33.0, 34.5, BOARD_Z1 + 0.2, BOARD_Z1 + 1.3, simple("lever", "#202020", 0.4))


def studio(sc, night):
    world = bpy.data.worlds.new("world")
    sc.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = srgb("#c8ccd2") if not night else srgb("#20283a")
    bg.inputs["Strength"].default_value = 0.15 if not night else 0.004
    # seamless backdrop: floor + curved back wall
    bpy.ops.mesh.primitive_plane_add(size=2.0, location=(0, 0, 0))
    floor = bpy.context.active_object
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.object.mode_set(mode="OBJECT")
    floor.data.materials.append(simple("backdrop", "#d9d4cc" if not night else "#4a4f57", rough=0.75))
    mod = floor.modifiers.new("sub", "SUBSURF")
    mod.levels = 2
    if not night:
        for name, loc, size, energy, color in [
            ("key", (-0.25, -0.2, 0.35), 0.35, 4.5, "#fff4e8"),
            ("fill", (0.35, -0.25, 0.15), 0.5, 2.5, "#e8f0ff"),
            ("rim", (0.1, 0.35, 0.22), 0.25, 5.0, "#ffffff"),
        ]:
            bpy.ops.object.light_add(type="AREA", location=loc)
            li = bpy.context.active_object
            li.name = name
            li.data.size = size
            li.data.energy = energy
            li.data.color = srgb(color)[:3]
            look_at(li, (0, 0, 0.008))
    else:
        bpy.ops.object.light_add(type="AREA", location=(-0.3, 0.25, 0.3))
        li = bpy.context.active_object
        li.data.size = 0.6
        li.data.energy = 2.5
        li.data.color = srgb("#8fa8ff")[:3]
        look_at(li, (0, 0, 0.008))


def look_at(ob, target):
    from mathutils import Vector
    d = Vector(target) - ob.location
    ob.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()


def camera(sc, loc, target, lens=90, fstop=5.6):
    bpy.ops.object.camera_add(location=loc)
    cam = bpy.context.active_object
    cam.data.lens = lens
    cam.data.dof.use_dof = True
    cam.data.dof.aperture_fstop = fstop
    from mathutils import Vector
    cam.data.dof.focus_distance = (Vector(target) - Vector(loc)).length
    look_at(cam, target)
    sc.camera = cam


def render(night):
    global NIGHT
    NIGHT = night
    sc = reset()
    if not night:
        sc.view_settings.exposure = -0.4
    body = plastic("PETG body", BODY)
    import_stl(os.path.join(HERE, "stl", "shell.stl"), body)
    import_stl(os.path.join(HERE, "stl", "cap.stl"), body)
    import_stl(os.path.join(HERE, "stl", "ring.stl"), translucent("PETG natural"))
    build_board()
    studio(sc, night)
    if night:
        sc.view_settings.look = "AgX - High Contrast"
    camera(sc, (0.265, -0.141, 0.22), (0.0, 0.004, 0.006), lens=80, fstop=11)
    out = os.path.join(HERE, "renders", f"photo-{'night' if night else 'day'}.png")
    sc.render.filepath = out
    bpy.ops.render.render(write_still=True)
    print("wrote", out)


for night in (False, True):
    if opt["--only"] in ("", "night" if night else "day"):
        render(night)
