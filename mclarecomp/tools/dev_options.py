#!/usr/bin/env python3
"""Extrai as opcoes de programador do MCLA a partir dos stubs de registo.

O jogo traz um sistema de opcoes de debug com ~540 entradas (Shadows, notrees,
noimpostors, extrad3dmem...). Cada uma tem um stub de registo com sempre a
mesma forma:

    addis r11, 0, HI(nome)      addis r10, 0, HI(no)
    addi  r5, r11, LO(nome)     addi  r3, r10, LO(no)
    addi  r6, 0, 0              addi  r4, 0, <valor por omissao>
    b     0x821C06C8            <- registador

Daqui saem os pares (nome, endereco do no). O VALOR da opcao vive em no+4 --
foi assim que o LARecomp lhes mexeu, e e onde o nosso hook escreve.

NEM TODAS AS OPCOES FAZEM ALGUMA COISA. Muitas ficaram na build retail so
como entrada registada e nao ha uma unica instrucao que as leia -- foi o caso
do `notraffic` e do `nopeds`, que se escreviam sem efeito nenhum. Com --vivas o
script varre a imagem toda a procura de quem toca no no fora dos stubs de
registo, e diz quais e que valem a pena expor no menu.

Uso:
    python tools/dev_options.py ../extracted/default.xex
    python tools/dev_options.py ../extracted/default.xex --filtro shadow
    python tools/dev_options.py ../extracted/default.xex --vivas
"""

import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from xex_image import XexImage  # noqa: E402

INICIO = 0x827A76E0
FIM = 0x827B8598
REGISTADOR = 0x821C06C8


def sext16(v):
    return v - 0x10000 if v & 0x8000 else v


def ler_string(img, endereco, limite=64):
    try:
        dados = img.read(endereco, limite)
    except SystemExit:
        return None
    fim = dados.find(b"\x00")
    if fim <= 0:
        return None
    texto = dados[:fim]
    if not all(32 <= c < 127 for c in texto):
        return None
    return texto.decode("ascii")


# Os dois getters: recebem o no em r3 e devolvem o valor ja convertido.
GETTER_INT = 0x821C0750
GETTER_FLOAT = 0x821C07C0


def consumidores(img, nos, inicio_stubs, fim_stubs):
    """Para cada no, os sitios onde o jogo LE mesmo a opcao.

    Ha duas formas de consumo, e so estas duas contam:

      1. bool:      lwz r11, 4(rA) ; cmpli r11,0 ; branch
      2. numerica:  addi r3, rA, <no> ; bl 0x821C0750 (atoi) ou 0x821C07C0 (atof)

    O que NAO conta e o registo. Ele tambem toca no no -- escreve-lhe o nome e
    zera o valor -- e como ha registos INLINE fora do bloco de stubs (o do
    `bypasscutscenecam` esta em 0x823CC178, a escrever `stw r11,4(r3)` a mao),
    filtrar por intervalo de enderecos nao chega. Filtra-se por o que a
    instrucao faz: escritas nunca sao consumo.
    """
    achados = {no: [] for no in nos}
    base = img.load_address
    dados = img.read(base, img.stored_size)
    n = len(dados) // 4

    def palavra(k):
        return struct.unpack_from(">I", dados, k * 4)[0]

    def bl_para_getter(k):
        """True se alguma das 4 instrucoes seguintes chama um dos getters."""
        for d in range(1, 5):
            if k + d >= n:
                return False
            w = palavra(k + d)
            if (w & 0xFC000003) == 0x48000001:
                desloc = w & 0x03FFFFFC
                if desloc & 0x02000000:
                    desloc -= 0x04000000
                return base + (k + d) * 4 + desloc in (GETTER_INT, GETTER_FLOAT)
        return False

    regs = {}
    for k in range(n):
        w = palavra(k)
        va = base + k * 4
        op = w >> 26
        rt = (w >> 21) & 31
        ra = (w >> 16) & 31
        imm = sext16(w & 0xFFFF)
        if op == 15:  # addis
            if ra == 0:
                regs[rt] = (imm << 16) & 0xFFFFFFFF
            else:
                regs.pop(rt, None)
            continue
        if op in (14, 32, 34, 40):  # addi, lwz, lbz, lhz
            endereco = ((regs[ra] + imm) & 0xFFFFFFFF) if ra in regs else None
            if endereco is not None:
                if op in (32, 34, 40) and endereco - 4 in achados:
                    achados[endereco - 4].append(va)
                elif op == 14 and endereco in achados and bl_para_getter(k):
                    achados[endereco].append(va)
            if op == 14:
                if ra in regs:
                    regs[rt] = (regs[ra] + imm) & 0xFFFFFFFF
                elif ra == 0:
                    regs[rt] = imm & 0xFFFFFFFF
                else:
                    regs.pop(rt, None)
            else:
                regs.pop(rt, None)
            continue
        if op in (16, 18, 19):  # saltos: o rasto dos registos acaba aqui
            regs.clear()
    return achados


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("xex")
    ap.add_argument("--filtro", help="so mostra as opcoes cujo nome contenha isto")
    ap.add_argument("--inicio", type=lambda s: int(s, 0), default=INICIO)
    ap.add_argument("--fim", type=lambda s: int(s, 0), default=FIM)
    ap.add_argument("--vivas", action="store_true",
                    help="so as opcoes que o jogo realmente le (ver docstring)")
    args = ap.parse_args()

    img = XexImage(args.xex)
    encontrados = []

    endereco = args.inicio
    while endereco < args.fim:
        # procura o `b <registador>` que fecha cada stub
        insn = img.word(endereco)
        if (insn & 0xFC000000) == 0x48000000:  # b
            desloc = insn & 0x03FFFFFC
            if desloc & 0x02000000:
                desloc -= 0x04000000
            if endereco + desloc == REGISTADOR:
                # as seis instrucoes antes do salto trazem os operandos
                base = endereco - 24
                regs = {}
                for i in range(6):
                    w = img.word(base + i * 4)
                    op = w >> 26
                    rt = (w >> 21) & 31
                    ra = (w >> 16) & 31
                    imm = sext16(w & 0xFFFF)
                    # mascarar a 32 bits: o SIMM vem com sinal e um addis de
                    # 0x8200 daria negativo em Python
                    if op == 15:  # addis
                        regs[rt] = ((regs.get(ra, 0) if ra else 0) + (imm << 16)) & 0xFFFFFFFF
                    elif op == 14:  # addi
                        regs[rt] = ((regs.get(ra, 0) if ra else 0) + imm) & 0xFFFFFFFF
                nome = ler_string(img, regs.get(5, 0)) if regs.get(5) else None
                no = regs.get(3, 0)
                if nome and no:
                    encontrados.append((nome, no, regs.get(4, 0), endereco - 24))
        endereco += 4

    if args.filtro:
        alvo = args.filtro.lower()
        encontrados = [e for e in encontrados if alvo in e[0].lower()]

    if args.vivas:
        leitores = consumidores(img, {e[1] for e in encontrados}, args.inicio, args.fim)
        vivas = [e for e in encontrados if leitores[e[1]]]
        print(f"{len(vivas)} de {len(encontrados)} opcoes sao mesmo lidas pelo jogo")
        print()
        print(f"{'nome':<34} {'valor+4':>10}  omissao  quem le")
        for nome, no, omissao, _ in sorted(vivas):
            sitios = leitores[no]
            lista = " ".join(f"0x{a:08X}" for a in sitios[:3])
            if len(sitios) > 3:
                lista += f" (+{len(sitios) - 3})"
            print(f"{nome:<34} 0x{no + 4:08X}  {omissao:>7}  {lista}")
        return 0

    print(f"{len(encontrados)} opcoes de programador\n")
    print(f"{'nome':<34} {'no':>10} {'valor+4':>10} {'stub':>10}  omissao")
    for nome, no, omissao, stub in sorted(encontrados):
        print(f"{nome:<34} 0x{no:08X} 0x{no + 4:08X} 0x{stub:08X}  {omissao}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
