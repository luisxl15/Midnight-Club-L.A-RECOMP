# Launcher — Midnight Club: Los Angeles Recomp

Aplicação Electron. Substitui o launcher em PowerShell (`../launcher/`), que
continua a funcionar.

## Correr

```
RODAR.bat
```

ou `npm start`. Precisa de `npm install` uma vez.

## O que faz

1. Vê se o jogo já está extraído em `../game`.
2. Se não estiver, aceita um ISO — arrastado para a janela ou pelo botão.
3. Valida o ISO: lê o sistema de ficheiros XDVDFS, confirma que há
   `default.xex` e compara-o com a versão de que o jogo foi recompilado
   (9.252.864 bytes, SHA-1 `2ac1e4f5…`). Versão diferente **avisa mas deixa
   seguir**.
4. Verifica o espaço livre antes de começar.
5. Extrai com progresso, num processo à parte.
6. Lança `mcla.exe --game_data_root ..\game`.

## Ficheiros

| ficheiro | papel |
|---|---|
| `xiso.js` | leitura e extração de XDVDFS. Sem nada de Electron — testa-se com `node` sozinho |
| `main.js` | janela, material do sistema, IPC |
| `preload.js` | a ponte; a interface não tem acesso ao Node |
| `extrator.js` | processo separado para a extração |
| `renderer/` | a interface |

## Verificar sem clicar

```
electron . --captura saida.png          desenha, grava e sai
electron . --diagnostico                 escreve opacidades e folhas de estilo
MCLA_SIMULAR_SEM_JOGO=1                  mostra o ecrã de primeira utilização
```

O modo de captura existe porque apanhar a janela certa numa captura de ecrã não
é fiável — e porque foi assim que se apanharam dois defeitos reais: estilos
`style=` inline recusados pela CSP, e a animação de entrada com `both`, que
deixava o conteúdo invisível enquanto a janela não aparecia.

## Notas de desenho

O `body` **nunca** leva fundo opaco: o material vem do sistema (acrylic no
Windows 11, vibrancy no macOS). Pintar por cima mata a translucidez.

O grão por cima de tudo é o que separa "vidro" de "plástico". Está a 2,8% em
tema claro e 5% em escuro — se der para o ver, está forte demais.
