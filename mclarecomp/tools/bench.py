#!/usr/bin/env python3
"""Mede o FPS do jogo numa cena FIXA e compara afinacoes.

Arranca o jogo, carrega o save (o mesmo sitio, a mesma hora do dia, carro
parado), deixa assentar e so entao conta. As linhas vem do cvar log_fps.

NAO medir na sequencia de atract: ela nao esta sincronizada com o relogio, os
tempos de carregamento variam, e ao fim de N segundos cada corrida esta numa
camara diferente. Isso da medianas que dizem qual foi a camara, nao qual foi o
desempenho -- ja aconteceu aqui e deu leituras contraditorias.

Uso:
    python tools/bench.py --tag base
    python tools/bench.py --tag readback_some --arg --readback_resolve=some
"""

import argparse
import os
import re
import statistics
import shutil
import subprocess
import time

EXE = os.path.join("out", "build", "win-amd64", "Midnight Club L.A RECOMP.exe")
LOGDIR = os.path.join("out", "build", "win-amd64", "logs")
GAME = os.path.abspath(os.path.join("..", "game"))
LINHA = re.compile(r"\[(\d{4}-\d\d-\d\d \d\d:(\d\d):(\d\d)\.\d+)\].*MCLA: fps=([0-9.]+) pior_frame=([0-9.]+)ms")


def limpar_logs():
    if os.path.isdir(LOGDIR):
        for f in os.listdir(LOGDIR):
            if f.endswith(".log"):
                try:
                    os.remove(os.path.join(LOGDIR, f))
                except OSError:
                    pass


# Teclas ESTENDIDAS: setas, Home/End/PgUp/PgDn, Insert/Delete. Sem o sinalizador
# KEYEVENTF_EXTENDEDKEY (0x1) o keybd_event manda o scancode da tecla equivalente
# do teclado numerico, e o SDL entrega KP_2/KP_6 em vez de Baixo/Direita -- o
# menu parecia ignorar as setas por causa disto.
ESTENDIDAS = {0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x2D, 0x2E}


def teclar(vk):
    ext = 1 if vk in ESTENDIDAS else 0
    subprocess.run(["powershell", "-NoProfile", "-Command",
                    "Add-Type -TypeDefinition 'using System;using System.Runtime.InteropServices;"
                    "public class K{[DllImport(\"user32.dll\")]public static extern void "
                    "keybd_event(byte k,byte s,uint f,UIntPtr e);}';"
                    f"[K]::keybd_event({vk},0,{ext},[UIntPtr]::Zero);Start-Sleep -Milliseconds 260;"
                    f"[K]::keybd_event({vk},0,{ext | 2},[UIntPtr]::Zero)"],
                   capture_output=True, timeout=30)


def focar():
    subprocess.run(["powershell", "-NoProfile", "-Command",
                    "Add-Type -TypeDefinition 'using System;using System.Runtime.InteropServices;"
                    "public class F{[DllImport(\"user32.dll\")]public static extern bool "
                    "SetForegroundWindow(IntPtr h);[DllImport(\"user32.dll\")]public static "
                    "extern bool ShowWindow(IntPtr h,int c);}';"
                    "$p=Get-Process mcla -ErrorAction SilentlyContinue;"
                    "if($p){[F]::ShowWindow($p.MainWindowHandle,9);"
                    "[F]::SetForegroundWindow($p.MainWindowHandle)}"],
                   capture_output=True, timeout=30)


SAVE = os.path.join(os.environ["USERPROFILE"], "Documents", "mclarecomp", "B13EBABEBABEBABE")
SAVE_REF = SAVE + ".bench"


def repor_save():
    """Poe o save de referencia antes de cada corrida.

    Sem isto as corridas nao sao comparaveis: o jogo faz autosave, por isso cada
    arranque comeca noutro sitio e a outra hora do dia -- e ja deu aqui a
    leitura absurda de MENOS trabalho dar MENOS FPS.
    """
    if not os.path.isdir(SAVE_REF):
        print("[aviso] nao ha save de referencia em", SAVE_REF)
        return
    shutil.rmtree(SAVE, ignore_errors=True)
    shutil.copytree(SAVE_REF, SAVE)


def correr(args, segundos):
    repor_save()
    limpar_logs()
    cmd = [EXE, "--game_data_root", GAME, "--log_fps=true"] + args
    proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        time.sleep(40)          # arranque
        focar()
        time.sleep(2)
        for _ in range(6):      # titulo -> carrega o save -> free roam
            teclar(0x0D)
            time.sleep(1.4)
        time.sleep(segundos)    # a contar, com o carro parado
    finally:
        proc.kill()
        proc.wait(timeout=30)
    time.sleep(1.0)


def ler(ultimos_segundos):
    """So as amostras dos ultimos N segundos da corrida.

    Usa o relogio do proprio log em vez de contar amostras: assim o corte nao
    depende do tempo de carregamento, que varia de corrida para corrida.
    """
    amostras = []
    for f in sorted(os.listdir(LOGDIR)):
        if not f.endswith(".log"):
            continue
        with open(os.path.join(LOGDIR, f), "r", errors="replace") as fh:
            for linha in fh:
                m = LINHA.search(linha)
                if m:
                    t = int(m.group(2)) * 60 + int(m.group(3))
                    amostras.append((t, float(m.group(4)), float(m.group(5))))
    if not amostras:
        return [], []
    # o minuto do log da a volta; normaliza a sequencia
    normal = []
    base = amostras[0][0]
    volta = 0
    anterior = base
    for t, f, w in amostras:
        if t < anterior:
            volta += 3600
        anterior = t
        normal.append((t + volta, f, w))
    fim = normal[-1][0]
    corte = fim - ultimos_segundos
    escolhidas = [(f, w) for t, f, w in normal if t >= corte]
    return [f for f, _ in escolhidas], [w for _, w in escolhidas]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--arg", action="append", default=[], help="argumento extra (repetivel)")
    ap.add_argument("--segundos", type=int, default=75)
    ap.add_argument("--janela", type=int, default=55,
                    help="quantos segundos FINAIS contam (o resto e arranque e carregamento)")
    a = ap.parse_args()

    correr(a.arg, a.segundos)
    fps, pior = ler(a.janela)
    if len(fps) < 20:
        print(f"[{a.tag}] amostras a menos ({len(fps)}) -- o jogo arrancou?")
        return 1
    fps_ord = sorted(fps)
    p10 = fps_ord[max(0, len(fps_ord) // 10)]
    print(f"[{a.tag}] {len(fps)}s medidos   "
          f"mediana {statistics.median(fps):5.1f}   "
          f"media {statistics.mean(fps):5.1f}   "
          f"p10 {p10:5.1f}   "
          f"min {min(fps):5.1f}   "
          f"pior frame {max(pior):6.1f} ms")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
