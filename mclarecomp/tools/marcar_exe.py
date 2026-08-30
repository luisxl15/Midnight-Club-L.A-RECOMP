#!/usr/bin/env python3
"""Poe icone e identidade num executavel ja compilado (Windows).

Porque isto existe: o launcher e o executavel do Electron renomeado. Renomear
o ficheiro nao muda o que esta la dentro -- ficava com o icone do Electron e,
pior, o Gestor de Tarefas mostrava "Electron", porque e o FileDescription que
ele apresenta e nao o nome do ficheiro.

O `rcedit` faz isto, mas e mais uma dependencia de npm para instalar. Por baixo
ele usa BeginUpdateResource/UpdateResource/EndUpdateResource, que sao API do
Windows e estao a uma chamada de ctypes de distancia.

Uso:
    python tools/marcar_exe.py "caminho/do.exe" --icone recursos/midnight.ico \\
        --nome "Midnight Club L.A RECOMP" --autor "LuisXL15"
"""

import argparse
import ctypes
import os
import struct
import sys
from ctypes import wintypes

RT_ICON = 3
RT_GROUP_ICON = 14
RT_VERSION = 16
IDIOMA = 1033  # ingles (EUA): e o idioma dos recursos que ja la estao

k32 = ctypes.WinDLL("kernel32", use_last_error=True)
k32.BeginUpdateResourceW.argtypes = [wintypes.LPCWSTR, wintypes.BOOL]
k32.BeginUpdateResourceW.restype = wintypes.HANDLE
k32.UpdateResourceW.argtypes = [
    wintypes.HANDLE, wintypes.LPCWSTR, wintypes.LPCWSTR,
    wintypes.WORD, wintypes.LPVOID, wintypes.DWORD,
]
k32.UpdateResourceW.restype = wintypes.BOOL
k32.EndUpdateResourceW.argtypes = [wintypes.HANDLE, wintypes.BOOL]
k32.EndUpdateResourceW.restype = wintypes.BOOL


def _erro(o_que):
    raise OSError(f"{o_que} falhou: erro {ctypes.get_last_error()}")


def ler_ico(caminho):
    """Devolve [(cabecalho_de_entrada, dados_da_imagem), ...] de um .ico."""
    with open(caminho, "rb") as fh:
        blob = fh.read()
    reservado, tipo, quantos = struct.unpack_from("<HHH", blob, 0)
    if reservado != 0 or tipo != 1:
        raise ValueError(f"{caminho} nao e um .ico")
    saida = []
    for i in range(quantos):
        # ICONDIRENTRY: 16 bytes, os ultimos 8 sao tamanho e offset.
        entrada = blob[6 + i * 16 : 6 + (i + 1) * 16]
        bytes_res, offset = struct.unpack_from("<II", entrada, 8)
        # So os 8 primeiros bytes (largura, altura, cores, reservado, planos,
        # bits) sao comuns as duas estruturas. Os 8 seguintes do .ico sao
        # tamanho + OFFSET, e no recurso passam a tamanho + ID.
        saida.append((entrada[:8], blob[offset : offset + bytes_res]))
    return saida


def grupo_de_icones(entradas):
    """Monta o RT_GROUP_ICON que aponta para os RT_ICON 1..N."""
    fora = struct.pack("<HHH", 0, 1, len(entradas))
    for i, (cabecalho, dados) in enumerate(entradas, start=1):
        # GRPICONDIRENTRY tem 14 bytes: 8 de cabecalho + 4 de tamanho + 2 de ID.
        # Escrever 18 (copiando 12 do .ico) desalinha a tabela toda e o Windows
        # desiste do icone sem dizer nada -- fica o icone generico.
        entrada = cabecalho + struct.pack("<IH", len(dados), i)
        assert len(entrada) == 14, len(entrada)
        fora += entrada
    return fora


# --- informacao de versao ---------------------------------------------------
#
# O VS_VERSIONINFO e uma arvore de blocos, cada um alinhado a 4 bytes. Nao ha
# atalho: monta-se a mao.


def _alinhar(b):
    return b + b"\0" * ((4 - len(b) % 4) % 4)


def _bloco(chave, valor=b"", tipo_texto=False, filhos=b""):
    chave_b = chave.encode("utf-16-le") + b"\0\0"
    corpo = _alinhar(struct.pack("<HHH", 0, 0, 0) + chave_b) [6:]  # so a chave alinhada
    # comprimento do valor: em CARACTERES se for texto, em bytes se for binario
    if tipo_texto:
        val_len = len(valor) // 2
    else:
        val_len = len(valor)
    cabeca = struct.pack("<HHH", 0, val_len, 1 if tipo_texto else 0)
    meio = _alinhar(cabeca + chave_b)
    conteudo = meio + _alinhar(valor) + filhos
    return struct.pack("<H", len(conteudo)) + conteudo[2:]


def versao_info(nome, autor, versao=(1, 0, 0, 0)):
    def texto(chave, valor):
        return _bloco(chave, valor.encode("utf-16-le") + b"\0\0", tipo_texto=True)

    campos = (
        texto("CompanyName", autor)
        + texto("FileDescription", nome)   # <- e este que o Gestor de Tarefas mostra
        + texto("FileVersion", ".".join(map(str, versao)))
        + texto("InternalName", nome)
        + texto("OriginalFilename", nome + ".exe")
        + texto("ProductName", nome)
        + texto("ProductVersion", ".".join(map(str, versao)))
    )
    tabela = _bloco("040904b0", filhos=campos)
    sfi = _bloco("StringFileInfo", filhos=tabela)
    traducao = _bloco("Translation", struct.pack("<HH", 0x0409, 0x04B0))
    vfi = _bloco("VarFileInfo", filhos=traducao)

    ffi = struct.pack(
        "<IIIIIIIIIIIII",
        0xFEEF04BD, 0x00010000,
        (versao[0] << 16) | versao[1], (versao[2] << 16) | versao[3],
        (versao[0] << 16) | versao[1], (versao[2] << 16) | versao[3],
        0x3F, 0x00, 0x00040004, 0x01, 0x00, 0, 0,
    )
    return _bloco("VS_VERSION_INFO", ffi, filhos=sfi + vfi)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("exe")
    ap.add_argument("--icone")
    ap.add_argument("--nome", required=True)
    ap.add_argument("--autor", default="")
    a = ap.parse_args()

    if not os.path.exists(a.exe):
        print("nao existe: " + a.exe)
        return 1

    h = k32.BeginUpdateResourceW(os.path.abspath(a.exe), False)
    if not h:
        _erro("BeginUpdateResource")

    def por(tipo, ident, dados):
        buf = ctypes.create_string_buffer(dados, len(dados))
        ok = k32.UpdateResourceW(
            h, wintypes.LPCWSTR(tipo), wintypes.LPCWSTR(ident), IDIOMA, buf, len(dados)
        )
        if not ok:
            _erro(f"UpdateResource(tipo={tipo}, id={ident})")

    if a.icone:
        entradas = ler_ico(a.icone)
        for i, (_, dados) in enumerate(entradas, start=1):
            por(RT_ICON, i, dados)
        por(RT_GROUP_ICON, 1, grupo_de_icones(entradas))
        print(f"  icone: {len(entradas)} tamanhos")

    por(RT_VERSION, 1, versao_info(a.nome, a.autor))
    print(f"  identidade: {a.nome}")

    if not k32.EndUpdateResourceW(h, False):
        _erro("EndUpdateResource")
    return 0


if __name__ == "__main__":
    sys.exit(main())
