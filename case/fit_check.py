#!/usr/bin/env python3
"""Export the case parts from case.scad and check that everything fits.

Usage: .venv/bin/python fit_check.py [--no-export] [--renders]

Exports stl/{shell,ring,cap}.stl, the multi-material lid as stl/lid.3mf,
and checks for overlaps (in mm^3) between:
  - the shell and the board (PCB + parts, real sizes), battery, antenna;
  - the lid (ring + cap) and the board, in its final position;
  - the lid and the shell at every step of the bayonet twist, and while
    the lid is lowered onto the shell at the start of the twist.
With --renders it also writes PNG previews to renders/.
"""
import argparse
import shutil
import subprocess
import sys
from pathlib import Path

import numpy as np
import trimesh
from manifold3d import Manifold, Mesh

HERE = Path(__file__).resolve().parent
STL = HERE / "stl"
BUILD = HERE / "build"
RENDERS = HERE / "renders"
SCAD = HERE / "case.scad"
OPENSCAD = shutil.which("openscad") or "/Applications/OpenSCAD.app/Contents/MacOS/OpenSCAD"

TWIST = 20.0
TOL = 1e-3  # mm^3; touching faces give ~0


def export(part, out, *defines):
    out.parent.mkdir(exist_ok=True)
    defs = [a for d in (f'part="{part}"', *defines) for a in ("-D", d)]
    r = subprocess.run([OPENSCAD, "--backend=Manifold", *defs, "-o", str(out), str(SCAD)],
                       capture_output=True, text=True)
    if r.returncode or not out.exists():
        sys.exit(f"openscad failed for {part}:\n{r.stderr}")


def load(path):
    m = trimesh.load_mesh(path)
    return Manifold(Mesh(vert_properties=np.asarray(m.vertices, np.float32),
                         tri_verts=np.asarray(m.faces, np.uint32)))


def overlap(a, b):
    return (a ^ b).volume()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--no-export", action="store_true")
    ap.add_argument("--renders", action="store_true")
    args = ap.parse_args()

    if not args.no_export:
        for p in ("shell", "ring", "cap", "ring_print", "cap_print"):
            export(p, (STL if "print" not in p else BUILD) / f"{p}.stl")
        for p in ("board", "battery", "antenna"):
            export(p, BUILD / f"{p}.stl")
        export("shell", BUILD / "shell_nodetent.stl", "detents_on=false")
        # multi-material lid: two objects on one plate, already flipped
        scene = trimesh.Scene()
        scene.add_geometry(trimesh.load_mesh(BUILD / "ring_print.stl"), geom_name="ring-translucent", node_name="ring-translucent")
        scene.add_geometry(trimesh.load_mesh(BUILD / "cap_print.stl"), geom_name="cap-colour", node_name="cap-colour")
        scene.export(STL / "lid.3mf")

    shell, ring, cap = (load(STL / f"{p}.stl") for p in ("shell", "ring", "cap"))
    board, battery, antenna = (load(BUILD / f"{p}.stl") for p in ("board", "battery", "antenna"))
    lid = ring + cap
    smooth = load(BUILD / "shell_nodetent.stl")  # shell without click bumps

    for name, m in (("shell", shell), ("ring", ring), ("cap", cap)):
        lo, hi = m.bounding_box()[:3], m.bounding_box()[3:]
        print(f"{name:6s} {hi[0]-lo[0]:5.1f} x {hi[1]-lo[1]:5.1f} x {hi[2]-lo[2]:5.1f} mm, "
              f"{m.volume()/1000:5.1f} cm^3, genus {m.genus()}")

    checks = [
        ("shell vs board", overlap(shell, board)),
        ("shell vs battery", overlap(shell, battery)),
        ("shell vs antenna", overlap(shell, antenna)),
        ("battery vs antenna", overlap(battery, antenna)),
        ("battery vs board", overlap(battery, board)),
        ("ring vs cap", overlap(ring, cap)),
        ("lid vs board", overlap(lid, board)),
    ]
    for a in np.linspace(-TWIST, 0, 21):
        # lid rotated a degrees clockwise from its final position
        checks.append((f"lid vs shell, twist {a:+5.1f} deg", overlap(lid.rotate([0, 0, -a]), smooth)))
        checks.append((f"lid vs board, twist {a:+5.1f} deg", overlap(lid.rotate([0, 0, -a]), board)))
    for dz in np.linspace(0.5, 5, 10):
        checks.append((f"lid vs shell, lowering at {dz:3.1f} mm",
                       overlap(lid.rotate([0, 0, TWIST]).translate([0, 0, dz]), shell)))
    # sanity: the bayonet must actually hold - without the twist, lifting
    # the lid must collide (lugs under the groove top)
    held = overlap(lid.translate([0, 0, 0.5]), shell)
    # the click bumps must be felt just before the end of the twist, and be
    # clear once the lid is home
    click = overlap(lid.rotate([0, 0, 3]), shell)

    bad = [(n, v) for n, v in checks if v > TOL]
    for n, v in checks:
        if v > TOL or "twist" not in n and "lowering" not in n:
            print(f"  {'FAIL' if v > TOL else 'ok  '} {n}: {v:.3f} mm^3")
    print(f"  {'ok  ' if held > TOL else 'FAIL'} bayonet holds (lifting 0.5 mm collides: {held:.2f} mm^3)")
    print(f"  {'ok  ' if click > TOL else 'FAIL'} detents engage 3 deg before the end ({click:.2f} mm^3 interference)")
    print(f"twist/lowering steps: {sum(1 for n, _ in checks if 'twist' in n or 'lowering' in n)} checked")

    if args.renders:
        renders()
    if bad or held <= TOL or click <= TOL:
        sys.exit(1)
    print("all fit checks passed")


def renders():
    RENDERS.mkdir(exist_ok=True)
    views = [
        ("assembly", "assembly", "0,0,8,50,0,20,230"),
        ("exploded", "exploded", "0,0,16,62,0,20,290"),
        ("shell-inside", "shell_view", "0,0,5,35,0,0,230"),
        ("lid-underside", "lid_print", "0,0,2,35,0,180,230"),
    ]
    for name, part, cam in views:
        subprocess.run([OPENSCAD, "-D", f'part="{part}"', "-D", "ring_alpha=1", "-D", 'ring_color="#dfe9ec"', "--camera", cam, "--imgsize", "1200,900", "--render", "--backend=Manifold",
                        "--colorscheme", "Tomorrow", "--projection", "p", "-o", str(RENDERS / f"{name}.png"),
                        str(SCAD)], capture_output=True, check=True)
    print(f"renders written to {RENDERS.relative_to(HERE.parent)}/")


if __name__ == "__main__":
    main()
