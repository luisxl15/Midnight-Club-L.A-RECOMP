// Ponte entre a interface e o processo principal.
//
// A interface nao tem acesso ao Node: so pode chamar o que esta aqui. E por
// isso que `contextIsolation` fica ligado e `nodeIntegration` desligado -- a
// pagina nunca toca no sistema de ficheiros diretamente.

'use strict';

const { contextBridge, ipcRenderer, webUtils } = require('electron');

contextBridge.exposeInMainWorld('mcla', {
  estado: () => ipcRenderer.invoke('estado'),
  escolherIso: () => ipcRenderer.invoke('escolher-iso'),
  inspecionar: (caminho) => ipcRenderer.invoke('inspecionar', caminho),
  espaco: (precisa) => ipcRenderer.invoke('espaco', precisa),
  extrair: (caminho) => ipcRenderer.invoke('extrair', caminho),
  cancelar: () => ipcRenderer.invoke('cancelar'),
  jogar: () => ipcRenderer.invoke('jogar'),
  abrirPasta: () => ipcRenderer.invoke('abrir-pasta'),

  // O caminho de um ficheiro largado na janela. A partir do Electron 32 o
  // `File.path` deixou de existir e passa por aqui.
  caminhoDoFicheiro: (ficheiro) => {
    try {
      return webUtils.getPathForFile(ficheiro);
    } catch {
      return null;
    }
  },

  aoProgresso: (fn) => ipcRenderer.on('progresso', (_e, m) => fn(m)),
  aoTema: (fn) => ipcRenderer.on('tema', (_e, escuro) => fn(escuro)),
});
