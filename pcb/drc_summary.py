"""Summarise a KiCad DRC or ERC JSON report: counts per type, then the first few of each.

Usage: python3 pcb/integrated/drc_summary.py report.json [type-to-skip ...]
"""
import collections
import json
import sys

d = json.load(open(sys.argv[1]))
skip = set(sys.argv[2:])
vs = [v for s in d.get("sheets", []) for v in s["violations"]] if "sheets" in d else \
    d.get("violations", []) + d.get("unconnected_items", []) + d.get("schematic_parity", [])
vs = [v for v in vs if v["type"] not in skip]
counts = collections.Counter((v["severity"], v["type"]) for v in vs)
print(f"{len(vs)} issues" + (f" (skipping {', '.join(sorted(skip))})" if skip else ""))
for (sev, typ), n in counts.most_common():
    print(f"  {n:4} {sev:8} {typ}")
seen = collections.Counter()
for v in vs:
    seen[v["type"]] += 1
    if seen[v["type"]] <= 4:
        items = "; ".join(i["description"] for i in v.get("items", []))
        print(f"- {v['type']}: {v['description']} | {items[:220]}")
