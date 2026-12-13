"""Check both pond-to-pond walks offline with Python 3.10 or later.

    python Tools/check_trail_routes.py
    python Tools/check_trail_routes.py --interval 0 .1 .2 .25 .3 --check-old-fork

This simplified XY model starts at each trail's bank endpoint in free fishing.
It mirrors TrailWaypoint, walking substeps, post collisions, shore projection
and discovery. Complex numbers hold world X and Y in cm. It omits terrain Z,
generated trees, engine input latency and UE float rounding. Keep the real
LureTrailTest for actor movement, tree collisions and saved discoveries.

An A-B-A change of distinct waypoint targets counts as one reversal. Arrival
failures return nonzero. Use --strict to also reject transient reversals.
"""
import argparse
from dataclasses import dataclass, replace
import math
from pathlib import Path
import re
import sys


SOURCE = Path(__file__).resolve().parents[1] / "Source" / "LureGame"
FRAME_RATES = (60, 30, 24, 20, 15, 12, 10, 8, 6)
NUMBER = r"(-?(?:\d+\.?\d*|\.\d+))f?"


def source(name):
    code = (SOURCE / name).read_text(encoding="utf-8")
    return re.sub(r"\s+", "", re.sub(r"//[^\n]*|/\*.*?\*/", "", code, flags=re.S))


def values(code, pattern):
    """Match one C++ expression. Each # represents a numeric literal."""
    match = re.search(re.escape(pattern).replace(r"\#", NUMBER), code)
    if not match:
        raise ValueError(f"Source expression changed. Update the model for {pattern}")
    return tuple(map(float, match.groups()))


def rows(code, name, columns):
    array = re.search(rf"{name}\[\]=\{{(.+?)\}};", code)
    if not array:
        raise ValueError(f"Missing {name} array in CoveTerrain.h")
    row = r"\{" + ",".join([NUMBER] * columns) + r"\}"
    if not re.fullmatch(rf"{row}(?:,{row})*,?", array[1]):
        raise ValueError(f"Unexpected initializer in {name}")
    return [tuple(map(float, item.groups())) for item in re.finditer(row, array[1])]


@dataclass(frozen=True)
class Model:
    routes: dict[int, list[complex]]
    basins: dict[int, tuple[complex, float, float, float]]
    posts: list[complex]
    radius: float
    speeds: tuple[float, float]
    dt_limit: float
    substep: float
    discovery: float
    fork_index: int
    fork_radius: float
    onward_turn: float
    return_turn: float
    return_bias: float


def load_model():
    terrain = source("CoveTerrain.h")
    woods = source("CoveWoodland.cpp")
    trails = source("LureTrails.cpp")
    routes = {id_: [complex(x, y) for x, y in rows(terrain, name, 2)]
              for id_, name in [(3, "Amber"), (4, "Blue")]}
    for spot, path in routes.items():
        if len(path) < 2 or any(a == b for a, b in zip(path, path[1:])):
            raise ValueError(f"Route {spot} has a missing or zero-length segment")
    prefix, = values(trails, "Prefix=Tracking==4?#:0;")
    branch, = values(trails, "Branch=Tracking==4?#:0;")
    fork = routes[3].index(routes[4][0])
    if prefix != fork or branch != fork or not 0 < fork < len(routes[3]) - 1:
        raise ValueError("The two C++ branch indices must match the shared fork")
    pond_rows = rows(terrain, "Basins", 4)
    lake_rim, pond_rim = values(trails, "Rim=Index==0?#:#;")
    basins = {spot: (complex(x, y), rx, ry, lake_rim if spot == 0 else pond_rim)
              for spot, (x, y, rx, ry) in zip((0, 3, 4), pond_rows, strict=True)}

    # Mirror PlantWoodland's signed normal, including the one relocated post.
    values(woods, "Offset(-Forward.Y,Forward.X);")
    amber, blue, last, regular = values(
        woods, "Side=(Index==3?#:#)*(I==Route.Num()-2?#:#);")
    flip = None
    if "Pt=Route[I]+Offset*Side;" not in woods:
        flip = values(woods, "Pt=Route[I]+Offset*((Index==#&&I==#)?-Side:Side);")
    posts = []
    for spot, path in routes.items():
        for i in range(1, len(path) - 1):
            heading = path[i] - path[i - 1]
            side = (amber if spot == 3 else blue) * (last if i == len(path) - 2 else regular)
            if (spot, i) == flip:
                side *= -1
            posts.append(path[i] + 1j * heading / abs(heading) * side)
    stem, = values(woods, "Trunks.Emplace(Pt.X,Pt.Y,#);")
    margin, = values(woods, "Radius=Stem.Z+#;")
    run, walk, dt = values(trails, "Distance=(Running?#:#)*FMath::Min(FrameDelta,#);")
    substep, = values(trails, "CeilToInt(Distance/#)")
    if min(walk, run, dt, substep) <= 0:
        raise ValueError("Walk and run speeds, frame clamp and substep must all be positive")
    discovery, = values(trails, "Basin(Index).Distance(P.X,P.Y)<#){Best=Index;")
    radius, = values(trails, "(Here-Fork).SizeSquared()>FMath::Square(#)")
    onward, = values(trails, "Goal=(Here-B).Size()<#&&")
    returning, = values(trails, "(Here-A).SizeSquared()<FMath::Square(#)")
    gap = "Gap=(Here-A-D*T).SizeSquared()"
    bias = 0.0 if gap + ";" in trails else values(trails, gap + "+FMath::Square(#);")[0]
    return Model(routes, basins, posts, stem + margin, (walk, run), dt, substep,
                 discovery, fork, radius, onward, returning, bias)


def gap_sq(p, a, b):
    direction = b - a
    t = min(1.0, max(0.0, ((p - a) / direction).real))
    return abs(p - (a + t * direction)) ** 2


def waypoint(model, p, onward, returning):
    # Ties prefer the later segment outbound and the onward route at the fork.
    best = math.inf
    for i, (a, b) in enumerate(zip(onward, onward[1:]), 1):
        gap = gap_sq(p, a, b)
        if gap <= best:
            best = gap
            goal = onward[i + 1] if i + 1 < len(onward) and abs(p - b) < model.onward_turn else b
    if abs(p - returning[0]) > model.fork_radius:
        for i, (a, b) in enumerate(zip(returning, returning[1:])):
            gap = gap_sq(p, a, b) + model.return_bias ** 2
            if gap < best:
                best = gap
                goal = returning[i - 1] if i and abs(p - a) < model.return_turn else a
    return goal


def shore_distance(p, basin):
    centre, rx, ry, _ = basin
    v = p - centre
    return (math.hypot(v.real / rx, v.imag / ry) - 1) * rx


def constrain(model, p):
    for post in model.posts:
        d = p - post
        if abs(d) < model.radius:
            p = post + model.radius * (d / abs(d) if d else 1)
    for basin in model.basins.values():
        centre, rx, _, rim = basin
        dist = shore_distance(p, basin)
        if dist < rim:
            p = centre + (p - centre) * ((rx + rim) / (rx + dist))
    return p


def simulate(model, start, speed, fps, interval):
    target = 7 - start
    amber, blue = model.routes[3], model.routes[4]
    onward = amber if target == 3 else amber[:model.fork_index] + blue
    returning = blue if start == 4 else amber[model.fork_index:]
    segments = [(a, b) for path in (amber, blue) for a, b in zip(path, path[1:])]
    step = speed * min(1 / fps, model.dt_limit)
    substeps = math.ceil(step / model.substep)
    align_frames = max(1, round(interval * fps))
    # Permit twice the total network distance before reporting a blocked path.
    limit = math.ceil(2 * sum(abs(a - b) for a, b in segments) / step)
    p = returning[-1]
    previous = current = None
    reversals = 0
    max_gap_sq = 0.0
    for frame in range(limit):
        if frame % align_frames == 0:
            goal = waypoint(model, p, onward, returning)
            if goal != current:
                reversals += goal == previous
                previous, current = current, goal
            if goal == p:
                break
            delta = (goal - p) / abs(goal - p) * (step / substeps)
        for _ in range(substeps):
            p = constrain(model, p + delta)
            nearest = min(gap_sq(p, a, b) for a, b in segments)
            max_gap_sq = max(max_gap_sq, nearest)
        if shore_distance(p, model.basins[target]) < model.discovery:
            return True, frame + 1, reversals, math.sqrt(max_gap_sq), p
    return False, frame + 1, reversals, math.sqrt(max_gap_sq), p


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--interval", type=float, nargs="+", default=[0.0],
                        help="seconds between aim corrections, rounded to frames (0 = every frame)")
    parser.add_argument("--strict", action="store_true")
    parser.add_argument("--check-old-fork", action="store_true",
                        help="also check that the previous fork obstruction is detected")
    args = parser.parse_args()
    if any(not math.isfinite(x) or x < 0 for x in args.interval):
        parser.error("intervals must be finite non-negative numbers")
    model = load_model()
    if args.check_old_fork:
        posts = model.posts.copy()
        index = model.fork_index - 1  # Amber posts begin at route node 1.
        posts[index] = 2 * model.routes[4][0] - posts[index]
        old = replace(model, posts=posts, return_bias=0.0)
        arrived, _, flips, _, p = simulate(old, 4, model.speeds[0], 30, 0)
        if arrived or abs(p - posts[index]) > old.radius + 1:
            raise ValueError("Negative control did not reproduce the previous fork blockage")
        print(f"Old fork blockage reproduced at ({p.real:.0f},{p.imag:.0f}), reversals={flips}")
    trials = failures = total_reversals = 0
    worst = 0.0
    for interval in args.interval:
        for speed in model.speeds:
            for start in (3, 4):
                for fps in FRAME_RATES:
                    arrived, frames, flips, offset, p = simulate(model, start, speed, fps, interval)
                    trials += 1
                    total_reversals += flips
                    worst = max(worst, offset)
                    if not arrived:
                        status = f"BLOCKED at ({p.real:.1f},{p.imag:.1f})"
                    elif args.strict and flips:
                        status = "REVERSED"
                    else:
                        status = "PASS"
                    failures += status != "PASS"
                    print(f"{start}->{7-start} speed={speed:g} fps={fps} interval={interval:g} "
                          f"frames={frames} max_offset_cm={offset:.1f} reversals={flips} {status}")
    print(f"TRAIL_ROUTES trials={trials} failures={failures} "
          f"max_offset_cm={worst:.1f} reversals={total_reversals}")
    return int(failures > 0)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (ValueError, OSError) as error:
        sys.exit(f"TRAIL_ROUTES ERROR {error}")
