#!/usr/bin/env python3
"""Move every parameter of both plugins and fail if any made no difference.

**This is the only thing in the repo that catches a dead control**, and it is
not a theoretical risk. A GLSL uniform whose name does not match the C++ is
silently ignored -- `glGetUniformLocation` returns -1 and `glUniform` on -1 is
a documented no-op -- so a slider can be stone dead while everything compiles,
links, loads and renders. The measurement checks will not catch it: they only
exercise the settings they set themselves.

Both registrations are swept: SW Coralline on its own defaults, SW Coral Over
on the harness's portrait (a lit head and shoulders against a graded wall --
structure at three scales, not a flat frame, which would leave the Over's
luma-driven controls nothing to act on).

Every render runs the model 400 steps past the first frame (`--warm 400`), so
a pattern has grown far enough from its seeds for (F, k) to show. Frames are
at 60 fps on the harness's clock, so a control that acts through time (Speed,
Drip, Seed on Beat, Feed From Clip) is given the frames it needs.

## The context table

Some controls only act inside a mode, by design: Map Angle turns a Horizontal
map, Lamp Angle lights the Relief look, Contours counts the Contour look's
lines. The table says what has to be true for each to be able to act. It was
checked by emptying it once (`--no-context`): the controls that then go dead
are exactly the ones the table names, and AGENTS.md lists them.

Usage::

    tools/sweep.py [--build BUILD_DIR] [--verbose] [--no-context]
"""

import argparse
import pathlib
import re
import subprocess
import sys
import tempfile
import zlib

REPO = pathlib.Path(__file__).resolve().parent.parent

BASE = ["--warm", "400"]

# What else has to be true for a parameter to be able to do anything: --set
# lines, then raw harness arguments.
CONTEXT = {
    "Map Amount":  (["Map=Horizontal"], []),
    "Map Angle":   (["Map=Horizontal"], []),
    "Edge":        (["Look=Ink"], []),
    "Lamp Angle":  (["Look=Relief"], []),
    "Lamp Height": (["Look=Relief"], []),
    "Contours":    (["Look=Contour"], []),
    # A beat every half second at 120 BPM: 40 frames cross one.
    "Seed on Beat": ([], ["--beat", "--frames", "40"]),
    # Drip at 0.137 is 0.38 blobs a second: 200 frames drop one.
    "Drip":        ([], ["--frames", "200"]),
}

OVER_CONTEXT = {
    # The Over maps the clip's luma between Pattern Dark and Pattern Light:
    # the Pattern acts on the other maps (Map Angle's Horizontal is in CONTEXT).
    "Pattern":     (["Map=Uniform"], []),
    # The Over's look is Ink, and its Lamp needs Relief: CONTEXT has it.
    # Motion in the clip: the portrait sways once a second.
    "Feed From Clip": ([], ["--moving", "--frames", "20"]),
}

# The values every non-option parameter is swept across. The awkward numbers
# are load-bearing: a parameter the picture is periodic in (an angle) can
# land 0, 0.5 and 1 on identical frames and report a working slider as dead.
SWEEP_VALUES = [0.0, 0.137, 0.611, 1.0]
# Integer parameters take their raw value.
INTEGER_VALUES = {"Contours": [2, 7, 24]}

# Option parameters are swept across their elements; --list names them.
SKIP_KINDS = {"event", "text"}


def read_png(path):
    """Decode our own writer's PNG to raw bytes: 8-bit RGBA, filter 0."""
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    pos, idat = 8, b""
    while pos < len(data):
        length = int.from_bytes(data[pos:pos + 4], "big")
        if data[pos + 4:pos + 8] == b"IDAT":
            idat += data[pos + 8:pos + 8 + length]
        pos += 12 + length
    return zlib.decompress(idat)


def render(harness, out, over, settings, raw, verbose):
    args = [str(harness), "--out", str(out), "--size", "480x270"] + BASE
    if over:
        args.append("--over")
    args += raw
    for setting in settings:
        args += ["--set", setting]
    if verbose:
        print("   ", " ".join(args))
    result = subprocess.run(args, capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"cltest failed: {result.stderr.strip()}")
    return read_png(out)


LIST_LINE = re.compile(r"^(\d+)\s+(.{16})\s+(\S+)\s+(\S+)(?:\s+.*?)?(?:\s+\((.*)\))?$")


def parameters(harness, over):
    """(name, kind, option count) for every parameter, in host order, up to
    the About block (a text line and link buttons that never touch a pixel)."""
    args = [str(harness), "--list"] + (["--over"] if over else [])
    result = subprocess.run(args, capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"cltest --list failed: {result.stderr.strip()}")
    found = []
    for line in result.stdout.splitlines()[1:]:
        m = LIST_LINE.match(line)
        if not m:
            raise RuntimeError(f"cannot read --list line: {line!r}")
        name, kind = m.group(2).strip(), m.group(3)
        if name == "About":
            break
        options = len(m.group(5).split(", ")) if m.group(5) else 0
        found.append((name, kind, options))
    return found


def sweep(harness, over, use_context, verbose, tmp):
    label = "SW Coral Over" if over else "SW Coralline"
    dead, checked = [], 0
    for name, kind, options in parameters(harness, over):
        if kind in SKIP_KINDS:
            continue
        settings, raw = [], []
        if use_context:
            table = dict(CONTEXT)
            if over:
                table.update(OVER_CONTEXT)
            settings, raw = table.get(name, ([], []))
        if kind == "option":
            values = list(range(options))
        elif kind == "integer":
            values = INTEGER_VALUES[name]
        else:
            values = SWEEP_VALUES
        frames = [render(harness, tmp / "sweep.png", over, settings + [f"{name}={v}"], raw, verbose)
                  for v in values]
        checked += 1
        if all(f == frames[0] for f in frames[1:]):
            dead.append(f"{name} ({kind})")
            print(f"  DEAD {label}: {name}")
        elif verbose:
            print(f"  ok   {label}: {name}")
    return checked, dead


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", default="build")
    parser.add_argument("--verbose", action="store_true")
    parser.add_argument("--no-context", action="store_true",
                        help="sweep with the context table emptied, to check the table")
    args = parser.parse_args()

    harness = pathlib.Path(args.build)
    harness = (harness if harness.is_absolute() else REPO / harness) / "cltest"
    if not harness.exists():
        print(f"no cltest at {harness} -- build first", file=sys.stderr)
        return 2

    failed = False
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        for over in (False, True):
            label = "SW Coral Over" if over else "SW Coralline"
            checked, dead = sweep(harness, over, not args.no_context, args.verbose, tmp)
            if dead:
                failed = True
                print(f"sweep {label}: {checked} parameters, {len(dead)} made no difference:")
                for entry in dead:
                    print(f"  - {entry}")
            else:
                print(f"sweep {label}: {checked} parameters, all live")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
