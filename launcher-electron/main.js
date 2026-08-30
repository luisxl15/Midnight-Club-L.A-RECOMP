// Processo principal do launcher.
//
// A janela usa material do sistema (acrylic no Windows 11, vibrancy no macOS)
// em vez de um fundo pintado. E por isso que o CSS nunca poe um `background`
// opaco no body: se puser, tapa o material e a translucidez desaparece.

'use strict';

const { app, BrowserWindow, ipcMain, dialog, shell, nativeTheme } = require('electron');
const { fork } = require('child_process');
const fs = require('fs');
const path = require('path');

const xiso = require('./xiso.js');

// Onde fica a raiz da instalacao.
//
// Em desenvolvimento a app corre de launcher-electron/, e a raiz e a pasta
// acima. Empacotada, a app vive dentro de resources/app/ e __dirname aponta
// para la dentro -- a raiz passa a ser a pasta do executavel do launcher.
// `process.defaultApp` e verdadeiro so quando o electron recebe um caminho de
// app na linha de comando, ou seja, em desenvolvimento.
const EMPACOTADO = !process.defaultApp;
const RAIZ = EMPACOTADO ? path.dirname(process.execPath) : path.resolve(__dirname, '..');
const PASTA_JOGO = path.join(RAIZ, 'game');

// O executavel pode estar no pacote distribuido ou na arvore de
// desenvolvimento. A ordem importa: o do pacote ganha.
const CANDIDATOS_EXE = [
  path.join(RAIZ, 'bin', 'Midnight Club L.A RECOMP.exe'),
  path.join(RAIZ, 'mclarecomp', 'out', 'build', 'win-amd64', 'Midnight Club L.A RECOMP.exe'),
];

let janela = null;
let extracao = null;

function acharExe() {
  for (const c of CANDIDATOS_EXE) {
    if (fs.existsSync(c)) return c;
  }
  return null;
}

// O jogo so conta como pronto se os bytes do default.xex baterem certo. Nao
// basta o ficheiro existir: o codigo foi traduzido a partir de UMA versao do
// disco, e com outra os dados nao batem com o codigo.
//
// A verificacao e feita sobre o ficheiro real, e nao sobre um marcador de "ja
// verifiquei" -- um marcador e um ficheiro de texto que qualquer pessoa edita.
function jogoVerificado() {
  // Para se poder ver e testar o ecra de primeira utilizacao sem mexer nos
  // 6,5 GB ja extraidos.
  if (process.env.MCLA_SIMULAR_SEM_JOGO === '1') {
    return { ok: false, motivo: 'O jogo ainda não foi extraído.' };
  }
  return xiso.verificarJogoExtraido(PASTA_JOGO);
}

function espacoLivre() {
  try {
    return Number(fs.statfsSync(RAIZ).bavail) * Number(fs.statfsSync(RAIZ).bsize);
  } catch {
    return Number.MAX_SAFE_INTEGER;
  }
}

function estado() {
  const v = jogoVerificado();
  return {
    exe: acharExe(),
    instalado: v.ok,
    motivo: v.motivo || '',
    pastaJogo: PASTA_JOGO,
    escuro: nativeTheme.shouldUseDarkColors,
  };
}

// Em captura a janela nao pode ser transparente: com material do sistema e
// fundo transparente, a capturePage compoe o alfa de forma imprevisivel e
// camadas de opacidade baixa (o grao, o fundo) saem a forca total. Opaca, a
// captura mostra o que se ve de facto.
const modoCaptura = process.argv.includes('--captura');

function criarJanela() {
  janela = new BrowserWindow({
    width: 940,
    height: 640,
    minWidth: 820,
    minHeight: 560,
    show: false,
    // Sem moldura, com os botoes do sistema por cima do conteudo. E o que da
    // o ar de aplicacao nativa em vez de pagina web numa janela.
    titleBarStyle: 'hidden',
    titleBarOverlay: {
      color: '#00000000',
      symbolColor: nativeTheme.shouldUseDarkColors ? '#e8e8ea' : '#3a3a3e',
      height: 40,
    },
    // Material do sistema. `mica` e mais sobrio; `acrylic` desfoca mais e e o
    // que se parece com o material do macOS.
    backgroundMaterial: modoCaptura ? 'none' : 'acrylic',
    vibrancy: modoCaptura ? undefined : 'sidebar', // macOS
    visualEffectState: 'active',
    backgroundColor: modoCaptura
      ? nativeTheme.shouldUseDarkColors
        ? '#26262b'
        : '#ececed'
      : '#00000000',
    roundedCorners: true,
    // O icone da janela e da barra de tarefas. Empacotado, o Windows tambem o
    // tira do executavel; em desenvolvimento o executavel e o do Electron, e
    // sem isto a janela apareceria com o icone dele.
    icon: path.join(__dirname, 'renderer', 'icone.ico'),
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: false,
    },
  });

  janela.loadFile(path.join(__dirname, 'renderer', 'index.html'));
  janela.once('ready-to-show', () => janela.show());

  // `--captura <ficheiro.png>` desenha, grava e sai. Serve para se poder VER o
  // resultado em vez de o supor, sem depender de apanhar a janela certa numa
  // captura de ecra.
  if (process.argv.includes('--diagnostico')) {
    // Empacotado, __dirname aponta para dentro de resources/app. Se a raiz for
    // resolvida mal, o launcher nao acha o jogo nem a pasta game -- e isso so
    // se ve depois de empacotar.
    console.log('DIAG-CAMINHOS ' + JSON.stringify({
      empacotado: EMPACOTADO,
      raiz: RAIZ,
      pastaJogo: PASTA_JOGO,
      exeEncontrado: acharExe(),
      verificacao: jogoVerificado(),
    }, null, 2));
  }

  if (process.argv.includes('--diagnostico')) {
    janela.webContents.once('did-finish-load', async () => {
      const r = await janela.webContents.executeJavaScript(`(() => {
        const cs = getComputedStyle(document.documentElement);
        const f = document.querySelector('.fundo');
        const depois = getComputedStyle(document.body, '::after');
        return {
          grao: cs.getPropertyValue('--grao'),
          fundoOpacidade: f ? getComputedStyle(f).opacity : 'sem .fundo',
          graoOpacidade: depois.opacity,
          folhas: document.styleSheets.length,
          regras: [...document.styleSheets].map(s => { try { return s.cssRules.length; } catch { return 'bloqueada'; } }),
        };
      })()`);
      console.log('DIAG ' + JSON.stringify(r));
      app.exit(0);
    });
  }

  const iCaptura = process.argv.indexOf('--captura');
  if (iCaptura !== -1 && process.argv[iCaptura + 1]) {
    janela.webContents.once('did-finish-load', () => {
      // Meio segundo para as animacoes de entrada assentarem.
      setTimeout(async () => {
        // A capturePage so apanha o conteudo web -- o material do sistema fica
        // de fora e o fundo sai transparente. Sem um fundo aqui, num tema
        // escuro o texto quase branco fica invisivel e a captura parece uma
        // pagina vazia. Este tom aproxima o que o material da por tras.
        await janela.webContents.insertCSS(
          '* { animation: none !important; transition: none !important; }'
        );
        const imagem = await janela.webContents.capturePage();
        fs.writeFileSync(process.argv[iCaptura + 1], imagem.toPNG());
        app.exit(0);
      }, 600);
    });
  }

  // Links externos abrem no browser, nunca dentro da janela.
  janela.webContents.setWindowOpenHandler(({ url }) => {
    shell.openExternal(url);
    return { action: 'deny' };
  });
}

app.whenReady().then(() => {
  criarJanela();
  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0) criarJanela();
  });
});

app.on('window-all-closed', () => {
  if (extracao) extracao.kill();
  if (process.platform !== 'darwin') app.quit();
});

nativeTheme.on('updated', () => {
  if (!janela) return;
  janela.setTitleBarOverlay({
    color: '#00000000',
    symbolColor: nativeTheme.shouldUseDarkColors ? '#e8e8ea' : '#3a3a3e',
    height: 40,
  });
  janela.webContents.send('tema', nativeTheme.shouldUseDarkColors);
});

// ------------------------------------------------------------------- IPC

ipcMain.handle('estado', () => estado());

ipcMain.handle('escolher-iso', async () => {
  const r = await dialog.showOpenDialog(janela, {
    title: 'Escolha o ISO do jogo',
    filters: [{ name: 'Imagem de disco', extensions: ['iso'] }],
    properties: ['openFile'],
  });
  return r.canceled ? null : r.filePaths[0];
});

ipcMain.handle('inspecionar', (_e, caminho) => xiso.inspecionar(caminho));

ipcMain.handle('espaco', (_e, precisa) => {
  const livre = espacoLivre();
  return { livre, chega: livre >= precisa * 1.05 };
});

ipcMain.handle('extrair', (_e, caminho) => {
  if (extracao) return { ok: false, erro: 'Já há uma extração a decorrer.' };

  // O gate. Ver jogoVerificado(): esta e a versao do disco de que este
  // executavel foi traduzido, e nenhuma outra serve. Recusa-se aqui, antes de
  // gastar minutos a extrair 6,5 GB que nao vao servir.
  const info = xiso.inspecionar(caminho);
  if (!info.valido) {
    return Promise.resolve({ ok: false, erro: info.erro });
  }
  if (!info.mesmaVersao) {
    return Promise.resolve({
      ok: false,
      erro: [
        'Este ISO não é a versão de que o jogo foi recompilado, por isso não vai funcionar.',
        `Esperado: default.xex com ${xiso.XEX_TAMANHO} bytes, SHA-1 ${xiso.XEX_HASH.slice(0, 16)}…`,
        `Neste ISO: ${info.tamanhoXex} bytes, SHA-1 ${info.hashXex.slice(0, 16)}…`,
      ].join('\n'),
    });
  }
  return new Promise((resolve) => {
    // Num processo separado: a extracao de 6,5 GB e sincrona e bloquearia a
    // interface se corresse aqui.
    extracao = fork(path.join(__dirname, 'extrator.js'), [caminho, PASTA_JOGO], {
      stdio: ['ignore', 'pipe', 'pipe', 'ipc'],
    });
    extracao.on('message', (m) => {
      if (m.tipo === 'progresso') {
        if (janela && !janela.isDestroyed()) janela.webContents.send('progresso', m);
      } else if (m.tipo === 'fim') {
        extracao = null;
        resolve(m);
      }
    });
    extracao.on('error', (e) => {
      extracao = null;
      resolve({ ok: false, erro: e.message });
    });
    extracao.on('exit', (codigo) => {
      if (extracao) {
        extracao = null;
        resolve({ ok: false, erro: `A extração terminou inesperadamente (código ${codigo}).` });
      }
    });
  });
});

ipcMain.handle('cancelar', () => {
  if (extracao) {
    extracao.kill();
    extracao = null;
    return true;
  }
  return false;
});

ipcMain.handle('jogar', () => {
  // Confere outra vez a cada arranque, e nao so quando se extrai: entre uma
  // coisa e outra a pasta pode ter sido trocada.
  const v = jogoVerificado();
  if (!v.ok) {
    return { ok: false, erro: v.motivo };
  }
  const exe = acharExe();
  if (!exe) return { ok: false, erro: 'Não encontrei o Midnight Club L.A RECOMP.exe.' };
  const { spawn } = require('child_process');
  const p = spawn(exe, ['--game_data_root', PASTA_JOGO], {
    cwd: path.dirname(exe),
    detached: true,
    stdio: 'ignore',
  });
  p.unref();
  return { ok: true };
});

ipcMain.handle('abrir-pasta', () => shell.openPath(PASTA_JOGO));
