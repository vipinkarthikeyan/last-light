"""Merge re-rendered film shots into Saved/Trailer/FinalFrames/film and rebuild FinalFrames/InOrder.
  python Tools/film_merge.py <render folder> Shot [Shot ...]      e.g.  Saved/Trailer/Fix4K Doors DockHorde
  python Tools/film_merge.py --inorder                            only rebuild the in-order view
Render with -TrailerFrom=N -TrailerCount=1 -TrailerFrameBase=<the shot's first frame in FinalFrames/film/shots.txt>
(a new shot takes numbers past the last frame) so the numbering lines up. For each shot this copies its frames,
replaces its line in shots.txt and its sound events (keyed by frame) in events.txt. InOrder holds hard links named
by output frame, in the order of Tools/film.py's CUT."""
import os
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FINAL = ROOT / "Saved/Trailer/FinalFrames"
FILM = FINAL / "film"


def read_cues(path):
    cues = {}
    for line in path.read_text().splitlines():
        if line.strip():
            n, a, c = line.split()
            cues[n] = (int(a), int(c))
    return cues


def read_events(path):
    """Frame -> event lines (without the key), from a render's events file (key -> @frame)."""
    if not path.exists():
        return {}
    lines = [l.split() for l in path.read_text().splitlines() if l.strip()]
    frame_of = {q[0]: int(q[2]) for q in lines if q[1] == "@frame"}
    out = {}
    for q in lines:
        if q[1] != "@frame" and q[0] in frame_of:
            out.setdefault(frame_of[q[0]], []).append(" ".join(q[1:]))
    return out


def merge(render, shots):
    cues, events = {}, {}
    for p in sorted(render.glob("shots_partial_*.txt")) + [render / "shots.txt"]:
        if p.exists():
            cues.update(read_cues(p))
    for p in sorted(render.glob("events_partial_*.txt")) + [render / "events.txt"]:
        for f, ev in read_events(p).items():
            events.setdefault(f, []).extend(ev)
    final_cues = read_cues(FILM / "shots.txt")
    final_events = read_events(FILM / "events.txt")
    for shot in shots:
        if shot not in cues:
            sys.exit(f"{shot}: not in the cue files of {render}")
        first, count = cues[shot]
        if shot in final_cues and final_cues[shot][0] != first:
            sys.exit(f"{shot}: rendered from frame {first}, but FinalFrames has it at {final_cues[shot][0]}")
        frames = range(first, first + count)
        missing = [f for f in frames if not (render / f"f_{f:05d}.png").exists()]
        if missing:
            sys.exit(f"{shot}: {len(missing)} frames missing in {render} (first {missing[0]})")
        for f in frames:
            dst = FILM / f"f_{f:05d}.png"
            dst.unlink(missing_ok=True)          # a fresh file, so stale hard links never see the new picture
            shutil.copyfile(render / f"f_{f:05d}.png", dst)
        old = final_cues.get(shot, (first, count))
        for f in list(final_events):
            if old[0] <= f < old[0] + old[1]:
                del final_events[f]
        for f in frames:
            if f in events:
                final_events[f] = events[f]
        final_cues[shot] = (first, count)
        print(f"{shot}: {count} frames from {first}, {sum(len(events.get(f, [])) for f in frames)} sound events")
    order = sorted(final_cues.items(), key=lambda kv: kv[1][0])
    (FILM / "shots.txt").write_text("".join(f"{n} {a} {c}\n" for n, (a, c) in order))
    (FILM / "events.txt").write_text("".join(f"{f} @frame {f}\n" + "".join(f"{f} {e}\n" for e in final_events[f])
                                             for f in sorted(final_events)))


def inorder():
    sys.path.insert(0, str(ROOT / "Tools"))
    import film
    out = FINAL / "InOrder"
    out.mkdir(exist_ok=True)
    for p in out.glob("*.png"):
        p.unlink()
    frames = film.timeline(film.load_cue())
    gaps, start = [], None
    for k, (kind, src, si, j, n, prefix) in enumerate(frames):
        name, _, _, o = film.CUT[si]
        if kind == "shot":
            folder = film.SOURCES[prefix][0]
            os.link(folder / f"f_{src:05d}.png", out / f"{k:05d}_{name.removeprefix(prefix)}.png")
        elif j == 0:
            gaps.append((k, k + n - 1, o.get("label") or o.get("text") or name))
    (out / "README.txt").write_text(
        "Every frame of the final cut in playing order (hard links to the frames in ../film and ../original: no extra space).\n"
        "The number is the frame of the film at 30 fps (frame / 30 = seconds). These are the raw renders; the grade,\n"
        "letterbox and titles are applied by Tools/film.py. Numbers missing from the sequence are generated in the edit:\n\n"
        + "".join(f"{a:05d}-{b:05d}  {label}\n" for a, b, label in gaps))
    print(f"InOrder: {len(frames)} frames, {len(gaps)} generated segments")


if __name__ == "__main__":
    args = sys.argv[1:]
    if args and args[0] != "--inorder":
        render = Path(args[0]) if Path(args[0]).is_absolute() else ROOT / args[0]
        merge(render, args[1:])
    inorder()
