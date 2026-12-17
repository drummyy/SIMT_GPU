# xsim capability suite: results

ADR 0001 decision 5 requires this suite. Testbenches may use only the constructs that this suite shows work. Anything listed under
"Banned or restricted constructs" below must not appear in `dv/` code, or only in the
restricted form given.

- **Simulator:** Vivado Simulator v2025.2 (xsim v2025.2 64-bit, SW Build 6299465, IP Build
  6300035), with the precompiled UVM 1.2 library (`-L uvm`).
- **Host:** Arch Linux (x86_64). The host matters for one result: the `xsc` link failure in
  the DPI section.
- **Run date:** 2026-12-17. Result: `SUMMARY: 85 as expected, 19 known gaps (behaving as
  documented), 0 NOT as expected`, runner exit status 0.

## How to run

```
source scripts/env.sh
bash dv/capability/run.sh            # every probe; ~7 minutes (UVM is most of it)
bash dv/capability/run.sh sva uvm    # selected probes
```

The runner prints one line per build, compile-fail case, variant and cross-check. It ends with a
`SUMMARY:` line and exits nonzero if anything is `NOT-AS-EXPECTED`. All output goes to
`dv/capability/build/` (generated, proprietary tool output: never commit it).

Every feature has a PASS variant and at least one variant that must fail in one exact way.
The expected evidence is exact: counted log lines, exact assertion counts, exact coverage
percentages and exact UVM summary counts. Each simulation runs under `timeout`. A
`KNOWN-GAP` variant documents an xsim defect. Its expectations are the observed (wrong)
output, so the runner notices if a tool update changes the behavior. A known gap is not
support.

## Verdict table

| # | Feature | Probe | Verdict | Variants (as expected + known gaps) |
|---|---|---|---|---|
| 1 | Covergroups: coverpoints, explicit/array/default/ignore/illegal bins, `iff`, crosses, `sample()` with arguments, clocked sampling, `per_instance`, `get_coverage`/`get_inst_coverage`; xcrg text report agrees with the in-simulation numbers | `covergroup` | **Supported** | build + 4 |
| 2 | Concurrent SVA in a `bind` file: `\|->`, `\|=>`, `##n`, `##[m:n]`, `##[1:$]` with `throughout`, `disable iff` (also aborts in-flight attempts), `$rose $fell $stable $past`, `assume`, assertions without an action block, pass action | `sva` | **Supported** | build + 12 |
| 2b | SVA, further operators: `[*n]`, `[*0:$]`, `[->n]`, `[=n]`, `$onehot0 $isunknown $changed $countones`, local variables, `first_match`, `within`, `intersect`, `and`, `or`, `if/else`, default clocking, named and parameterized sequences/properties | `sva_ext` | **Supported** | build + 18 |
| 2c | SVA: `cover property`, `until` family, `nexttime`, `always [m:n]`, `eventually [m:n]`, `s_eventually`, `strong()`, `accept_on`/`sync_reject_on`, `b[*1:$]`/`b[+]`, `default disable iff`, `.triggered`, `@(sequence)` | `sva_gaps` | **Not supported** (see banned list) | 3 rejected at compile; 10 known gaps |
| 3 | Immediate assertions, `$error`, `$fatal`, `$stop`, exit status, timeouts | `immediate` | **Supported, with restrictions:** exit status never reports a failure; deferred assertions are ignored | build + 8, 1 gap |
| 4 | Constrained random: `rand`/`randc`, `dist`, implication, `solve before`, `foreach`, dynamic-array `size()`, inline `with`, `constraint_mode`, `rand_mode`, `std::randomize`, `pre/post_randomize`, seed reproducibility | `random` | **Supported, with restrictions** (no `unique {}`; `dist` combined with other constraints on the same variable is skewed; capture the `randomize()` result in an `int`) | build + 10, 2 cross-checks, 1 compile reject, 2 gaps |
| 5 | UVM 1.2: phases, factory type/instance overrides, `config_db` (glob paths), sequences/sequencer/driver/monitor, analysis ports and `uvm_analysis_imp_decl`, objections, verbosity, `+UVM_TESTNAME`, report summary | `uvm` | **Supported, with restrictions** (UVM built with `UVM_NO_DPI`: no `uvm_hdl_*` backdoor, no regex `config_db` paths) | build + 11, 1 gap |
| 6 | DPI-C with a C++17 model: `int`, `bit [31:0]` output, `longint`, `string`, open arrays, `context` import functions and tasks, export functions and a time-consuming export task | `dpi` | **Supported** with the host-`g++` flow | build + 2, 1 compile reject |
| 6b | DPI through `xsc` (the documented flow) | `dpi_xsc` | **Not working on this host** (link fails) | 1 gap |
| 7 | Language: interfaces, modports, clocking blocks, virtual interfaces, packages, parameterized modules/interfaces/classes, typedefs, enums, packed structs/unions, classes (inheritance, virtual methods, static members, `$cast`), queues, associative and dynamic arrays, strings, streaming, fork/join variants, semaphores, mailboxes, events | `lang` | **Supported, with restrictions** (`wait fork` after a kill; 1-bit results widened to 64 bits) | build + 2, 2 gaps |
| 8 | Code coverage: statement, branch, condition and toggle (`-cc_type sbct`), xcrg HTML report | `codecov` | **Supported, with restrictions** (statements counted per line; no condition coverage of `&&`/`\|\|` terms) | build + 3, 2 gaps |

## Exact commands

These are the commands the runner uses (see `run.sh` and each `probe.cfg`).

```
# compile (add -L uvm for UVM code)
xvlog -sv [-L uvm] --log xvlog.log <files...>

# elaborate
xelab <top> -s snap [-L uvm -timescale 1ns/1ps] \
      [-sv_root <dir> -sv_lib libcapdpi] \
      [-cc_type sbct -cov_db_dir <ccdir>] \
      --log xelab.log

# simulate (batch); every random run gets its seed twice: to the solver and to the probe
timeout -k 10 <seconds> xsim snap -R -sv_seed <N> -testplusarg CAP_SEED=<N> \
      -testplusarg <plusarg>... [-cov_db_dir <fcdir> -cov_db_name <name>] -log sim.log

# functional coverage report (text)
xcrg -cov_db_dir <fcdir> -cov_db_name <name> -report_format text \
     -report_dir <dir> -log xcrg.log

# code coverage report (HTML only); <dir> must already exist
mkdir -p <dir>
xcrg -cov_db_dir <ccdir> -cov_db_name snap -report_dir <dir> -log ccov.log

# DPI-C model (host compiler; xsc's link fails here, see below)
g++ -std=c++17 -O2 -Wall -Wextra -Werror -fPIC -shared \
    -I"$XILINX_VIVADO/data/xsim/include" -o <dir>/libcapdpi.so model.cpp
```

`<ccdir>` is the directory that **contains** `xsim.codeCov/`, not `xsim.codeCov` itself.

## How failures show up (and what xsim does not do)

**xsim exits 0 after every kind of failure.** The suite shows exit status 0 after:
`$error`, `$fatal(1)`, a failing immediate assertion, a failing concurrent assertion,
an illegal covergroup bin, `UVM_ERROR`, `UVM_FATAL`, and `$stop` in `-R` mode.
`-onerror quit` does not change this. **xelab** can print an `ERROR:` and still exit 0 with a
runnable snapshot (`eventually [m:n]`: `ERROR: [XSIM 43-3209] ... Unsupported construct.`).
A hang gives `timeout`'s 124. The only nonzero exits seen are rejected builds and crashes.

Exact message forms (line starts):

| Source | Log line |
|---|---|
| `$error("m")` | `Error: m` |
| `$fatal(1, "m")` | `Fatal: m` (run ends; exit 0) |
| immediate `assert` without `else` | `Error: Assertion violation` |
| concurrent `assert property` | `ERROR: Assertion failed.` followed by `Time: .. Started: .. Scope: /tb/u_dut/u_sva File: <f> Line:<n>`. This prints even when there is an action block, so a failure with `else $error(...)` gives two lines. |
| illegal bin | `ERROR: For covergroup Instance 'fn' of covergroup 'pkg::cg', Illegal bin value = '15' in bin 'bad' of coverpoint 'cp_v' was hit while sampling. ...` |
| failed `obj.randomize()` | `WARNING: File: <f> Line: <n> : randomize failed to meet constraint.` (a **warning**, nothing else) |
| failed `std::randomize()` | `WARNING: File:  Line: 0 : randomize failed to meet constraint.` |
| `uvm_error` / `uvm_fatal` | `UVM_ERROR <file>(<line>) @ <t>: <path> [ID] msg` (or `UVM_ERROR @ <t>: ...`); summary lines `UVM_ERROR :   20`, `UVM_FATAL :    0` |
| `$stop` in `-R` | `$stop called at time : 2 ns`, run ends, exit 0 |

**DV runners must therefore:**
1. Run every `xvlog`, `xelab` and `xsim` under `timeout`, and treat 124 as a failure.
2. Fail the build if `xvlog.log` or `xelab.log` has any line starting `ERROR` or `CRITICAL`,
   even when the exit status is 0. Treat each `WARNING` as a failure unless it is on a
   reviewed allow-list. Unsupported features are reported only as warnings (deferred
   assertions, `cover property`), so an ignored warning means a silently skipped check.
3. Decide pass/fail from the simulation log, never from the exit status:
   - no line matching `^(Error|ERROR|Fatal|FATAL)`;
   - no `^UVM_(ERROR|FATAL) ` message, and summary counts `UVM_ERROR :    0` and
     `UVM_FATAL :    0` both present;
   - an end-of-test sentinel printed in `final_phase`/`final` after all checks (the suite uses
     `CAP_DONE checks=N fails=0`). A missing sentinel is a failure: it catches `$fatal`,
     `$stop`, early `$finish` and crashes.
4. Treat `randomize failed to meet constraint` as a failure (it is only a warning), and
   check the `randomize()` result in code (capture it in an `int` first; see below).
5. Print the seed in the log and pass it as both `-sv_seed N` and a plusarg, so the
   test can report it (the suite prints `CAP_SEED <N>`). The same seed gives an identical
   stream and different seeds give different streams (cross-checks `same_seed` and `diff_seed`).
6. Collect code coverage into a fresh database per run (see below), and check that xcrg
   actually wrote a report (it exits 0 when it writes nothing).

## Banned or restricted constructs

Each entry names the probe/variant that shows the behavior.

### Banned (silently wrong, or rejected)

| Construct | What xsim 2025.2 does | Evidence | Use instead |
|---|---|---|---|
| `cover property` / `cover sequence` | Ignored, with only a warning `XSIM 43-4127 ... "System Verilog Cover" is not supported yet ... ignored` | `sva_gaps/g_cover` (0 of 1 counted) | `assert property (... ) <pass action>`: the pass action runs only on non-vacuous success (`sva/pass`: `a_range` pass count exact). For functional coverage, use a covergroup sampled from the pass action, or covergroups. |
| `until`, `s_until`, `until_with`, `s_until_with` | Never fail | `sva_gaps/g_until` | `(b && !c)[*0:$] ##1 c` (`sva_ext/x_until_alt`) or `b throughout c[->1]` (`sva_ext/x_with`) |
| `nexttime`, `s_nexttime` | Checks the current cycle, not the next | `sva_gaps/g_nexttime` | `##1` |
| `always [m:n]`, `s_always` | Also checks cycle t+n+1 (false failure) | `sva_gaps/g_always` | `##m b[*(n-m+1)]` (built from the tested `##n` and `[*n]`; not itself probed) |
| `eventually [m:n]` | xelab prints `ERROR: [XSIM 43-3209] ... Unsupported construct.`, exits 0, then false failures | `sva_gaps/g_eventually` | `##[m:n] b` |
| `s_eventually`, `strong(...)` | Fail at the attempt's first clock | `sva_gaps/g_strong` | Bounded `##[1:N]`, plus an end-of-test check that nothing is outstanding |
| `accept_on`, `reject_on`, `sync_accept_on`, `sync_reject_on` | Fail on every clock | `sva_gaps/g_accept_on`, `g_sync_reject_on` | `disable iff` or explicit implication |
| `b[*1:$]`, `b[+]` (unbounded repetition with a lower bound >= 1) | False failures | `sva_gaps/g_rep1` | `b throughout (##[1:$] c)` (`sva/unb`, `sva_ext/x_dly_unb`) or `[*0:$]` (`sva_ext/x_rep_0inf`), both of which work |
| `default disable iff` | Rejected by xelab (`XSIM 43-3980`) | `sva_gaps/default_disable` | an explicit `disable iff (...)` on every property |
| `seq.triggered`, `@(sequence)` | Rejected by xelab (`XSIM 43-3980`) | `sva_gaps/seq_triggered`, `seq_event` | a property whose pass action sets a flag or triggers an event |
| Deferred immediate assertions `assert #0`, `assert final` | Ignored, with only a warning `XSIM 43-4455` | `immediate/deferred` | plain immediate `assert` at a stable point (e.g. after `#0` or on a clock edge) |
| `unique {}` constraints | Rejected by xelab (`XSIM 43-3980`) | `random/unique_constraint` | `foreach (a[i]) foreach (a[j]) if (i < j) a[i] != a[j];` |
| `uvm_hdl_read/deposit/force` (UVM backdoor) | `UVM_FATAL [UVM_HDL_READ] uvm_hdl DPI routines are compiled off` (xsim's UVM is built with `UVM_NO_DPI`) | `uvm/hdl_backdoor` | front-door access, or a bound interface for observation |
| `uvm_config_db` paths written as `/regex/` | Silently never match | `uvm/cfg_regex` | glob paths (`"uvm_test_top.env.agt.*"`) |
| DPI imports returning a packed array (`function bit [31:0] f()`) | Illegal (IEEE 1800-2017 35.5.5); xvlog warns `VRFC 10-9602`, xelab fails `XSIM 43-3409` | `dpi/packed_result` | `output bit [31:0]` argument, or `int`/`longint` result |
| Selecting from a function call result (`q.max()[0]`) | Not IEEE; xelab segfaults (`XSIM 43-3316 SIGSEGV`) | found while writing `lang` | assign to a temporary first |

### Restricted (allowed only in the stated form)

| Construct | Problem | Evidence | Rule |
|---|---|---|---|
| `wait fork` | Hangs forever if any child of the process was killed (`disable fork`, `process::kill`) | `lang/waitfork_kill` | Only inside the guarded pattern `fork begin fork ... join_any; disable fork; end join`, and never after a kill in the same process |
| 1-bit expression results used in a 64-bit context (`inside`, `$cast(...) && ...`, `randomize()`) | The upper bits are garbage, or the result reads as 0 | `lang/widen64`, `random/ret_widen` | Assign to a `bit`/`int` first, then use it |
| `dist` on a variable that also appears in another constraint (e.g. implication) | Weights are distorted (value 0: 1034/2000 against an expected ~500) | `random/dist_mixed` | Use `dist` only on variables with no other constraint, or check the distribution with a covergroup |
| `randomize()` result | Failure is only a warning | `random/contra`, `std_contra` | `int ok = obj.randomize(); if (!ok) \`uvm_fatal(...)` |
| Code-coverage statement score | Counted per source line: an unexecuted assignment on the same line as its `if` still counts | `codecov/line_gran` | Do not sign off on statement coverage alone; branch coverage catches this case (83.33). The Verible formatter keeps `if (c) x <= y;` on one line, so this pattern will occur in RTL |
| Code-coverage condition score | Only `if` conditions are scored as whole expressions; terms of `&&`/`\|\|` are not | `codecov/cond_hole` | Cover term combinations with covergroups or SVA pass actions when they matter |
| DPI build via `xsc` | Link fails on this host: `ERROR: [XSIM 43-4452] Linking failed for "xsim.dir/work/xsc/dpi.so"` (bundled binutils 2.37 cannot read the host's `libmvec.so.1` `.relr.dyn`) | `dpi_xsc` | Build with host `g++` (command above) and `xelab -sv_root -sv_lib` |
| Initialized variable declarations inside `initial`/tasks | `VRFC 10-3824` warning when neither `static` nor `automatic` is given | found while writing `random` | Write `static`/`automatic` explicitly (or declare, then assign) |

### Tool-flow notes

- **Functional coverage:** in-simulation `get_coverage()`/`get_inst_coverage()` and the xcrg
  text report agree exactly. Two xcrg cosmetic oddities: the cross `Automatic` row shows
  Percent 0.75, and `AvgInstScore` is half the true value. Use the in-simulation numbers or
  the per-coverpoint rows. A spurious warning `XSIM 43-4398 ... implicit VOID cast` appears
  for `void'(cg.get_inst_coverage())`; it is on the build allow-list of the covergroup probe.
- **Code coverage:** the database is per snapshot (`<xelab -cov_db_dir>/xsim.codeCov/snap`),
  and every `xsim` run **adds** to it. xsim's own `-cov_db_dir/-cov_db_name` do not move it.
  For per-test numbers, copy a pristine database before each run (the codecov probe does
  this). xcrg writes HTML only. It does not create a missing `-report_dir` (it prints `Error :
  Unable to create ...` and exits 0). Pointing `-cov_db_dir` at `xsim.codeCov` itself, as
  xcrg's `-help` example does, silently writes nothing.
- **Toggle coverage** covers ports and internal variables, per bit (`codecov/tog_hole`:
  `cnt [1] | 1 | 0`).
- **Concurrent-assertion scope** in a bind is reported as the bound instance
  (`/sva_tb/u_dut/u_sva`).
- **`%t`** prints in the precision unit (ps) unless `$timeformat` is set.
- **UVM:** `+UVM_TESTNAME` works without DPI (`[NO_DPI_TSTNAME]` info); an unknown name gives
  `UVM_FATAL [INVTST]`.

## Verible

`make lint` runs `verible-verilog-lint` with its default rules on every `.sv` under `rtl/` and
`dv/`. Its default `parameter-name-style` rule rejects localparams such as `NUM_ITEMS`. That
rule conflicts with the project convention of UPPER_SNAKE_CASE parameters (`CLAUDE.md`). The suite
avoids the conflict (`NITEMS`), but RTL and DV will hit it. The rule set needs a decision
(e.g. a `.rules.verible_lint` that allows UPPER_SNAKE_CASE). Verible's parser also rejects
`first_match(...) ##n ...` written inline. Put `first_match` in a named sequence.
