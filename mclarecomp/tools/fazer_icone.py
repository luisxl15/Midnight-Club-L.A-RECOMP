# -*- coding: utf-8 -*-
"""Gera o icone do executavel a partir da arte do projeto.

Porque e composto e nao so o logo: o logo e uma faixa larga (1012x373). Metido
num quadrado fica com tarjas enormes em cima e em baixo e ilegivel a 32 px, que
e o tamanho a que o Windows o mostra na barra de tarefas. Entao o carro entra
como fundo -- que e o que da forma e cor reconheciveis em pequeno -- e o logo
por cima, que e o que identifica em grande.

Correr:  python tools/fazer_icone.py
"""
import os
import sys

from PIL import Image, ImageEnhance

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PROJETO = os.path.dirname(RAIZ)

FUNDO = os.path.join(PROJETO, "carro.png")
LOGO = os.path.join(PROJETO, "midnight_recomp.png")
SAIDA = os.path.join(RAIZ, "recursos", "midnight.ico")

LADO = 512  # desenha-se em grande e reduz-se; o contrario fica com serrilha
TAMANHOS = [(256, 256), (128, 128), (64, 64), (48, 48), (32, 32), (16, 16)]


def quadrado(im, lado):
    """Corta ao centro e redimensiona, sem deformar."""
    w, h = im.size
    m = min(w, h)
    im = im.crop(((w - m) // 2, (h - m) // 2, (w + m) // 2, (h + m) // 2))
    return im.resize((lado, lado), Image.LANCZOS)


def main():
    for p in (FUNDO, LOGO):
        if not os.path.exists(p):
            print(f"falta {p}", file=sys.stderr)
            return 1

    base = quadrado(Image.open(FUNDO).convert("RGBA"), LADO)
    # Escurecer um pouco: o logo e claro e precisa de contraste por baixo.
    base = ImageEnhance.Brightness(base).enhance(0.62)

    logo = Image.open(LOGO).convert("RGBA")
    largura = int(LADO * 0.86)
    altura = max(1, round(logo.height * largura / logo.width))
    logo = logo.resize((largura, altura), Image.LANCZOS)
    base.alpha_composite(logo, ((LADO - largura) // 2, (LADO - altura) // 2))

    # Cantos arredondados, como os icones modernos do Windows.
    from PIL import ImageDraw

    mascara = Image.new("L", (LADO, LADO), 0)
    ImageDraw.Draw(mascara).rounded_rectangle(
        (0, 0, LADO - 1, LADO - 1), radius=int(LADO * 0.18), fill=255
    )
    base.putalpha(mascara)

    os.makedirs(os.path.dirname(SAIDA), exist_ok=True)
    base.save(SAIDA, format="ICO", sizes=TAMANHOS)
    print(f"{SAIDA}  ({', '.join(f'{w}x{h}' for w, h in TAMANHOS)})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
