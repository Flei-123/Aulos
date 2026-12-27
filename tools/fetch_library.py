#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Downloads the recordings behind the orchestra instruments.

    python3 -I tools/fetch_library.py [target] [--dry-run]

Source: VS Chamber Orchestra: Community Edition (github.com/sgossner/VSCO-2-CE),
licence file CC0 1.0; its readme asks for credit. Pinned to one commit so that
everybody gets the same files. The result is a cache outside any repository.
"""
import concurrent.futures
import json
import os
import re
import sys
import urllib.parse
import urllib.request

COMMIT = "440300901dfe9275fd84e0b7763af1f8443ae62e"
TREE = f"https://api.github.com/repos/sgossner/VSCO-2-CE/git/trees/{COMMIT}?recursive=1"
RAW = f"https://raw.githubusercontent.com/sgossner/VSCO-2-CE/{COMMIT}/"
LIMIT_BYTES = 2 * 10**9

WANTED = [
    r"^Strings/(Violin|Viola|Cello) Section/(spic|Spic|susVib|susvib|trem|Trem|pizz|pizzT|Pizz)/",
    r"^Strings/Solo Contrabass/(Spic|SusVib|Trem|Pizz)/",
    r"^Strings/Solo Violin/(Arco Vib|spic)/",
    r"^Strings/Harp/",
    r"^Brass/(F Horn|Tenor Trombone|Tuba|Trumpet)/(sus|stac)/",
    r"^Woodwinds/Flute/(susvib|stac)/", r"^Woodwinds/Oboe/(Sus|Stacc)/",
    r"^Woodwinds/Clarinet/(susLong|stac)/", r"^Woodwinds/Bassoon/(sus|stac)/",
    r"^Woodwinds/Piccolo/(Sus|Stac)/", r"^Percussion/Glock/", r"^Keys/Organ/Quiet/NT5_Man3",
    r"^Keys/Upright Nr1/UR1_[A-G]\d_(pp|mf|f)_RR1", r"^Percussion/Timpani/",
    r"^Percussion/(Anvil_Hit1|BDrumNewhit|Snare2-HitSN|cymbal-crash1|gongHit|susCymb1-(cresc|hit_))",
    r"^LICENSE", r"^README",
]


def listing():
    with urllib.request.urlopen(TREE, timeout=60) as reply:
        return [x for x in json.load(reply)["tree"] if x["type"] == "blob"]


def safe_name(path):
    """One flat, shell friendly file name per recording, folders kept as directories."""
    parts = [re.sub(r"[^A-Za-z0-9._#-]+", "_", p) for p in path.split("/")]
    if any(p in ("", ".", "..") for p in parts):
        raise ValueError("unsafe path in listing: " + path)
    return os.path.join(*parts)


def fetch(entry, target):
    out = os.path.join(target, safe_name(entry["path"]))
    if os.path.exists(out) and os.path.getsize(out) == entry["size"]:
        return 0
    os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
    for attempt in range(4):
        try:
            with urllib.request.urlopen(RAW + urllib.parse.quote(entry["path"]), timeout=120) as reply:
                data = reply.read()
            if len(data) != entry["size"]:
                raise IOError("short download")
            with open(out + ".part", "wb") as f:
                f.write(data)
            os.replace(out + ".part", out)
            return len(data)
        except OSError:
            if attempt == 3:
                raise
    return 0


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    default = os.environ.get("AULOS_LIBRARY") or os.path.expanduser("~/.cache/aulos/vsco2")
    target = os.path.abspath(args[0] if args else default)
    chosen = [x for x in listing() if any(re.search(p, x["path"]) for p in WANTED)]
    total = sum(x["size"] for x in chosen)
    print(f"{len(chosen)} files, {total / 1e6:.0f} MB -> {target}", flush=True)
    if total > LIMIT_BYTES:
        sys.exit("selection is larger than the 2 GB cache limit")
    if "--dry-run" in sys.argv:
        return
    os.makedirs(target, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        for i, _ in enumerate(pool.map(lambda e: fetch(e, target), chosen), 1):
            if i % 200 == 0:
                print(f"{i}/{len(chosen)}", flush=True)
    print("done")


if __name__ == "__main__":
    main()
