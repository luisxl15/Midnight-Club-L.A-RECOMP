# Midnight Club: Los Angeles — RECOMP

Recompilação estática de **Midnight Club: Los Angeles** (Xbox 360) para PC.

Não é emulação do processador: o código PowerPC do `default.xex` é traduzido
para C++ e compilado nativamente para x64. O SDK trata do kernel do 360, do
sistema de ficheiros, do áudio e da GPU (Xenos → Direct3D 12).

![logo](midnight_recomp.png)

## Precisa do seu próprio disco

**Este repositório não traz o jogo, nem pode.** Não há aqui dados, texturas,
áudio nem o executável original — e também não há o C++ gerado a partir dele,
porque esse continua a ser o código do jogo noutra forma.

Para compilar precisa de um ISO da sua própria cópia de Midnight Club: Los
Angeles para Xbox 360. O projeto foi feito contra uma versão específica do
disco: `default.xex` com 9.252.864 bytes, SHA-1 do primeiro MB
`2ac1e4f500e06f4267c9180a36aa1056e0303f29`. Outra versão provavelmente não
arranca — o código traduzido deixa de bater com os dados.

## Estado

| | |
|---|---|
| Jogável | free roam em Los Angeles, corridas, menus, cutscenes |
| Desempenho | ~30 FPS numa GTX 1650 a 1280×720 |
| Resolução interna | 720p / 1080p / 1440p / 4K |
| Reescalonamento | FSR 2 e FSR 3.1, com nitidez ajustável em tempo real |
| Idioma do menu | português do Brasil |

Teclas: **F1** abre as opções, **F2** o monitor de desempenho.

## Compilar

```
0-PATCH.bat       aplica os patches ao xex               (~1 s)
1-CODEGEN.bat     xex  →  generated/default/*.cpp        (~11 s)
2-BUILD.bat [n]   cpp  →  Midnight Club L.A RECOMP.exe   (n = tarefas, 4 por omissão)
3-JOGAR.bat       corre o jogo
```

Precisa do **rexglue 0.9.0** e de aplicar `rexglue-sdk.patch` ao SDK. Sem esse
patch o build passa, mas perde o monitor de desempenho, os contadores por fase,
o título de janela próprio e os ajustes de memória.

## Estrutura

```
mclarecomp/
  src/          código do porte: hooks, menu, monitor, render nativo
  config/       configuração de codegen e opções de origem
  tools/        codegen, benchmark, empacotamento, gerador do ícone
  recursos/     ícone e informação de versão do executável
patches/        patches do xex
rexglue-sdk/    o SDK, com as alterações deste porte já aplicadas
game/           dados do jogo + as definições .toml  (não versionado)
```

O `rexglue-sdk/` é o [rexglue](https://github.com/rexglue/rexglue-sdk) do Tom
Clay, sob licença BSD de 3 cláusulas e derivado do [Xenia](https://xenia.jp).
As bibliotecas de terceiros dele são submódulos — daí o `--recursive` ao clonar.

O `game/` fica com os dados extraídos do ISO **e** com o ficheiro de definições
`Midnight Club L.A RECOMP.toml`. A ideia é que essa pasta se baste a si mesma:
leva consigo o jogo e a configuração, e o executável fica sem estado.

## Launcher

O launcher **não está neste repositório** — vai pronto nos
[Releases](../../releases). É uma aplicação que aceita o ISO arrastado,
valida-o, extrai-o para `game/` com progresso e lança o jogo. Quem só quer
jogar não precisa de compilar nada.

### O disco é verificado, não apenas pedido

O launcher recusa-se a trabalhar com um disco que não seja a versão de que este
executável foi traduzido:

- **ao aceitar o ISO** — confere o `default.xex` dentro da imagem antes de
  extrair, para não gastar minutos em 6,5 GB que não vão servir;
- **em cada arranque** — reconfere os bytes do `default.xex` já extraído, e não
  um ficheiro-marcador do género "já verifiquei", que qualquer pessoa editaria;
- **contra extrações a meio** — se a pasta tiver menos de 12 ficheiros ou menos
  de 6 GB, o jogo conta como não instalado.

Sem esses três, o botão de jogar não aparece.

## Desempenho — o que já foi medido

Um quadro típico reparte-se assim:

```
33 ms = 13 CPU de desenho + 2,5 upload + 9 GPU + ~8 lógica do jogo
3266 desenhos por quadro, ~4 µs cada
```

**A GPU não é o gargalo.** O custo está na CPU, por desenho, e espalhado por
várias fases sem nenhum ponto quente. Os picos de frametime durante os
carregamentos são de textura: num quadro de 634 ms, `RequestTextures` sozinho
levou 343 ms.

Quatro hipóteses de otimização rápida foram testadas e **todas falharam**:
saltar estado repetido (acerta 2,8% dos desenhos), estreitar a invalidação de
memória (o upload cai 8×, o FPS cai de 30 para 20), desligar a cache de índices
convertidos, e o modo rápido de readback. Os valores de origem do emulador
estão bem escolhidos.

## Licença

O código deste repositório é do autor do porte. **Não abrange** o jogo, os seus
dados, nem o código traduzido a partir dele — esses continuam a ser da
Rockstar Games. Este projeto não distribui nada disso e exige que cada pessoa
use a sua própria cópia.
