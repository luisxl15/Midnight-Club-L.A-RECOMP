#!/usr/bin/env python3
"""Mostra o progresso do build (ninja) e prova de vida por CPU.

O ninja escreve "[123/456] ..." no build.log; um build de 30 mil funcoes passa
minutos sem nada de novo enquanto o clang mastiga um ficheiro de 2 MB, por isso
mostramos tambem o CPU dos clangs -- se estiver a subir, esta vivo.

Uso:  python tools/build_watch.py [--log build.log] [--once]
"""
import argparse, os, re, subprocess, sys, time

STEP = re.compile(r"\[(\d+)/(\d+)\]")


def last_step(log):
    done = total = 0
    line = ""
    try:
        with open(log, "r", errors="replace") as fh:
            for ln in fh:
                m = STEP.search(ln)
                if m:
                    done, total = int(m.group(1)), int(m.group(2))
                    line = ln.strip()
    except FileNotFoundError:
        pass
    return done, total, line


def clang_cpu():
    """Tempo de CPU total (s) dos processos clang -- prova de vida."""
    try:
        out = subprocess.run(
            ["powershell", "-NoProfile", "-Command",
             "(Get-Process clang*,ninja -ErrorAction SilentlyContinue |"
             " Measure-Object -Property CPU -Sum).Sum"],
            capture_output=True, text=True, timeout=30).stdout.strip()
        return float(out) if out else 0.0
    except Exception:
        return 0.0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--log", default="build.log")
    ap.add_argument("--once", action="store_true")
    ap.add_argument("--interval", type=int, default=60)
    a = ap.parse_args()

    t0 = time.time()
    prev_cpu = None
    while True:
        done, total, line = last_step(a.log)
        cpu = clang_cpu()
        pct = (100.0 * done / total) if total else 0.0
        alive = "" if prev_cpu is None else (
            " (vivo, +%.0fs CPU)" % (cpu - prev_cpu) if cpu > prev_cpu + 1
            else " (PARADO?)")
        print("%6.1f min  %5d/%-5d  %5.1f%%  cpu=%7.0fs%s" %
              ((time.time() - t0) / 60, done, total, pct, cpu, alive), flush=True)
        if line:
            print("        " + line[:110], flush=True)
        prev_cpu = cpu
        if a.once or (total and done >= total):
            return
        time.sleep(a.interval)


if __name__ == "__main__":
    main()
