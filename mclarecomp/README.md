# Midnight Club: Los Angeles — recomp

Recompilação estática do jogo de Xbox 360 para PC (Windows/x64), com o
**rexglue 0.9.0**. Não é emulação: o código PowerPC do `default.xex` é
traduzido para C++ e compilado nativamente; o SDK trata do kernel do 360,
do sistema de ficheiros, do áudio e da GPU (Xenos → D3D12).

## Estado

| Fase | Situação |
|---|---|
| Extração do ISO | feita — `../extracted/default.xex` e `../game` (6,2 GB) |
| Codegen | limpo — 30.407 funções (98,73% -> ~100% do código coberto) |
| Build | `out/build/win-amd64/mcla.exe`, 44 MB |
| Arranque | ecrã-título, menus, cutscenes |
| In-game | **free roam em Los Angeles, 85-104 FPS** (GTX 1650, 1280x720) |
| Input | teclado pelo driver mnk do SDK (Enter = Start, Space = A) |

Provas: `shot2.png` (título), `shot6.png` (vehicle select), `shot7.png`
(cutscene), `shot8.png` (free roam com HUD).

## Os quatro passos

```
0-PATCH.bat       aplica os patches do Xenia ao xex   (~1 s)
1-CODEGEN.bat     xex  -> generated/default/*.cpp     (~11 s)
2-BUILD.bat [n]   cpp  -> out/build/win-amd64/mcla.exe  (n = jobs, 4 por omissao)
3-JOGAR.bat       corre com --game_data_root ..\game
```

## Correcoes aplicadas

| Bug | Correcao | Onde |
|---|---|---|
| Jogo acelera acima de 30 FPS (logica presa ao framerate) | 3 hooks midasm no temporizador do motor | `config/mcla_hooks.toml` + `src/mcla_hooks.cpp` |
| Intervalo de presentacao preso a 30 Hz | patch de 1 byte ao xex | `../patches/mcla_local.patch.toml` |
| Colapso de FPS ao fim de 7-30 min (tempestade de vblank por underflow no SDK) | `clock_no_scaling = true` | `config/mcla.toml` |
| Tempos de frame presos a grelha de 15,6 ms | `timeBeginPeriod(1)` + `vsync = false` | `src/mcla_app.h` |
| Chamada indireta a funcao nao mapeada matava o processo | rede de stubs: no-op registado em vez de `[FATAL]` | `src/mcla_app.h` |
| `t:\...` (disco de dev) dava "device not found" | symlink para a particao do disco | `src/mcla_app.h` |
| Vinis/pinturas corrompidas | `readback_resolve = "fast"` | `config/mcla.toml` |
| Conteudo da Complete Edition tratado como nao comprado | `license_mask = 1` | `config/mcla.toml` |
| **Rebordos verdes/vermelhos nos reflexos dos carros** (CONFIRMADO em jogo) | fatores de blend aplicados antes de MIN/MAX | `../patches/sdk/rexglue-mcla.patch` |
| **Folhagem e sombras pontilhadas** | cvar novo `alpha_to_mask = false` | `../patches/sdk/rexglue-mcla.patch` + `config/mcla.toml` |

Os dois de config vieram das *optimized settings* do xenia-manager
(`settings/545407F8.toml`); a correcao do delta time e as tres seguintes vieram
da analise do [LARecomp](https://github.com/mzzvxm/larecomp)
(`documentation/TECHNICAL_NOTES.md`).

### O patch ao SDK

`patches/sdk/rexglue-mcla.patch` altera **seis ficheiros do SDK
partilhado** em `..\..\PES 2017 RECOMP\rexglue-sdk-090`, que tambem serve o
Guitar Hero III e o PES 2017. E uma correcao de exatidao (o comportamento
anterior estava errado para qualquer jogo), mas reverte-se com:

```
cd "C:\Users\Luis\Desktop\PES 2017 RECOMP\rexglue-sdk-090"
git apply -R "..\..\Midnight Club LA RECOMP\patches\sdk
exglue-mcla.patch"
```

O que faz: o D3D12 **ignora** os fatores de blend nas operacoes MIN e MAX; o
Xenos aplica-os antes da operacao. O jogo pede
`MAX(cor x alfa_da_fonte, destino)` e recebia `MAX(cor, destino)`, por isso todo
o realce tenue saia com intensidade cheia -- os rebordos coloridos na carrocaria.
Quando o fator do destino e ONE da para emular: multiplica-se a saida do proprio
pixel shader pelo alfa antes de a entregar ao blender. Portado do xenia-edge
(commits `78f53264` e `3cf3a852`), restringido ao caso `kSrcAlpha` no RT0 -- foi
a essa restricao que o upstream chegou depois de a versao larga ter causado
regressoes noutros jogos.

Diagnostico que o confirmou, ainda no ecra-titulo:
`rt0 op=3 src=4 dst=1` = MAX, kSrcAlpha, kOne.
Verificado em jogo a 2026-08-23: os rebordos desapareceram. Sessao de 10 min
sem um unico FATAL, stub ou erro no log.

## Desempenho: o que se mediu

`tools/bench.py` arranca o jogo, carrega o save de referencia (o mesmo sitio, a
mesma hora, carro parado), deixa assentar e conta as linhas que o cvar
`log_fps` escreve. Duas armadilhas que ja deram leituras absurdas e estao
resolvidas no script:

- **Nao medir na sequencia de atract.** Ela nao esta sincronizada com o
  relogio: ao fim de N segundos cada corrida esta noutra camara, e a mediana
  passa a dizer qual foi a camara, nao qual foi o desempenho.
- **Repor o save antes de cada corrida.** O jogo faz autosave; sem repor, cada
  arranque comeca noutro sitio e a outra hora. Foi assim que "menos trabalho"
  chegou a dar "menos FPS".

**Ruido do banco: +-4 FPS** (tres corridas da mesma build deram 32,5 / 29,2 /
33,2). So conta o que estiver bem acima disto.

| mudanca | resultado |
|---|---|
| `readback_resolve` de "fast" para "none" | **24 -> 52 FPS** de mediana no atract; A/B direto em jogo, mesmo sitio e mesmo carro: **41 -> 107 FPS**. O pior frame caiu de 158 ms para 31 ms |
| MSAA do jogo desligado | 38,9 contra 34,1 (+14%), no limite do ruido |
| sombras da folhagem desligadas | dentro do ruido |
| hook do ciclo de dcbf/dcbst | dentro do ruido com o carro parado (a funcao dispara a conduzir, com streaming) |
| `readback_memexport=false` | dentro do ruido |
| `gamma_render_target_as_unorm16=false` | dentro do ruido |

O `readback_resolve` estava ligado por causa de uma recomendacao do
xenia-manager para os vinis dos carros -- que nunca chegou a ser verificada
neste build. Verificada agora: a pintura fica visualmente igual com e sem ele.


### O contador do SDK nao mede o que parece

O contador que aparece no canto (FPS/GPU/CPU) conta **apresentacoes**, nao
frames de simulacao. Com `vsync = false` e sem limitador, o presenter gira mais
depressa do que o jogo simula: medido no mesmo instante, o contador do SDK
mostrava tres digitos enquanto o contador do `log_fps` -- que espeta no hook do
temporizador do jogo, ou seja conta frames de simulacao -- lia 34.

Para comparar afinacoes usa sempre o `log_fps` / `tools/bench.py`. O numero do
canto serve para ver se a GPU esta saturada, nao para medir ganhos.

### Comparacao com o Xenia Canary (instalado em Downloads)

O Xenia corre este jogo no MESMO backend e caminho de render target
(`Direct3D 12 - RTV/DSV`, ve o titulo da janela dele): a emulacao de GPU e a
mesma linhagem. As diferencas estavam na configuracao:

| | Xenia | nos (antes) |
|---|---|---|
| `readback_resolve` | `none` | `fast` |
| `readback_memexport` | `false` | `true` |
| `clear_memory_page_state` | `false` | `true` (deixar assim: a false a LARecomp viu o minimapa a piscar) |
| `vsync` | `true` | `false` |

Os dois primeiros ja estao alinhados. O `vsync` fica a escolha do jogador no
menu: sem ele e sem limitador, com a GPU a 98%, o ritmo e irregular por
construcao -- e a queixa de "menos estavel" que o Xenia nao tem.

## Opcoes graficas e de mundo

Todas no menu F1, todas como hooks a meio de funcao (nao patches ao xex), por
isso mudam sem reconstruir:

| opcao | onde | o que faz |
|---|---|---|
| Desfoque de movimento | 0x8260D0B8 e 0x8260D0D4 | poe r3 a 0 e salta a chamada que o calcula |
| MSAA do jogo | 0x822E4B80 | forca 1 amostra em vez das 2 que o jogo pede |
| Sombras da folhagem | 0x8230C87C | torna incondicional o ramo que as salta |
| Transito / peoes / carros estacionados | 0x826F5CA0 | reescreve os campos das 31 zonas ambiente, em % dos valores de fabrica |

A densidade guarda os valores ORIGINAIS de cada zona no construtor e aplica
sempre a percentagem sobre esses -- se multiplicasse o valor atual, mexer no
slider duas vezes compunha o efeito. A reaplicacao e feita no hook de frame,
por isso os sliders valem na hora.

## Onde esta o custo: os resolves de EDRAM

Medido com o contador em `src/graphics/util/draw.cpp` (patch do SDK), no atract
e em jogo:

    ~2.440 resolves/segundo, ~410 Mpixel/segundo
      <=64x64      477/s
      <=256x256   1065/s
      <=640x360    212/s
      <=1280x720   689/s   <- a largura de banda esta aqui
      maiores        0/s

Aos ~35 FPS medidos, sao **~70 resolves por frame**: o equivalente a copiar o
ecra inteiro cerca de nove vezes por frame, so em emulacao, antes de o jogo
sombrear seja o que for.

Na consola isto e barato -- a EDRAM e memoria dedicada e o resolve e uma
operacao de hardware. Emulado, cada um vira uma copia de render target pela
pipeline do D3D12. Com a GPU a 97-98% e o CPU a 25%, e este o custo estrutural.

Convem ter isto presente ao decidir o que fazer a seguir: nao sao os shaders
(ja sao traduzidos para DXBC e correm nativos) nem o codigo recompilado.

## Os predios distantes a piscar

Os predios ao longe sao IMPOSTORES: desenhados para textura e mostrados como
paineis, trocados por geometria real quando te aproximas. Com
`readback_resolve = "none"` o painel fica velho e eles piscam -- e param assim
que chegas perto. Foi um erro meu: pus "none" pelos FPS e so verifiquei a
pintura do carro, que estava bem.

Medido na MESMA cena (save carregado, carro parado), diferenca entre frames
consecutivos na faixa do horizonte, mediana de 9 pares:

    none   34,07   <- pisca
    fast    0,10
    full    0,08   <- e o que esta por omissao

E na cena fixa, FPS: fast 37,8, full 44,0. O "full" e contraintuitivo (a
descricao do SDK diz "exato mas trava o GPU") mas ganha nas duas coisas: o
"fast" copia TODOS os frames, o "full" so le quando o jogo pede.

**Terceira vez que a mesma armadilha morde: nunca medir no atract.** A primeira
versao deste teste dava numeros contraditorios porque cada corrida apanhava
outra camara -- se apontasse ao mar nao havia impostores nenhuns e a diferenca
dava zero. O `flicker2.ps1` carrega o save antes de medir, como o bench.py.

## As opcoes de programador do proprio jogo (540 delas)

O MCLA traz um sistema de opcoes de debug com nome. `tools/dev_options.py`
extrai-as do XEX: cada uma tem um stub de registo com sempre a mesma forma
(carrega o nome em r5, o no em r3, o valor por omissao em r4 e salta para o
registador em 0x821C06C8), e o VALOR vive em `no+4`, num endereco fixo.

    python tools/dev_options.py ../extracted/default.xex --filtro shadow

Como o endereco e fixo, nao e preciso hook nenhum: escreve-se la quando o cvar
muda (`AplicarOpcoesJogo`, no hook de frame).

**Estas sao alavancas do MOTOR, nao da emulacao** -- cortam trabalho antes de
ele chegar a GPU, que e o que interessa quando o custo esta nos resolves.

Medido no mesmo sitio (base: 31,1 FPS):

| opcao do jogo | FPS |
|---|---|
| `notreeshadows` | 33,3  (+7%) |
| `fastVehShadows` | 35,8  (+15%) |
| `noshadows` (todas fora) | 43,2  (+39%) |
| **as tres: sem arvores + rapidas + sem corrida** | **44,6  (+43%)** |

A combinacao e melhor do que desligar tudo E mantem as sombras dos edificios --
nas capturas da mesma camara a diferenca visual e dificil de ver.

Detalhe util: os resolves por frame quase nao mudam (50,6 -> 51,0). O ganho nao
vem de menos resolves, vem de menos geometria e sombreamento dentro das
passagens de sombra.

Ha aqui muito por explorar: `notrees`, `noparticles`, `nolod`, `LoadAllCityPages`,
`UnlimitedNitrous`, e mais 535.

## Render nativo: esqueleto e plano

`src/mcla_native_gfx.{h,cpp}`, ligado pelo cvar `native_gfx` (desligado por
omissao, e sem efeito nenhum enquanto estiver assim). O plano por etapas esta no
cabecalho do .h; a metrica de sucesso e **resolves por frame**, nao FPS.

Nao se copia o renderer do Skate 3 (github.com/mchughalex/skate3recomp): aquilo
sao 1,7 MB de C++ ligados as estruturas do motor daquele jogo. Aproveita-se a
arquitetura, nao o codigo.

## Limitador de FPS

`fps_limit` (0 = sem limite, 30, 60, 120), no menu. O SDK nao traz limitador, e
sem um -- e sem vsync -- o ritmo e irregular por construcao quando a GPU esta
saturada; era isso que se sentia como falta de estabilidade.

O travao esta no hook do temporizador do jogo, ou seja limita frames de
SIMULACAO, nao apresentacoes. Dorme quase tudo e gira nos ultimos 1,5 ms, porque
o Sleep do Windows acorda tarde com frequencia. Medido: a 30, le 30,0 FPS
certos, com o pior frame em 34,0 ms.

## A linha de comandos passou a ganhar ao ficheiro

O SDK faz `cvar::Init(argc, argv)` e **so depois** `LoadConfig`, por isso o
ficheiro sobrepunha-se a `--flag=valor` e era impossivel testar uma afinacao sem
editar o toml -- durante um bom bocado as medicoes deste projeto foram feitas
com valores que nao eram os pedidos. O `MclaApp::OnPreSetup` reaplica a linha de
comandos, que corre depois do LoadConfig.

## Estado das opcoes de mundo

O desfoque de profundidade funciona: medida de nitidez no horizonte, 8,85 com
ele ligado contra 14,0-14,4 desligado (nove capturas, muito consistentes).

A densidade de transito/peoes **ainda nao**. O canal esta todo verificado: o
hook do construtor apanha as 31 zonas, os campos sao os documentados
(spawn 180, unspawn 400, cull 700, peoes 15, estacionados 0,25), a escrita entra
e fica (relido 36,0 depois de pedir 20%). O jogo e que nao relê esses campos
depois da construcao -- falta descobrir onde o spawner os consome.

## Por confirmar / em aberto

- O teste de resistencia ao colapso de FPS (30+ min) ainda nao foi feito aqui.

## Menu de definicoes (F1)

No formato do menu do Guitar Hero III (o `simple_settings_overlay` do ramo
0.8.1 do SDK): barra de categorias a esquerda, lista ao centro com setas
< valor >, painel de descricao a direita e legenda de teclas em baixo.

O 0.8.1 nao se porta tal e qual para o 0.9.0 -- depende de fontes proprias do
drawer, de cvars de tema e do rectangulo de imagem do presenter, e nada disso
existe aqui. O que se manteve foi o desenho e a navegacao; o codigo e nosso
(src/mcla_settings.cpp, ~600 linhas de ImDrawList) e o SDK fica intacto.

Navega-se com teclado (setas, Enter, Esc, Q/E, R), rato e COMANDO (D-pad,
stick, A, B, LB/RB, Y). O comando le-se pelo InputSystem do SDK: a interface
IInputSystem so expoe Setup/Shutdown, mas o objeto e sempre um
rex::input::InputSystem (rex_app.cpp: input_factory = CreateDefaultInputSystem),
por isso o cast e seguro.

Detalhes que custaram tempo e vale a pena nao redescobrir:

- O ImGuiDialog do SDK APAGA-SE A SI PROPRIO (Draw() faz `delete this` quando
  Close() foi chamado). O dono nao pode ser um unique_ptr -- passa-se o
  endereco do ponteiro do dono, e o destrutor po-lo a nullptr.
- O driver de teclado/rato captura o cursor e, ao largar, repoe o estado que
  encontrou -- que ja era escondido. Nao basta desligar o mnk_mode: o menu pede
  a janela SetCursorVisibility(kVisible), via callback para a app, porque o
  ImGuiDrawer nao expoe a janela.
- NAO ligar tambem o io.MouseDrawCursor: da DOIS cursores, e o do ImGui pisca,
  porque o drawer poe io.MousePos em -FLT_MAX quando o rato esta parado e
  nesses frames o cursor de software nao e desenhado.
- A fonte do SDK e uma bitmap de 10 px (ProggyTiny). Carrega-se a Segoe UI
  assada a 44 px no OnConfigureFonts e desenha-se em varios tamanhos com
  AddText. Fica depois da do SDK no atlas, por isso nao mexe nos outros
  overlays.
- O intervalo de glifos e 0x20-0xFF: os acentos do portugues entram, o
  travessao (U+2014) nao -- sai um '?'. Usar '--'.
- O F4 do SDK continua la: e o navegador cru de todos os cvars, util para
  depurar.

### O ecra preto do botao Guardar

O primeiro Guardar deixou o jogo a arrancar em preto. Nao era o menu: e um BUG
DO SDK. O SerializeToTOML (src/core/cvar.cpp) poe as strings entre aspas sem
escapar nada, e um caminho do Windows sai com barras simples. Em TOML, \U e \D
sao escapes invalidos: o parser morre nessa linha e TUDO O QUE VEM DEPOIS fica
por aplicar -- incluindo o gpu_plugin, que vinha a seguir. Sem plugin de GPU o
jogo corre sem imagem ("Runtime initialized without graphics system") e o log
so diz "gpu_plugin not set", sem uma linha a dizer que o config falhou.

Corrigido no patch do SDK com um EscapeTomlBasicString. Vale para os outros
recomps: qualquer um que grave um config com um caminho tinha o mesmo problema.

Nota: o SaveConfig reescreve o ficheiro SO com as opcoes mudadas, por isso os
comentarios desaparecem do ficheiro do jogador. A semente comentada continua em
config/mcla.toml.

## O pontilhado da folhagem: o que se apurou

O padrao vem do **alpha-to-mask** do Xenos, nao dos shaders do jogo. Provado por
medicao: forcando `alpha_to_mask = 0` no command processor, o pontilhado
desaparece por completo (palmeiras solidas e limpas).

O que se mediu pelo caminho, para nao repetir:

| medicao | resultado |
|---|---|
| MSAA da passagem que liga o alpha-to-mask | `msaa_samples=1` = **2x** (nao 1x) |
| offsets do dither (RB_COLORCONTROL >> 24) | `0x87` |
| o que o resolve pede e usa | `sample_select=4` (**k01 = media das 2 amostras**), 2335 vezes/sessao |
| resolve a 4x | `sample_select=6` (k0123, media das 4) |
| suporte nativo a 2x MSAA na GTX 1650 | sim (sem o aviso de emulacao) |

Ou seja: o jogo pede 2 amostras, o resolve pede a media das duas, e o SDK
honra as duas coisas. A cadeia esta correta na API -- e mesmo assim o
resultado sai binario. Falta explicar porque, e o codigo que faltaria ver (os
shaders de resolve) so existe compilado no SDK, sem fonte.

Nem o xenia-edge nem o Xenia canary tem trabalho nesta area (procurado em
commits e issues), e o LARecomp tambem o deixou em aberto. Por isso a solucao
aqui e uma **escolha, nao uma correcao**: o cvar `alpha_to_mask`.

- `false` (o que esta no config): folhagem e sombras opacas, sem furos. Arestas
  das folhas mais duras.
- `true`: reproduz o comportamento do Xenos, com o padrao a vista.
