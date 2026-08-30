#!/usr/bin/env python3
"""Aplica patches do Xenia Canary ao XEX, ANTES do codegen.

Porque antes: os patches do Xenia sao escritas na memoria do convidado feitas
em runtime. Num emulador isso chega -- ele interpreta/JIT-a as instrucoes que
la estao nesse momento. Aqui NAO: o codigo PowerPC foi traduzido para C++ e
compilado; mudar os bytes da imagem em runtime nao muda uma linha do codigo
nativo que ja esta a correr. Um patch de codigo so tem efeito se entrar antes
do codegen, para o tradutor ver as instrucoes novas.

(Um patch a DADOS funcionaria dos dois lados; nos patches deste jogo sao todos
a codigo -- ramos condicionais que passam a incondicionais e imediatos.)

O XEX de saida fica com encryption_type = NONE e a imagem em claro. Nao e
preciso reencriptar: o carregador do SDK trata XEX_ENCRYPTION_NONE
(xex_module.cpp:344, 519, 590, 646) tao bem como o normal, e assim nao e
preciso implementar o AES no sentido da cifra.

Uso:
    python tools/apply_patches.py ../extracted/default.xex \
        ../../patches/mcla_ce_xenia.patch.toml --list
    python tools/apply_patches.py ../extracted/default.xex \
        ../../patches/mcla_ce_xenia.patch.toml \
        --enabled-from config/mcla_patches_enabled.txt \
        --out ../extracted/default.patched.xex
"""

import argparse
import os
import struct
import sys
import tomllib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from xex_image import XexImage, decode  # noqa: E402

# Tipos de valor do formato do Xenia -> (tamanho, empacotador)
KINDS = {
    "be8": (1, lambda v: struct.pack(">B", v & 0xFF)),
    "be16": (2, lambda v: struct.pack(">H", v & 0xFFFF)),
    "be32": (4, lambda v: struct.pack(">I", v & 0xFFFFFFFF)),
    "be64": (8, lambda v: struct.pack(">Q", v & 0xFFFFFFFFFFFFFFFF)),
    "f32": (4, lambda v: struct.pack(">f", float(v))),
    "f64": (8, lambda v: struct.pack(">d", float(v))),
    "string": (None, lambda v: v.encode("ascii")),
    "u16string": (None, lambda v: v.encode("utf-16-be")),
    "array": (None, lambda v: bytes(v)),
}


def load_enabled(path):
    """Nomes dos patches a ligar, um por linha; '#' comenta."""
    names = []
    with open(path, "r", encoding="utf-8") as fh:
        for line in fh:
            line = line.split("#", 1)[0].strip()
            if line:
                names.append(line)
    return names


def writes_of(patch):
    """[(va, bytes, kind, valor)] de um bloco [[patch]]."""
    out = []
    for kind, (size, pack) in KINDS.items():
        for entry in patch.get(kind, []):
            out.append((entry["address"], pack(entry["value"]), kind, entry["value"]))
    return sorted(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("xex")
    ap.add_argument("patchfile", nargs="+")
    ap.add_argument("--out")
    ap.add_argument("--enable", action="append", default=[],
                    help="nome de um patch a ligar (repetivel)")
    ap.add_argument("--enabled-from", help="ficheiro com um nome por linha")
    ap.add_argument("--list", action="store_true", help="so mostra o que existe")
    args = ap.parse_args()

    # Varios ficheiros de patches: o do Xenia e o nosso local. Juntam-se numa
    # so lista; o nome de cada patch tem de ser unico entre todos.
    patches, docs = [], []
    for path in args.patchfile:
        with open(path, "rb") as fh:
            d = tomllib.load(fh)
        docs.append((path, d))
        for entry in d.get("patch", []):
            entry["_from"] = os.path.basename(path)
            patches.append(entry)
    doc = docs[0][1]

    img = XexImage(args.xex)
    media_id = struct.unpack_from(">I", img.raw, img.headers[0x00040006])[0]
    want_title = int(doc["title_id"], 16)

    print(f"XEX      : {args.xex}")
    print(f"           title 0x{img.title_id:08X}  media 0x{media_id:08X}  "
          f"base 0x{img.load_address:08X}")
    for path, d in docs:
        tid = int(d["title_id"], 16)
        print(f"patches  : {os.path.basename(path)}  ->  {d.get('title_name', '?')} "
              f"(0x{tid:08X}, {len(d.get('patch', []))} patches)")
        if tid != img.title_id:
            raise SystemExit(f"[ERRO] {path}: title id nao e o deste XEX")

    enabled = list(args.enable)
    if args.enabled_from:
        enabled += load_enabled(args.enabled_from)

    if args.list or not enabled:
        print(f"\n{len(patches)} patches disponiveis "
              f"({'nenhum ligado' if not enabled else ''}):")
        for p in patches:
            mark = "[X]" if p["name"] in enabled else "[ ]"
            print(f"  {mark} {p['name']}   ({len(writes_of(p))} escritas)"
                  f"   -- {p.get('author', '?')}  [{p.get('_from', '?')}]")
            if p.get("desc"):
                print(f"        {p['desc'][:100]}")
        if args.list:
            return 0
        raise SystemExit("\n[ERRO] nada para aplicar: usa --enable ou --enabled-from")

    known = {p["name"] for p in patches}
    for name in enabled:
        if name not in known:
            raise SystemExit(f"[ERRO] patch desconhecido: {name!r}")
    if not args.out:
        raise SystemExit("[ERRO] falta --out")

    # Imagem em claro, do inicio ate onde o ficheiro chega.
    image = bytearray(img.read(img.load_address, img.stored_size))
    print(f"\nimagem   : {img.stored_size:,} bytes desencriptados")

    applied = 0
    for p in patches:
        if p["name"] not in enabled:
            continue
        print(f"\n  {p['name']}  ({p.get('author', '?')})")
        for va, data, kind, value in writes_of(p):
            off = va - img.load_address
            if off < 0 or off + len(data) > len(image):
                raise SystemExit(f"[ERRO] 0x{va:08X} fora da imagem")
            before = bytes(image[off & ~3: (off & ~3) + 4])
            image[off:off + len(data)] = data
            after = bytes(image[off & ~3: (off & ~3) + 4])
            old_t = decode(struct.unpack(">I", before)[0], va & ~3)[0]
            new_t = decode(struct.unpack(">I", after)[0], va & ~3)[0]
            print(f"    0x{va:08X}  {kind:<6} {before.hex().upper()} -> "
                  f"{after.hex().upper()}   ({old_t} -> {new_t})")
            applied += 1

    # Escrita: cabecalho intacto, imagem em claro, encryption_type = NONE.
    out = bytearray(img.raw[:img.pe_offset] + bytes(image))
    fmt_off = img.headers[0x000003FF]
    struct.pack_into(">H", out, fmt_off + 4, 0)   # 0 = XEX_ENCRYPTION_NONE
    with open(args.out, "wb") as fh:
        fh.write(out)

    print(f"\n{applied} escritas aplicadas.")
    print(f"gravado  : {args.out}  ({len(out):,} bytes, encryption=NONE)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
