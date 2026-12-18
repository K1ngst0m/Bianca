"""Export a contiguous path from the PC proof graph as a zero-based replay."""
import argparse
import json
from chain import folder, digest, inputs


def export(last, origin):
    nodes = []
    seen = set()
    while last != origin:
        if last is None or last in seen:
            raise ValueError("origin is not on the path")
        seen.add(last)
        path = folder(last)
        meta = json.loads((path / "proof.json").read_text())
        replay = path / "input.txt"
        if (digest(replay), digest(path / "log"), last) != (
                meta["input"], meta["log"], meta["id"]):
            raise ValueError(f"{last}: evidence changed")
        if nodes:
            child = nodes[-1][0]
            if (meta["end"], meta["source"], meta["state"], meta["card"]) != (
                    child["start"], child["source"], child["start_state"], child["start_card"]):
                raise ValueError(f"{last}: broken link")
        nodes.append((meta, inputs(replay, meta["end"] - meta["start"])))
        last = meta["parent"]
    offset = nodes[-1][0]["start"]
    for node, edges in reversed(nodes):
        for frame, action, edge in edges:
            print(frame + node["start"] - offset, action, edge)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("last")
    parser.add_argument("--after")
    args = parser.parse_args()
    export(args.last, args.after)
