"""Summarize a timing sweep directory (model/iss/run_timing.sh outputs) into
summary.md. Python is used only for sweep post-processing (CLAUDE.md)."""
import json
import pathlib
import re
import sys

out = pathlib.Path(sys.argv[1])
runs = {}
for f in sorted(out.glob("*.json")):
    runs[f.stem] = json.loads(f.read_text())
logs = {f.stem: f.read_text() for f in out.glob("*.log")}

base = runs["base"]
bc = base["timing"]["cycles"]
fb_hashes = set()
for name, log in logs.items():
    m = re.search(r"sha256 ([0-9a-f]{64})", log)
    fb_hashes.add(m.group(1) if m else "MISSING")


def row(name):
    r = runs[name]
    t, c, e = r["timing"], r["config"], r["exec"]
    cores = int(c["NUM_CORES"])
    cc = cores * t["cycles"]  # core-cycles
    pct = lambda x: f"{100.0 * x / cc:.1f}"
    return (f"| {name} | {c['LANES']} | {c['WARPS_PER_CORE']} | {cores} | "
            f"{c['SQRT_UNIT']} | {c['L_SQRT']} | {t['cycles']} | "
            f"{bc / t['cycles']:.3f} | {pct(t['issue'])} | {pct(t['busy'])} | "
            f"{pct(t['stall_dependency'])} | {pct(t['stall_unit'])} | "
            f"{pct(t['stall_memory'])} | {pct(t['stall_control'])} | "
            f"{pct(t['stall_no_warp'])} | {r['provenance']['config_hash'][:12]} |")


hdr = ("| run | LANES | WPC | CORES | SQRT_UNIT | L_SQRT | cycles | speedup vs base | "
       "issue % | busy % | dep % | unit % | mem % | ctrl % | no-warp % | config hash |\n"
       "|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|")
p = base["provenance"]
e = base["exec"]
lines = [
    "# Timing sweep 2026-12-17 (RM_BENCH, --rm 128 --timing)",
    "",
    f"Model `{p['model_version']}`, git `{p['git_commit']}`, dirty `{p['git_dirty']}`, "
    f"kernel sha256 `{p['kernel_sha256']}`.",
    "Baseline: parameter-file defaults with SQRT_UNIT=iterative (main-session decision). "
    "Percentages are of core-cycles (NUM_CORES x cycles); stall categories per "
    "model/iss/TIMING.md T-7.4. Speedup = base cycles / run cycles.",
    "",
    f"Framebuffer sha256 over all runs: {sorted(fb_hashes)} "
    f"({'identical' if len(fb_hashes) == 1 else 'DIFFERENT'}).",
    "",
    f"Baseline dynamic instructions: {e['warp_instructions']} warp, "
    f"{e['thread_instructions']} thread; thread instructions per pixel "
    f"{e['thread_instructions'] / 16384:.1f}; warp instructions per warp "
    f"{e['warp_instructions'] / 512:.1f}; SIMD efficiency {e['simd_efficiency']:.4f}.",
    f"Baseline memory port busy {base['timing']['mem_port_busy']} cycles "
    f"({100.0 * base['timing']['mem_port_busy'] / bc:.3f}% of cycles); "
    f"load bursts {base['timing']['load_bursts']}, store bursts {base['timing']['store_bursts']}.",
    "",
    "## Prediction runs (P-008..P-012)",
    "",
    hdr,
]
for n in ["base", "p008_lanes16", "p008_lanes32", "p009_warps2", "p009_warps8",
          "p010_cores2", "p010_cores4", "p011_pipelined"]:
    lines.append(row(n))
lines += ["", "## Analysis run for P-012 (not a prediction)", "", hdr,
          row("ana_p012_idealmem"),
          "", "## Sensitivity runs (not predictions)", "", hdr]
for n in sorted(k for k in runs if k.startswith("sens_")):
    lines.append(row(n))
lines += ["", "## Instruction mix (baseline, warp instructions)", ""]
mix = sorted(e["mix"].items(), key=lambda kv: -kv[1])
lines.append(", ".join(f"{k} {v}" for k, v in mix))
(out / "summary.md").write_text("\n".join(lines) + "\n")
print((out / "summary.md").read_text())
