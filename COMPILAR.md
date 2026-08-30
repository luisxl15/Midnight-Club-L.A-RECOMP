# Como compilar

Guia completo, do zero até ao jogo a correr. Se só quer jogar, não precisa
disto — descarregue o launcher em [Releases](../../releases).

---

## 1. O que precisa de ter

### O disco do jogo

Um ISO da **sua** cópia de Midnight Club: Los Angeles para Xbox 360. Este
repositório não traz o jogo e não funciona sem ele.

Tem de ser esta versão exata:

| | |
|---|---|
| `default.xex` | 9 252 864 bytes |
| SHA-1 do 1.º MB | `2ac1e4f500e06f4267c9180a36aa1056e0303f29` |

Com outra versão o código traduzido não bate com os dados e o jogo não arranca.
Para conferir o seu:

```bat
python mclarecomp\tools\extract_xiso.py --list "caminho\do\jogo.iso"
```

Deve dizer **15 ficheiros** e mostrar o `default.xex` com 9 252 864 bytes.

### Programas

| | onde | notas |
|---|---|---|
| **Visual Studio 2022 Build Tools** | [visualstudio.microsoft.com](https://visualstudio.microsoft.com/downloads/) | marque *Desenvolvimento para desktop com C++* |
| **CMake 3.25+** | [cmake.org](https://cmake.org/download/) | |
| **Ninja** | [ninja-build.org](https://ninja-build.org/) | tem de ficar no `PATH` |
| **LLVM/Clang** | [releases.llvm.org](https://releases.llvm.org/) | o SDK compila com clang-cl |
| **Python 3.10+** | [python.org](https://www.python.org/) | para as ferramentas |
| **Git** | [git-scm.com](https://git-scm.com/) | |

Cerca de **40 GB** de disco livre: 6,5 GB para o jogo extraído, o resto para o
código gerado e os objetos de compilação.

---

## 2. Obter o projeto

O SDK (rexglue) vem incluído, mas as bibliotecas de terceiros dele são
submódulos. **Sem `--recursive` a compilação falha** com
`add_subdirectory given source "thirdparty" which is not an existing directory`.

```bat
git clone --recursive https://github.com/luisxl15/Midnight-Club-Los-Angeles-RECOMP.git
cd Midnight-Club-Los-Angeles-RECOMP
```

Se já clonou sem `--recursive`:

```bat
git submodule update --init --recursive
```

---

## 3. Pôr o jogo em `game/`

O código gerado sai do `default.xex`, por isso o jogo tem de estar extraído
antes de qualquer outro passo.

```bat
python mclarecomp\tools\extract_xiso.py "caminho\do\jogo.iso" --extract-all --out game
```

No fim, `game\default.xex` tem de existir. Confira o tamanho: 9 252 864 bytes.

---

## 4. Construir a ferramenta de tradução

Uma vez só. Demora alguns minutos.

```bat
cd rexglue-sdk
build-tool.bat
cd ..
```

Produz `rexglue-sdk\out\win-amd64\Release\rexglue.exe`. Se falhar aqui, quase
sempre é por faltar um dos programas do ponto 1 no `PATH`.

---

## 5. Os quatro passos

Corra por ordem, a partir da raiz do projeto:

```bat
0-PATCH.bat
1-CODEGEN.bat
2-BUILD.bat
3-JOGAR.bat
```

### `0-PATCH.bat` — prepara o xex *(~1 s)*

Aplica ao `default.xex` os patches que o Xenia usa para este jogo. São
correções ao executável do disco, não ao nosso código.

### `1-CODEGEN.bat` — traduz PowerPC para C++ *(~11 s)*

Lê o `default.xex` e escreve `mclarecomp\generated\default\*.cpp`: cerca de
30 400 funções traduzidas. **Esta pasta não está no repositório e não pode
estar** — é o código do jogo noutra forma. Cada pessoa gera o seu.

### `2-BUILD.bat` — compila *(15 a 40 min na primeira vez)*

```bat
2-BUILD.bat 8      REM  8 tarefas em paralelo; 4 por omissao
```

Produz `mclarecomp\out\build\win-amd64\Midnight Club L.A RECOMP.exe`.

A primeira compilação é lenta porque compila o SDK inteiro. As seguintes só
refazem o que mudou.

### `3-JOGAR.bat` — corre

Arranca com `--game_data_root game`. As definições ficam em
`game\Midnight Club L.A RECOMP.toml`.

---

## 6. Enquanto joga

| tecla | |
|---|---|
| **F1** | opções: resolução interna, FSR, limite de FPS, mundo, sombras |
| **F2** | monitor de desempenho: FPS, tempo de GPU, repartição por fase |
| **Enter** | Start · **Espaço** A · **Tab** Back |

---

## Quando corre mal

**`add_subdirectory given source "thirdparty" which is not an existing directory`**
Faltam os submódulos: `git submodule update --init --recursive`.

**`rexglue.exe nao encontrado`**
Falta o ponto 4. Corra `rexglue-sdk\build-tool.bat`.

**`ninja: command not found` ou o cmake não encontra o gerador**
O ninja não está no `PATH`. Ou põe-no lá, ou define `NINJA_BIN` com a pasta
dele antes de correr o `2-BUILD.bat`.

**`'imgui.h' file not found`**
Submódulos incompletos. O mesmo comando do primeiro caso.

**O jogo abre e fecha logo, ou fica em ecrã preto**
Quase sempre é o ISO errado. Confira o hash do ponto 1.

**Falta `msvcp140.dll` ou `vcruntime140.dll`**
Instale o [Visual C++ Redistributable
x64](https://aka.ms/vs/17/release/vc_redist.x64.exe). O pacote dos Releases já
leva essas DLLs; um build local não.

---

## Compilar com FSR

O FSR 2 e 3.1 são opcionais e precisam do FidelityFX SDK. Sem ele o build passa
na mesma, só ficam sem essas opções no menu.

```bat
set FIDELITYFX_DIR=C:\caminho\para\FidelityFX-SDK
2-BUILD.bat
```

---

## Fazer o pacote distribuível

O launcher **não está neste repositório** — vai pronto nos
[Releases](../../releases). Para jogar depois de compilar não precisa de pacote
nenhum: basta o `3-JOGAR.bat`.

O `empacotar.py` monta a pasta que se dá a outra pessoa, mas precisa do código
do launcher em `launcher-electron/`. Se o tiver à parte:

```bat
cd launcher-electron && npm install && cd ..
python mclarecomp\tools\empacotar.py
```
