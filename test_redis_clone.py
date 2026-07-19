#!/usr/bin/env python3
"""
test_redis_clone.py  ---  Test harness for the Simplified Redis Clone

Drives the COMPILED BINARY through stdin/stdout, exactly as the real grader
will, and checks its output against the spec's own examples plus a set of
edge cases. Covers all 20 commands (Sections 1-5), including the bonus GMST.

Usage:
    python3 test_redis_clone.py                # builds (if needed) + tests ./redis_clone
    python3 test_redis_clone.py ./some_binary   # test an already-built binary

Exit code: 0 if every test passes, 1 if any test fails (CI-friendly).

Note on comparison: expected output is given as a LIST OF LINES, and actual
output is compared via str.splitlines(). Unlike raw string / shell
command-substitution comparison, splitlines() correctly distinguishes "ends
with a blank line" from "ends with nothing" -- no sentinel commands needed.
"""
import subprocess
import sys
import time
import os
import html as html_lib

# On some Windows setups, stdout defaults to a legacy codepage (e.g. cp1252)
# that can't encode the ✓ / ✗ symbols used below. Force UTF-8 where possible;
# fall back silently (older Python, or a stream that can't be reconfigured).
try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

BIN = sys.argv[1] if len(sys.argv) > 1 else "./redis_clone"
TOTAL = 0
PASSED = 0
FAILED = 0
CURRENT_SECTION = ""
RESULTS = []   # each: {section, name, passed, expected, actual, duration_ms}

# --- terminal colors (disabled automatically when not a real terminal, e.g.
#     when output is piped/redirected to a file) --------------------------
_TTY = sys.stdout.isatty()
def _c(code): return code if _TTY else ""
GREEN  = _c("\033[38;5;115m")
RED    = _c("\033[38;5;203m")
AMBER  = _c("\033[38;5;180m")
DIM    = _c("\033[2m")
BOLD   = _c("\033[1m")
RESET  = _c("\033[0m")


def build_if_needed():
    if BIN == "./redis_clone" and not os.path.exists(BIN):
        print("Binary not found -- building...")
        result = subprocess.run(
            ["g++", "-O2", "-std=c++17", "main.cpp", "store.cpp",
             "zset.cpp", "graph.cpp", "-o", "redis_clone"]
        )
        if result.returncode != 0:
            print("BUILD FAILED")
            sys.exit(1)
        print("Build OK.\n")


def run(input_text: str, timeout: float = 5.0):
    """Run the binary once with the given input. Returns (stdout, elapsed_ms)."""
    if not input_text.endswith("\n"):
        input_text += "\n"
    t0 = time.perf_counter()
    result = subprocess.run(
        [BIN], input=input_text, capture_output=True, text=True, timeout=timeout
    )
    elapsed_ms = (time.perf_counter() - t0) * 1000.0
    return result.stdout, elapsed_ms


def _record(name, passed, expected, actual, duration_ms):
    global TOTAL, PASSED, FAILED
    TOTAL += 1
    if passed:
        PASSED += 1
        print(f"  {GREEN}✓{RESET} {name} {DIM}({duration_ms:.1f}ms){RESET}")
    else:
        FAILED += 1
        print(f"  {RED}✗{RESET} {BOLD}{name}{RESET}")
        print(f"      {DIM}expected{RESET} {GREEN}{expected}{RESET}")
        print(f"      {DIM}actual  {RESET} {RED}{actual}{RESET}")
    RESULTS.append({
        "section": CURRENT_SECTION, "name": name, "passed": passed,
        "expected": expected, "actual": actual, "duration_ms": duration_ms,
    })


def test_case(name: str, input_text: str, expected_lines: list):
    """Run one test and record PASS/FAIL. Compares line-by-line (exact)."""
    actual, elapsed_ms = run(input_text)
    actual_lines = actual.splitlines()
    _record(name, actual_lines == expected_lines, expected_lines, actual_lines, elapsed_ms)


def test_case_realtime(name: str, chunk1: list, sleep_s: float,
                        chunk2: list, expected_lines: list):
    """
    For tests that need a REAL sleep between two writes into the SAME
    long-lived process (real-time TTL expiry). A plain run() with a static
    input string can't interleave a sleep mid-stream, so this drives the
    subprocess manually: write chunk1, flush, sleep, write chunk2, close
    stdin, read everything.
    """
    t0 = time.perf_counter()
    proc = subprocess.Popen(
        [BIN], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1
    )
    for line in chunk1:
        proc.stdin.write(line + "\n")
    proc.stdin.flush()
    time.sleep(sleep_s)
    for line in chunk2:
        proc.stdin.write(line + "\n")
    proc.stdin.close()
    actual = proc.stdout.read()
    proc.wait(timeout=5)
    elapsed_ms = (time.perf_counter() - t0) * 1000.0

    actual_lines = actual.splitlines()
    _record(name, actual_lines == expected_lines, expected_lines, actual_lines, elapsed_ms)


def section(title: str):
    global CURRENT_SECTION
    CURRENT_SECTION = title
    print(f"\n{BOLD}{title}{RESET}")
    print(f"{DIM}{'─' * min(70, len(title) + 4)}{RESET}")


# ==============================================================================
def generate_html_report(path: str):
    """
    Renders RESULTS as a self-contained HTML file (no network dependencies,
    no JS required) styled as a "bucket ledger": the hero visualization
    mirrors the project's own hash table -- one row per section, one small
    node per test, drawn as a chain -- since that's literally the structure
    every command in this project is built on.
    """
    from datetime import datetime

    # group results by section, preserving the order sections first appeared
    sections = {}
    for r in RESULTS:
        sections.setdefault(r["section"], []).append(r)

    pass_rate = (PASSED / TOTAL * 100.0) if TOTAL else 0.0
    ts = datetime.now().strftime("%Y-%m-%d %H:%M:%S")

    # ---- hero bucket-chain grid: one row per section --------------------
    bucket_rows = []
    for bidx, (sec_name, tests) in enumerate(sections.items()):
        nodes = []
        for i, t in enumerate(tests):
            cls = "node-pass" if t["passed"] else "node-fail"
            title = html_lib.escape(t["name"])
            nodes.append(f'<span class="node {cls}" title="{title}"></span>')
            if i < len(tests) - 1:
                nodes.append('<span class="link"></span>')
        bucket_rows.append(
            f'<div class="bucket-row">'
            f'<span class="bucket-label">B{bidx}</span>'
            f'<div class="chain">{"".join(nodes)}</div>'
            f'</div>'
        )

    # ---- section ledger cards --------------------------------------------
    section_html = []
    for sec_name, tests in sections.items():
        sec_pass = sum(1 for t in tests if t["passed"])
        rows = []
        for t in tests:
            icon_cls = "pass" if t["passed"] else "fail"
            icon = "✓" if t["passed"] else "✗"
            name = html_lib.escape(t["name"])
            dur = f'{t["duration_ms"]:.1f}ms'
            row = (
                f'<div class="row {icon_cls}">'
                f'<span class="row-icon">{icon}</span>'
                f'<span class="row-name">{name}</span>'
                f'<span class="row-dur">{dur}</span>'
                f'</div>'
            )
            if not t["passed"]:
                exp = html_lib.escape(repr(t["expected"]))
                act = html_lib.escape(repr(t["actual"]))
                row += (
                    f'<div class="diff">'
                    f'<div class="diff-line diff-exp">+ {exp}</div>'
                    f'<div class="diff-line diff-act">- {act}</div>'
                    f'</div>'
                )
            rows.append(row)
        section_html.append(
            f'<section class="ledger">'
            f'<div class="ledger-head">'
            f'<h2>{html_lib.escape(sec_name)}</h2>'
            f'<span class="ledger-count">{sec_pass}/{len(tests)}</span>'
            f'</div>'
            f'{"".join(rows)}'
            f'</section>'
        )

    doc = f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>redis_clone :: test report</title>
<style>
  :root {{
    --bg:        #1B1E27;
    --bg-card:   #232733;
    --border:    #323848;
    --text:      #E8E6E1;
    --text-dim:  #8B93A7;
    --pass:      #5FC9A8;
    --fail:      #E2725B;
    --accent:    #D9A441;
    --font: ui-monospace, "JetBrains Mono", "IBM Plex Mono", "Fira Code",
            Menlo, Consolas, monospace;
  }}
  * {{ box-sizing: border-box; }}
  body {{
    margin: 0; background: var(--bg); color: var(--text);
    font-family: var(--font); font-size: 14px; line-height: 1.6;
    -webkit-font-smoothing: antialiased;
  }}
  .wrap {{ max-width: 900px; margin: 0 auto; padding: 48px 24px 80px; }}
  a {{ color: inherit; }}

  header .eyebrow {{
    color: var(--accent); letter-spacing: 0.12em; font-size: 12px;
    font-weight: 700; text-transform: uppercase;
  }}
  header h1 {{
    margin: 8px 0 4px; font-size: 26px; font-weight: 700;
    letter-spacing: -0.01em;
  }}
  header .meta {{ color: var(--text-dim); font-size: 12.5px; }}

  .hero {{
    margin: 40px 0 48px; padding: 28px; border: 1px solid var(--border);
    border-radius: 10px; background: var(--bg-card);
  }}
  .hero-stat {{ display: flex; align-items: baseline; gap: 14px; }}
  .hero-stat .big {{
    font-size: 48px; font-weight: 700;
    color: {"var(--pass)" if FAILED == 0 else "var(--fail)"};
  }}
  .hero-stat .pct {{ color: var(--text-dim); font-size: 15px; }}
  .bar {{
    margin-top: 14px; height: 6px; border-radius: 3px; background: var(--border);
    overflow: hidden;
  }}
  .bar-fill {{
    height: 100%; width: {pass_rate:.2f}%;
    background: {"var(--pass)" if FAILED == 0 else "var(--fail)"};
  }}

  .buckets {{ margin-top: 26px; padding-top: 22px; border-top: 1px solid var(--border); }}
  .buckets-label {{
    color: var(--text-dim); font-size: 11px; letter-spacing: 0.1em;
    text-transform: uppercase; margin-bottom: 14px;
  }}
  .bucket-row {{ display: flex; align-items: center; gap: 10px; margin: 7px 0; }}
  .bucket-label {{ color: var(--accent); font-size: 11px; width: 26px; flex: none; }}
  .chain {{ display: flex; align-items: center; flex-wrap: wrap; }}
  .node {{
    width: 12px; height: 12px; border-radius: 3px; flex: none;
    display: inline-block;
  }}
  .node-pass {{ background: var(--pass); }}
  .node-fail {{ background: var(--fail); box-shadow: 0 0 0 2px rgba(226,114,91,0.25); }}
  .link {{ width: 9px; height: 2px; background: var(--border); flex: none; }}

  .ledger {{
    margin: 20px 0; border: 1px solid var(--border); border-radius: 10px;
    overflow: hidden; background: var(--bg-card);
  }}
  .ledger-head {{
    display: flex; align-items: center; justify-content: space-between;
    padding: 14px 18px; border-bottom: 1px solid var(--border);
  }}
  .ledger-head h2 {{ margin: 0; font-size: 14.5px; font-weight: 700; }}
  .ledger-count {{ color: var(--text-dim); font-size: 12.5px; }}

  .row {{
    display: flex; align-items: center; gap: 12px;
    padding: 10px 18px; border-bottom: 1px solid var(--border);
  }}
  .row:last-child {{ border-bottom: none; }}
  .row-icon {{ width: 14px; flex: none; font-weight: 700; }}
  .row.pass .row-icon {{ color: var(--pass); }}
  .row.fail .row-icon {{ color: var(--fail); }}
  .row-name {{ flex: 1; }}
  .row.fail .row-name {{ color: var(--fail); }}
  .row-dur {{ color: var(--text-dim); font-size: 12px; flex: none; }}

  .diff {{
    margin: 0 18px 12px 44px; padding: 10px 12px; border-radius: 6px;
    background: rgba(0,0,0,0.22); border: 1px solid var(--border);
    font-size: 12.5px;
  }}
  .diff-line {{ white-space: pre-wrap; word-break: break-word; }}
  .diff-exp {{ color: var(--pass); }}
  .diff-act {{ color: var(--fail); }}

  footer {{
    margin-top: 48px; padding-top: 18px; border-top: 1px solid var(--border);
    color: var(--text-dim); font-size: 12px;
  }}
</style>
</head>
<body>
<div class="wrap">

  <header>
    <div class="eyebrow">redis_clone // test report</div>
    <h1>Hash-table ledger</h1>
    <div class="meta">binary: {html_lib.escape(BIN)} &nbsp;·&nbsp; generated {ts}</div>
  </header>

  <div class="hero">
    <div class="hero-stat">
      <span class="big">{PASSED}/{TOTAL}</span>
      <span class="pct">{pass_rate:.1f}% passed{"" if FAILED == 0 else f" &nbsp;·&nbsp; {FAILED} failed"}</span>
    </div>
    <div class="bar"><div class="bar-fill"></div></div>

    <div class="buckets">
      <div class="buckets-label">buckets (one row per section, one node per test — chained, like the store itself)</div>
      {"".join(bucket_rows)}
    </div>
  </div>

  <main>
    {"".join(section_html)}
  </main>

  <footer>
    Generated by test_redis_clone.py. Re-run anytime with:
    <code>python3 test_redis_clone.py</code>
  </footer>

</div>
</body>
</html>
"""
    with open(path, "w", encoding="utf-8") as f:
        f.write(doc)


def main():
    build_if_needed()

    # --------------------------------------------------------------------
    section("Section 1: Basic Commands (SET / GET / DEL / EXISTS)")
    # --------------------------------------------------------------------
    test_case(
        "SET+GET basic",
        "SET name Armin\nGET name",
        ["Armin"],
    )
    test_case(
        "GET on missing key -> NULL",
        "GET missing",
        ["NULL"],
    )
    test_case(
        "EXISTS true/false",
        "SET name Armin\nEXISTS name\nEXISTS score",
        ["1", "0"],
    )
    test_case(
        "DEL removes key; missing DEL is silent no-op",
        "SET age 22\nDEL age\nEXISTS age\nDEL nosuchkey",
        ["0"],
    )
    test_case(
        "SET overwrites existing value",
        "SET x 1\nSET x 2\nGET x",
        ["2"],
    )

    # --------------------------------------------------------------------
    section("Section 2: Expiration (EXPIRE / TTL)")
    # --------------------------------------------------------------------
    test_case(
        "TTL on missing key -> -2",
        "TTL nope",
        ["-2"],
    )
    test_case(
        "TTL on key with no expiry -> -1",
        "SET p 1\nTTL p",
        ["-1"],
    )
    test_case(
        "EXPIRE sets TTL; reading TTL repeatedly does not shorten it",
        "SET t v\nEXPIRE t 100\nTTL t\nTTL t\nTTL t",
        ["100", "100", "100"],
    )
    test_case(
        "EXPIRE on a missing key must NOT create it",
        "EXPIRE ghost 10\nEXISTS ghost\nTTL ghost",
        ["0", "-2"],
    )
    test_case_realtime(
        "Real-time self-expiry (sleep 2s)",
        chunk1=["SET s v", "EXPIRE s 1", "GET s"],
        sleep_s=2.0,
        chunk2=["GET s", "TTL s", "EXISTS s"],
        expected_lines=["v", "NULL", "-2", "0"],
    )

    # --------------------------------------------------------------------
    section("Section 3: Lists (LPUSH / RPUSH / LPOP / RPOP / LRANGE)")
    # --------------------------------------------------------------------
    test_case(
        "LPUSH prepends (spec 'numbers' example)",
        "LPUSH numbers 10\nLPUSH numbers 20\nLRANGE numbers 0 1",
        ["20 10"],
    )
    test_case(
        "RPUSH appends (spec 'numbers' example continued)",
        "LPUSH numbers 10\nLPUSH numbers 20\nRPUSH numbers 30\nLRANGE numbers 0 2",
        ["20 10 30"],
    )
    test_case(
        "LPOP / RPOP remove from correct ends",
        "LPUSH numbers 10\nLPUSH numbers 20\nRPUSH numbers 30\n"
        "LPOP numbers\nRPOP numbers\nLRANGE numbers 0 5",
        ["20", "30", "10"],
    )
    test_case(
        "LPOP/RPOP on missing key -> NULL; empty list still EXISTS",
        "LPOP missing\nRPOP missing\nLPUSH one a\nLPOP one\nLPOP one\nEXISTS one",
        ["NULL", "NULL", "a", "NULL", "1"],
    )
    test_case(
        "LRANGE on missing key prints a blank line",
        "LRANGE missing 0 5",
        [""],   # splitlines() correctly captures a single blank-line output
    )

    # --------------------------------------------------------------------
    section("Section 4: Sorted Sets (ZADD / ZREM / ZSCORE / ZRANK)")
    # --------------------------------------------------------------------
    test_case(
        "ZADD + ZSCORE + ZRANK (spec 'leaderboard' example)",
        "ZADD leaderboard 120 Ali\nZADD leaderboard 90 Sara\nZADD leaderboard 150 Reza\n"
        "ZSCORE leaderboard Ali\nZRANK leaderboard Sara\nZRANK leaderboard Ali\n"
        "ZRANK leaderboard Reza",
        ["1", "1", "1", "120", "0", "1", "2"],
    )
    test_case(
        "ZADD on existing member updates score, returns 0, repositions rank",
        "ZADD s 10 a\nZADD s 20 b\nZADD s 5 a\nZSCORE s a\nZRANK s a\nZRANK s b",
        ["1", "1", "0", "5", "0", "1"],
    )
    test_case(
        "ZREM returns 1/0; removed member -> NULL score/rank",
        "ZADD s2 1 x\nZREM s2 x\nZREM s2 x\nZSCORE s2 x\nZRANK s2 x",
        ["1", "1", "0", "NULL", "NULL"],
    )

    # --------------------------------------------------------------------
    section("Section 5: Graph (GCREATE / GADDNODE / GADDEDGE / GCONNECTED / GMST)")
    # --------------------------------------------------------------------
    test_case(
        "GCONNECTED (spec 'roads' example, incl. unknown node -> 0)",
        "GCREATE roads\nGADDNODE roads Tehran\nGADDNODE roads Karaj\n"
        "GADDEDGE roads Tehran Karaj 35\nGADDEDGE roads Karaj Qazvin 110\n"
        "GADDEDGE roads Tehran Qom 150\nGCONNECTED roads Tehran Karaj\n"
        "GCONNECTED roads Tehran Qazvin\nGCONNECTED roads Qazvin Qom\n"
        "GCONNECTED roads Tehran Nowhere",
        ["1", "1", "1", "0"],
    )
    test_case(
        "GADDEDGE auto-creates missing endpoints (Qazvin/Qom never GADDNODE'd)",
        "GCREATE r2\nGADDEDGE r2 A B 1\nGCONNECTED r2 A B\nGCONNECTED r2 A C",
        ["1", "0"],
    )
    test_case(
        "GADDNODE is idempotent (no duplicate creation)",
        "GCREATE g2\nGADDNODE g2 X\nGADDNODE g2 X\nGADDEDGE g2 X Y 9\nGCONNECTED g2 X Y",
        ["1"],
    )
    test_case(
        "GMST on a tree = sum of all edge weights (spec 'roads' example)",
        "GCREATE roads2\nGADDEDGE roads2 Tehran Karaj 35\n"
        "GADDEDGE roads2 Karaj Qazvin 110\nGADDEDGE roads2 Tehran Qom 150\n"
        "GMST roads2",
        ["295"],
    )
    test_case(
        "GMST excludes the heaviest redundant edge in a cycle",
        "GCREATE cyc\nGADDEDGE cyc A B 1\nGADDEDGE cyc B C 2\n"
        "GADDEDGE cyc A C 100\nGMST cyc",
        ["3"],
    )
    test_case(
        "GMST sums per-component MSTs on a disconnected graph",
        "GCREATE disc\nGADDEDGE disc A B 5\nGADDEDGE disc C D 7\nGMST disc",
        ["12"],
    )
    test_case(
        "GCONNECTED / GMST on a missing graph -> safe defaults (0)",
        "GCONNECTED ghost a b\nGMST ghost",
        ["0", "0"],
    )

    # --------------------------------------------------------------------
    section("Cross-cutting: type safety across all value types + TTL inheritance")
    # --------------------------------------------------------------------
    test_case(
        "A key's type is enforced: wrong-type ops are safe no-ops",
        "SET k v\nLPUSH k 1\nGET k\nZADD k 1 m\nRPUSH q a\nSET q hi\n"
        "LRANGE q 0 5\nEXISTS q",
        ["v", "0", "", "1"],   # the "" is LRANGE's blank line, now mid-output
    )
    test_case_realtime(
        "Lists inherit TTL (no list-specific expiry code)",
        chunk1=["RPUSH q2 1", "RPUSH q2 2", "EXPIRE q2 1", "LRANGE q2 0 9"],
        sleep_s=2.0,
        chunk2=["LRANGE q2 0 9", "EXISTS q2"],
        expected_lines=["1 2", "", "0"],
    )
    test_case_realtime(
        "Sorted sets inherit TTL (no zset-specific expiry code)",
        chunk1=["ZADD z1 1 m", "EXPIRE z1 1", "ZSCORE z1 m"],
        sleep_s=2.0,
        chunk2=["ZSCORE z1 m", "EXISTS z1"],
        expected_lines=["1", "1", "NULL", "0"],
    )

    # --------------------------------------------------------------------
    report_path = "test_report.html"
    generate_html_report(report_path)

    print()
    print(f"{DIM}{'─' * 70}{RESET}")
    if FAILED > 0:
        print(f" {RED}{BOLD}{PASSED}/{TOTAL} passed, {FAILED} failed{RESET}")
    else:
        print(f" {GREEN}{BOLD}{PASSED}/{TOTAL} passed{RESET}")
    print(f" {DIM}report: {report_path} (open in a browser to see the full ledger visualization){RESET}")
    print(f"{DIM}{'─' * 70}{RESET}")
    sys.exit(1 if FAILED > 0 else 0)


if __name__ == "__main__":
    main()