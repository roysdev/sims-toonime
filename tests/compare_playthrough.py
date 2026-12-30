"""Compare PNGs from two successful Daybloom --smoke runs."""

import argparse
from pathlib import Path


MAPS = {
    "lots.png": "clover-bay.png",
    "lots-maple.png": "maple-heights.png",
    "lots-peachbank.png": "peachbank.png",
}


def captures(folder):
    files = {p.name: p for p in folder.glob("*.png") if p.is_file()}
    if not files or (folder / "failure.txt").exists():
        raise argparse.ArgumentTypeError(f"Empty or failed playthrough in {folder}")
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("--check-maps", action="store_true",
                        help="Also compare the new lot picker views with large_assets/maps")
    args = parser.parse_args()
    if args.before.resolve() == args.after.resolve():
        parser.error("Use separate folders for the two runs")
    try:
        old, new = captures(args.before), captures(args.after)
    except argparse.ArgumentTypeError as error:
        parser.error(str(error))

    shared = old.keys() & new.keys()
    changed = {name for name in shared if old[name].read_bytes() != new[name].read_bytes()}
    differences = {
        "Missing": old.keys() - new.keys(),
        "Added": new.keys() - old.keys(),
        "Changed": changed,
    }
    print(f"{len(shared) - len(changed)} byte-identical PNGs")
    if args.check_maps:
        maps = Path(__file__).resolve().parents[1] / "large_assets" / "maps"
        differences["Map missing or different"] = {
            asset for view, asset in MAPS.items()
            if view not in new or not (maps / asset).is_file()
            or (maps / asset).read_bytes() != new[view].read_bytes()
        }
    for label, names in differences.items():
        if names:
            print(f"{label}: {', '.join(sorted(names))}")
    return int(any(differences.values()))


if __name__ == "__main__":
    raise SystemExit(main())
