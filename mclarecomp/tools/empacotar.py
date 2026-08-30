#!/usr/bin/env python3
"""Monta a pasta que se distribui: quem baixa poe o ISO e joga.

O que entra:
  bin/       o executavel, os plugins e o config de fabrica
  launcher/  o launcher e a arte
  JOGAR.bat  o atalho
  game/      vazia, e onde o launcher poe os dados extraidos do ISO

O que NAO entra, de proposito: nada do conteudo do jogo. O ISO e de quem baixa.

As DLLs do Visual C++ vao junto (implantacao "app-local", que a Microsoft
permite): sem elas o jogo so abre em quem ja tem o pacote redistribuivel
instalado, e isso e o tipo de coisa que faz a pessoa desistir sem entender.

Uso:
    python tools/empacotar.py
    python tools/empacotar.py --saida "D:/algum/lugar"
"""

import argparse
import os
import shutil
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
MCLARECOMP = os.path.dirname(AQUI)
RAIZ = os.path.dirname(MCLARECOMP)
BUILD = os.path.join(MCLARECOMP, "out", "build", "win-amd64")
SYS32 = os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "System32")

DO_BUILD = [
    "Midnight Club L.A RECOMP.exe",
    "rexruntime.dll",
    "rexgpu-xenos.dll",
    "amd_fidelityfx_dx12.dll",
    "TracyClient.dll",
    "mclarecomp.default.toml",
]

DO_SISTEMA = ["msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll"]

DO_LAUNCHER = ["launcher.ps1", "Xiso.cs"]
ARTE = ["midnight_recomp.png", "carro.png"]

LEIAME = """MIDNIGHT CLUB: LOS ANGELES - RECOMP
by LuisXL15

COMO JOGAR

  1. Abra o JOGAR.bat
  2. Arraste o ISO do seu disco para a janela (ou clique em Escolher ISO)
  3. Espere a extracao terminar -- sao uns 6,5 GB, demora alguns minutos
  4. Clique em JOGAR

A extracao acontece uma vez so. Da proxima vez o launcher ja abre com o
botao JOGAR pronto.


O QUE E ISTO

O jogo foi RECOMPILADO: o codigo do Xbox 360 foi traduzido para C++ na hora de
compilar e virou um executavel x86-64 nativo. O processador nao e emulado --
nao ha interpretacao de instrucoes em tempo real, como num emulador.

O console em volta dele ainda e: a placa de video do 360 (o Xenos) e o sistema
do console sao emulados enquanto o jogo roda, com codigo derivado do Xenia. Por
isso o jogo e nativo, mas o desempenho ainda depende dessa camada.

Voce precisa do seu proprio disco. Nenhum conteudo do jogo vem aqui dentro; o
launcher so le o ISO que voce apontar.


CONFIGURACOES

Dentro do jogo, F1 abre o menu de configuracoes: resolucao, filtro de imagem
(FSR), sombras, transito, limite de FPS e as correcoes especificas desta
versao. Cada opcao explica o que faz e o que e recomendado.


SE NAO ABRIR

  - "Falta o pacote Visual C++": instale o Microsoft Visual C++
    Redistributable (x64). As DLLs vao junto no pacote, mas em alguns
    sistemas o Windows exige o pacote instalado.
  - "Versao diferente": o seu ISO nao e a mesma versao do disco com que o
    jogo foi recompilado. Pode tentar mesmo assim, mas e provavel que trave.
  - Placa de video: precisa de suporte a DirectX 12.
"""


def copiar(origem, destino, nome, obrigatorio=True):
    caminho = os.path.join(origem, nome)
    if not os.path.exists(caminho):
        if obrigatorio:
            print("  [FALTA] " + nome)
            return False
        print("  [salta] " + nome)
        return True
    shutil.copy2(caminho, os.path.join(destino, nome))
    tamanho = os.path.getsize(caminho)
    print("  {:<28} {:>8.1f} MB".format(nome, tamanho / 1048576.0))
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--saida", default=os.path.join(RAIZ, "dist"))
    a = ap.parse_args()

    if not os.path.exists(os.path.join(BUILD, "Midnight Club L.A RECOMP.exe")):
        print("Nao ha executavel em " + BUILD)
        print("Corre o 2-BUILD.bat primeiro.")
        return 1

    if os.path.exists(a.saida):
        shutil.rmtree(a.saida)
    bin_dir = os.path.join(a.saida, "bin")
    lan_dir = os.path.join(a.saida, "launcher")
    os.makedirs(bin_dir)
    os.makedirs(lan_dir)
    os.makedirs(os.path.join(a.saida, "game"))

    ok = True
    print("\nbin/")
    for nome in DO_BUILD:
        ok = copiar(BUILD, bin_dir, nome) and ok
    for nome in DO_SISTEMA:
        copiar(SYS32, bin_dir, nome, obrigatorio=False)

    print("\nlauncher/")
    for nome in DO_LAUNCHER:
        ok = copiar(os.path.join(RAIZ, "launcher"), lan_dir, nome) and ok
    for nome in ARTE:
        copiar(RAIZ, lan_dir, nome, obrigatorio=False)

    print("\nraiz/")
    ok = copiar(RAIZ, a.saida, "JOGAR.bat") and ok
    with open(os.path.join(a.saida, "LEIA-ME.txt"), "w", encoding="utf-8") as fh:
        fh.write(LEIAME)
    print("  LEIA-ME.txt")

    total = 0
    for pasta, _, ficheiros in os.walk(a.saida):
        for f in ficheiros:
            total += os.path.getsize(os.path.join(pasta, f))
    print("\npacote em {}\ntamanho {:.0f} MB".format(a.saida, total / 1048576.0))
    if not ok:
        print("\nFALTARAM ficheiros -- ve as linhas [FALTA] acima.")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
