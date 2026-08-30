#!/usr/bin/env python3
"""Materializa os symlinks dos submodulos que o Git no Windows nao criou.

O PROBLEMA

Algumas bibliotecas de terceiros (libmspack, o1heap) usam links simbolicos no
seu repositorio. No Windows, sem o Modo de Programador ligado, o Git nao os
consegue criar: em vez do link, deixa um ficheiro de texto com o caminho de
destino la dentro.

O compilador depois abre esse ficheiro e ve `../../libmspack/mspack/lzxd.c`
como se fosse codigo C, e a compilacao morre com

    lzxd.c:1:1: error: expected identifier or '('

que nao diz absolutamente nada sobre a causa real.

A SOLUCAO

Trocar cada um desses ficheiros por uma COPIA do que ele aponta. Funciona sem
privilegios nenhuns, e o resultado compila igual -- os links so existiam para
evitar duplicacao no repositorio de origem.

Uso:
    python mclarecomp/tools/corrigir_symlinks.py
"""

import os
import shutil
import subprocess
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
RAIZ = os.path.dirname(os.path.dirname(AQUI))
THIRDPARTY = os.path.join(RAIZ, "rexglue-sdk", "thirdparty")


def symlinks_de(repo):
    """Os caminhos que o repositorio declara como symlink (modo 120000)."""
    try:
        saida = subprocess.run(
            ["git", "ls-files", "-s"], cwd=repo, capture_output=True, text=True, check=True
        ).stdout
    except (subprocess.CalledProcessError, FileNotFoundError):
        return []
    caminhos = []
    for linha in saida.splitlines():
        partes = linha.split(None, 3)
        if len(partes) == 4 and partes[0] == "120000":
            caminhos.append(partes[3].strip())
    return caminhos


def main():
    if not os.path.isdir(THIRDPARTY):
        print("Nao ha " + THIRDPARTY)
        print("Corre primeiro:  git submodule update --init --recursive")
        return 1

    corrigidos = 0
    ja_bons = 0
    for nome in sorted(os.listdir(THIRDPARTY)):
        repo = os.path.join(THIRDPARTY, nome)
        if not os.path.isdir(repo):
            continue
        for rel in symlinks_de(repo):
            caminho = os.path.join(repo, rel.replace("/", os.sep))
            if not os.path.isfile(caminho):
                continue
            # Um symlink a serio, ou um ficheiro grande, nao e o caso que
            # queremos tratar. O sintoma e um ficheiro pequeno cujo conteudo e
            # um caminho relativo.
            if os.path.islink(caminho) or os.path.getsize(caminho) > 1024:
                ja_bons += 1
                continue
            with open(caminho, "rb") as fh:
                alvo = fh.read().decode("utf-8", "replace").strip()
            if not alvo or "\n" in alvo:
                ja_bons += 1
                continue
            destino = os.path.normpath(
                os.path.join(os.path.dirname(caminho), alvo.replace("/", os.sep))
            )
            if not os.path.isfile(destino):
                print(f"  [salta] {rel}: nao achei {alvo}")
                continue
            shutil.copyfile(destino, caminho)
            print(f"  {nome}/{rel}")
            corrigidos += 1

    if corrigidos:
        print(f"\n{corrigidos} ficheiros materializados.")
    else:
        print(f"Nada a fazer ({ja_bons} ja estavam bem).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
