#!/usr/bin/env python3
"""Monta o pacote que se distribui: quem baixa poe o ISO e joga.

    Midnight Club L.A RECOMP/
      Midnight Club L.A RECOMP.exe   o launcher (Electron)
      resources/app/                 o codigo do launcher
      bin/                           o jogo, os plugins de GPU e as DLLs do VC++
      game/                          vazia -- e onde o ISO do utilizador e extraido
      LEIA-ME.txt

Nada do conteudo do jogo entra aqui. Nem os dados, nem o default.xex. O disco
e de quem baixa, e o launcher recusa-se a extrair um que nao seja a versao
certa -- ver `verificarJogoExtraido` em launcher-electron/xiso.js.

Sobre `generated/`: e C++ traduzido a partir do default.xex, e so serve para
COMPILAR. Nao entra no pacote porque nao e preciso em execucao -- ja esta
dentro do executavel.

As DLLs do Visual C++ vao junto (implantacao "app-local", que a Microsoft
permite): sem elas o jogo so abre em quem ja tem o redistribuivel instalado, e
isso e o tipo de coisa que faz a pessoa desistir sem perceber porque.

Uso:
    python tools/empacotar.py
    python tools/empacotar.py --saida "D:/algum/lugar"
"""

import argparse
import json
import os
import shutil
import subprocess
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
MCLARECOMP = os.path.dirname(AQUI)
RAIZ = os.path.dirname(MCLARECOMP)
BUILD = os.path.join(MCLARECOMP, "out", "build", "win-amd64")
LAUNCHER = os.path.join(RAIZ, "launcher-electron")
ELECTRON = os.path.join(LAUNCHER, "node_modules", "electron", "dist")
SYS32 = os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "System32")

NOME = "Midnight Club L.A RECOMP"

DO_BUILD = [
    NOME + ".exe",
    "rexruntime.dll",
    "rexgpu-xenos.dll",
    "amd_fidelityfx_dx12.dll",
    "TracyClient.dll",
    "mclarecomp.default.toml",
]
DO_SISTEMA = ["msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll"]

# O codigo do launcher. `node_modules` NAO entra: a unica dependencia e o
# proprio Electron, que ja e o runtime.
DA_APP = ["main.js", "preload.js", "xiso.js", "extrator.js", "package.json"]

LEIAME = """MIDNIGHT CLUB: LOS ANGELES - RECOMP
by LuisXL15

COMO JOGAR

  1. Abra o "Midnight Club L.A RECOMP.exe" desta pasta.
  2. Arraste para a janela o ISO do seu disco de Midnight Club: Los Angeles
     (Xbox 360), ou clique em "Escolher ISO".
  3. Espere a extracao. Sao cerca de 6,5 GB.
  4. Clique em Jogar.

O QUE PRECISA DE TER

  Um ISO da SUA copia do jogo. Este pacote nao traz o jogo e nao funciona sem
  ele. Alem disso tem de ser a mesma versao do disco de que o jogo foi
  recompilado -- o launcher confere e recusa outra, porque com dados de outra
  versao o jogo nao arranca.

TECLAS

  F1   opcoes (resolucao interna, FSR, limite de FPS, mundo, sombras)
  F2   monitor de desempenho

ONDE FICAM AS COISAS

  game/    o jogo extraido e o ficheiro de definicoes
  bin/     o executavel do jogo

  Para comecar do zero, apague a pasta game/ e volte a por o ISO.
"""


def copiar(origem, destino, nome, obrigatorio=True):
    caminho = os.path.join(origem, nome)
    if not os.path.exists(caminho):
        print(("  [FALTA] " if obrigatorio else "  [salta] ") + nome)
        return not obrigatorio
    shutil.copy2(caminho, os.path.join(destino, nome))
    print("  " + nome)
    return True


def tamanho_de(pasta):
    total = 0
    for raiz, _, ficheiros in os.walk(pasta):
        for f in ficheiros:
            total += os.path.getsize(os.path.join(raiz, f))
    return total


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--saida", default=os.path.join(RAIZ, "dist"))
    a = ap.parse_args()

    if not os.path.exists(os.path.join(BUILD, NOME + ".exe")):
        print("Nao ha executavel em " + BUILD)
        print("Corre o 2-BUILD.bat primeiro.")
        return 1
    if not os.path.exists(os.path.join(ELECTRON, "electron.exe")):
        print("Nao ha Electron em " + ELECTRON)
        print("Corre `npm install` dentro de launcher-electron/.")
        return 1

    if os.path.exists(a.saida):
        shutil.rmtree(a.saida)
    os.makedirs(a.saida)

    # --- 1. o runtime do Electron, que e a maior parte do pacote -------------
    print("\nruntime do launcher/")
    shutil.copytree(ELECTRON, a.saida, dirs_exist_ok=True)
    # O executavel do Electron passa a ter o nome do jogo. E assim que se
    # empacota a mao: o Electron procura a app em resources/app/.
    os.replace(os.path.join(a.saida, "electron.exe"), os.path.join(a.saida, NOME + ".exe"))
    # O executavel copiado ainda tem por dentro o icone e o nome do Electron.
    # Renomear o ficheiro nao muda isso -- e o Gestor de Tarefas mostra o
    # FileDescription, nao o nome do ficheiro.
    marcar = os.path.join(AQUI, "marcar_exe.py")
    icone = os.path.join(MCLARECOMP, "recursos", "midnight.ico")
    r = subprocess.run(
        [sys.executable, marcar, os.path.join(a.saida, NOME + ".exe"),
         "--icone", icone, "--nome", NOME, "--autor", "LuisXL15"],
        capture_output=True, text=True,
    )
    print(r.stdout.rstrip() or r.stderr.rstrip())
    if r.returncode != 0:
        print("  [AVISO] o executavel ficou com a identidade do Electron")

    # O default_app.asar so serve para o ecra de boas-vindas do Electron.
    padrao = os.path.join(a.saida, "resources", "default_app.asar")
    if os.path.exists(padrao):
        os.remove(padrao)
    print("  {} ficheiros".format(sum(len(f) for _, _, f in os.walk(a.saida))))

    # --- 2. a app ------------------------------------------------------------
    app_dir = os.path.join(a.saida, "resources", "app")
    os.makedirs(app_dir, exist_ok=True)
    print("\nresources/app/")
    ok = True
    for nome in DA_APP:
        ok = copiar(LAUNCHER, app_dir, nome) and ok
    shutil.copytree(os.path.join(LAUNCHER, "renderer"), os.path.join(app_dir, "renderer"))
    print("  renderer/")

    # O package.json do pacote nao deve trazer devDependencies nem scripts que
    # apontem para o npm -- nada disso existe na maquina de quem baixa.
    pj = os.path.join(app_dir, "package.json")
    with open(pj, encoding="utf-8") as fh:
        dados = json.load(fh)
    for chave in ("devDependencies", "scripts"):
        dados.pop(chave, None)
    dados["name"] = "midnight-club-la-recomp"
    dados["productName"] = NOME
    with open(pj, "w", encoding="utf-8") as fh:
        json.dump(dados, fh, indent=2, ensure_ascii=False)

    # --- 3. o jogo -----------------------------------------------------------
    bin_dir = os.path.join(a.saida, "bin")
    os.makedirs(bin_dir)
    print("\nbin/")
    for nome in DO_BUILD:
        ok = copiar(BUILD, bin_dir, nome) and ok
    for nome in DO_SISTEMA:
        copiar(SYS32, bin_dir, nome, obrigatorio=False)

    # --- 4. o resto ----------------------------------------------------------
    os.makedirs(os.path.join(a.saida, "game"))
    with open(os.path.join(a.saida, "LEIA-ME.txt"), "w", encoding="utf-8") as fh:
        fh.write(LEIAME)
    print("\nraiz/\n  game/ (vazia)\n  LEIA-ME.txt")

    print("\npacote em {}\ntamanho {:.0f} MB".format(a.saida, tamanho_de(a.saida) / 1048576.0))
    if not ok:
        print("\nFALTARAM ficheiros -- ve as linhas [FALTA] acima.")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
