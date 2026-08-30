#!/usr/bin/env python3
"""Encontra TODA a regiao de codigo que o codegen nao cobriu.

O find_orphans.py so acha orfas para as quais existe um ponteiro guardado nas
regioes de DADOS. Nao chega: tabelas de thunks de vtable sao alcancadas por um
ponteiro CALCULADO em runtime (lwz/lwz/mtctr/bctr a partir de um objeto), e
nenhum ponteiro para elas aparece nos dados. O jogo so morre quando la chega:

    [FATAL] Call to invalid or unregistered function at guest address 0x8249CBF0

Este script ataca o problema pelo lado oposto: em vez de procurar quem chama,
mede o que FICOU DE FORA. Varre cada funcao ja emitida ate ao seu terminador,
soma a cobertura, e o que sobra dentro da regiao de codigo sao lacunas. Cada
lacuna e depois "desmontada" em funcoes: salta padding, varre do inicio ate ao
terminador, repete ate ao fim da lacuna.

Uma lacuna que nao desmonte de forma limpa (varredura passa o fim da lacuna) e
reportada mas NAO emitida -- e provavelmente dados embutidos no meio do codigo.

Uso:
    python tools/find_gaps.py ../extracted/default.xex \
        --init generated/default/mcla_init.cpp \
        --hints config/mcla_functions.toml config/mcla_orphans_scan.toml \
        --code-base 0x82130000 --code-size 0x69D054
"""

import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from xex_image import XexImage, decode, sweep  # noqa: E402

MAPPING_RE = re.compile(r"\{\s*0x([0-9A-Fa-f]{8})\s*,")
HINT_RE = re.compile(r'"0x([0-9A-Fa-f]{8})"\s*=\s*\{\s*end\s*=\s*0x([0-9A-Fa-f]{8})')

PADDING = (0x00000000, 0x60000000, 0xFFFFFFFF)


def load_emitted(path):
    with open(path, "r", errors="replace") as fh:
        return sorted({int(m, 16) for m in MAPPING_RE.findall(fh.read())})


def load_hints(paths):
    out = {}
    for p in paths or []:
        if not os.path.exists(p):
            continue
        with open(p, "r", errors="replace") as fh:
            for a, b in HINT_RE.findall(fh.read()):
                out[int(a, 16)] = int(b, 16)
    return out


def coverage(img, starts, hints, code_hi):
    """[(lo, hi)] cobertos, por varredura de cada funcao emitida."""
    spans = []
    for i, s in enumerate(starts):
        nxt = starts[i + 1] if i + 1 < len(starts) else code_hi
        if s in hints:
            end = min(hints[s], nxt)
        else:
            end, _ = sweep(img, s, limit=min(0x4000, max(4, nxt - s + 4)))
            # A varredura nunca deve passar a funcao seguinte: se passar, o
            # terminador estava atras de um salto e o codegen partiu ali.
            end = nxt if end is None or end > nxt else end
        spans.append((s, end))
    return spans


def merge(spans):
    out = []
    for lo, hi in sorted(spans):
        if out and lo <= out[-1][1]:
            out[-1] = (out[-1][0], max(out[-1][1], hi))
        else:
            out.append((lo, hi))
    return out


def carve(img, lo, hi, starts_set, code_lo, code_hi):
    """Parte uma lacuna em funcoes. Devolve (candidatos, sobra_nao_resolvida).

    Regra conservadora: a lacuna INTEIRA e descartada se alguma peca saltar
    para um endereco que nao e inicio de funcao -- nem de uma ja emitida, nem
    de outra peca da mesma lacuna.

    Porque: um salto desses nao e uma tail call, e um salto para o MEIO de
    outra funcao (cabeca de ciclo, corpo de um case). Declarar a peca como
    funcao produz codigo gerado que rebenta em runtime com

        [FATAL] Unresolved call from 0x82608944 to 0x8260860C

    Foi o caso real da lacuna 0x82608634-0x82608974: sete pecas, todas a saltar
    para 0x8260860C, que e o cabecalho do ciclo -- dentro de uma funcao ja
    emitida -- que percorre uma tabela de saltos comecada precisamente em
    0x82608634. Ou seja: aquilo nao eram funcoes, era a tabela e os corpos dos
    cases de um switch cujo dono ja estava emitido.
    """
    found, pieces = [], []
    pc = lo
    while pc < hi:
        insn = img.word(pc)
        if insn in PADDING:
            pc += 4
            continue
        text, _kind, _dest = decode(insn, pc)
        if text.startswith("<op"):
            return found, (pc, hi)  # opcode que nem sabemos nomear: dados
        end, listing = sweep(img, pc, limit=min(0x4000, hi - pc + 4))
        if end is None or end > hi:
            return found, (pc, hi)
        pieces.append((pc, end, listing))
        found.append((pc, end, listing[-1][2], (end - pc) // 4))
        pc = end

    candidate_starts = {p[0] for p in pieces}
    for start, end, listing in pieces:
        for addr, insn, _text, _note in listing:
            _t, _k, dest = decode(insn, addr)
            if dest is None or start <= dest < end:
                continue
            if not (code_lo <= dest < code_hi):
                continue
            if dest in starts_set or dest in candidate_starts:
                continue
            return [], (lo, hi)  # salta para o meio de outra funcao: descarta
    return found, None


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("xex")
    ap.add_argument("--init", default="generated/default/mcla_init.cpp")
    ap.add_argument("--hints", nargs="*", default=[])
    ap.add_argument("--code-base", type=lambda s: int(s, 0), required=True)
    ap.add_argument("--code-size", type=lambda s: int(s, 0), required=True)
    ap.add_argument("--min-gap", type=int, default=4,
                    help="ignora lacunas menores que isto (bytes)")
    args = ap.parse_args()

    code_lo = args.code_base
    code_hi = code_lo + args.code_size
    img = XexImage(args.xex)
    starts = [s for s in load_emitted(args.init) if code_lo <= s < code_hi]
    hints = load_hints(args.hints)
    print(f"funcoes emitidas : {len(starts):,}")
    print(f"hints conhecidos : {len(hints)}")
    print(f"regiao de codigo : 0x{code_lo:08X}-0x{code_hi:08X}", flush=True)

    spans = merge(coverage(img, starts, hints, code_hi))
    covered = sum(hi - lo for lo, hi in spans)
    print(f"cobertos         : {covered:,} de {code_hi - code_lo:,} bytes "
          f"({100.0 * covered / (code_hi - code_lo):.2f}%)", flush=True)

    gaps = []
    prev = code_lo
    for lo, hi in spans:
        if lo - prev >= args.min_gap:
            gaps.append((prev, lo))
        prev = max(prev, hi)
    if code_hi - prev >= args.min_gap:
        gaps.append((prev, code_hi))
    print(f"lacunas          : {len(gaps)}  "
          f"({sum(hi - lo for lo, hi in gaps):,} bytes)\n", flush=True)

    emitted_set = set(starts) | set(hints)
    all_found, leftovers = [], []
    for lo, hi in gaps:
        found, rest = carve(img, lo, hi, emitted_set, code_lo, code_hi)
        all_found += [f for f in found if f[0] not in emitted_set]
        if rest:
            leftovers.append(rest)

    print(f"# funcoes recuperadas das lacunas : {len(all_found)}")
    print(f"# lacunas nao resolvidas (dados?) : {len(leftovers)}"
          f"  ({sum(hi - lo for lo, hi in leftovers):,} bytes)\n")
    print("[functions]")
    for start, end, term, n in all_found:
        print(f'"0x{start:08X}" = {{ end = 0x{end:08X} }}  # {n} instr, {term}')

    if leftovers:
        print("\n# --- nao resolvidas, provavelmente dados no meio do codigo ---")
        for lo, hi in leftovers[:40]:
            print(f"#   0x{lo:08X}-0x{hi:08X}  ({hi - lo} bytes)")
        if len(leftovers) > 40:
            print(f"#   ... mais {len(leftovers) - 40}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
