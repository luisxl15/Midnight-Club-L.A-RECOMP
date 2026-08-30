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

const RAIZ = path.resolve(__dirname, '..');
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

// O jogo esta pronto se a pasta tiver o default.xex extraido.
function jogoInstalado() {
  // Para se poder ver e testar o ecra de primeira utilizacao sem mexer nos
  // 6,5 GB ja extraidos.
  if (process.env.MCLA_SIMULAR_SEM_JOGO === '1') return false;
  try {
    return fs.readdirSync(PASTA_JOGO).some((n) => n.toLowerCase() === 'default.xex');
  } catch {
    return false;
  }
}

function espacoLivre() {
  try {
    return Number(fs.statfsSync(RAIZ).bavail) * Number(fs.statfsSync(RAIZ).bsize);
  } catch {
    return Number.MAX_SAFE_INTEGER;
  }
}

function estado() {
  return {
    exe: acharExe(),
    instalado: jogoInstalado(),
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
