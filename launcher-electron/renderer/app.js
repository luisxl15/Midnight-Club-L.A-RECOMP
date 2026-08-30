// A interface. Sem acesso ao Node: tudo passa pela ponte em `window.mcla`.

'use strict';

const $ = (id) => document.getElementById(id);

const el = {
  painelPronto: $('painelPronto'),
  painelIso: $('painelIso'),
  painelProgresso: $('painelProgresso'),
  painelAviso: $('painelAviso'),
  textoAviso: $('textoAviso'),
  valorJogo: $('valorJogo'),
  valorExe: $('valorExe'),
  pontoExe: $('pontoExe'),
  zonaLargar: $('zonaLargar'),
  btEscolher: $('btEscolher'),
  btJogar: $('btJogar'),
  btPasta: $('btPasta'),
  btCancelar: $('btCancelar'),
  enche: $('enche'),
  percentagem: $('percentagem'),
  ficheiroAtual: $('ficheiroAtual'),
  tamanhos: $('tamanhos'),
  tituloProgresso: $('tituloProgresso'),
  nota: $('nota'),
};

function mostrar(node, sim) {
  node.classList.toggle('escondido', !sim);
}

function bytes(n) {
  if (!n && n !== 0) return '—';
  const u = ['B', 'KB', 'MB', 'GB', 'TB'];
  let i = 0;
  let v = n;
  while (v >= 1024 && i < u.length - 1) {
    v /= 1024;
    i++;
  }
  return `${v.toFixed(v >= 100 || i === 0 ? 0 : 1)} ${u[i]}`;
}

let aExtrair = false;

async function atualizar() {
  const e = await window.mcla.estado();

  mostrar(el.painelPronto, e.instalado && !aExtrair);
  mostrar(el.painelIso, !e.instalado && !aExtrair);
  mostrar(el.painelProgresso, aExtrair);
  mostrar(el.btJogar, e.instalado && !aExtrair && !!e.exe);
  mostrar(el.btPasta, e.instalado && !aExtrair);
  mostrar(el.btEscolher, !e.instalado && !aExtrair);
  mostrar(el.btCancelar, aExtrair);

  if (e.instalado) {
    el.valorExe.textContent = e.exe ? 'encontrado' : 'em falta';
    el.pontoExe.className = `ponto ${e.exe ? 'ok' : 'mau'}`;
  }

  // Quando o jogo nao passa na verificacao, o motivo e o que interessa dizer.
  if (!e.instalado && e.motivo && e.motivo !== 'O jogo ainda não foi extraído.') {
    el.textoAviso.textContent = e.motivo;
    mostrar(el.painelAviso, true);
  }

  el.nota.textContent = e.exe
    ? ''
    : 'Não encontrei o executável do jogo ao lado do launcher.';
}

async function tratarIso(caminho) {
  if (!caminho || aExtrair) return;

  el.tituloProgresso.textContent = 'A verificar o ISO…';
  aExtrair = true;
  mostrar(el.painelAviso, false);
  await atualizar();

  const info = await window.mcla.inspecionar(caminho);
  if (!info.valido) {
    aExtrair = false;
    await atualizar();
    el.textoAviso.textContent = info.erro;
    mostrar(el.painelAviso, true);
    return;
  }

  if (!info.mesmaVersao) {
    // Recusa, e nao apenas avisa: o codigo foi traduzido a partir de UMA versao
    // do disco. Com outra os dados nao batem com o codigo e o jogo nao arranca,
    // por isso nao ha nada a ganhar em extrair 6,5 GB primeiro.
    aExtrair = false;
    await atualizar();
    el.textoAviso.textContent =
      'Este ISO não é a versão de que o jogo foi recompilado, por isso não vai ' +
      'funcionar. Precisa do disco na mesma versão.';
    mostrar(el.painelAviso, true);
    return;
  }

  const esp = await window.mcla.espaco(info.bytesTotais);
  if (!esp.chega) {
    aExtrair = false;
    await atualizar();
    el.textoAviso.textContent = `Não há espaço: precisa de ${bytes(info.bytesTotais)} e só há ${bytes(esp.livre)} livres.`;
    mostrar(el.painelAviso, true);
    return;
  }

  el.tituloProgresso.textContent = `A extrair ${info.ficheiros} ficheiros…`;
  const r = await window.mcla.extrair(caminho);
  aExtrair = false;
  await atualizar();

  if (!r.ok) {
    el.textoAviso.textContent =
      r.erro === 'cancelado' ? 'Extração cancelada.' : `A extração falhou: ${r.erro}`;
    mostrar(el.painelAviso, true);
  }
}

// --- eventos ---------------------------------------------------------------

el.btEscolher.addEventListener('click', async () => {
  const c = await window.mcla.escolherIso();
  if (c) tratarIso(c);
});

el.btJogar.addEventListener('click', async () => {
  const r = await window.mcla.jogar();
  if (!r.ok) {
    el.textoAviso.textContent = r.erro;
    mostrar(el.painelAviso, true);
  }
});

el.btPasta.addEventListener('click', () => window.mcla.abrirPasta());

el.btCancelar.addEventListener('click', async () => {
  await window.mcla.cancelar();
  aExtrair = false;
  await atualizar();
});

// Largar o ISO em qualquer sítio da janela.
document.addEventListener('dragover', (ev) => {
  ev.preventDefault();
  if (!aExtrair) el.zonaLargar?.classList.add('por-cima');
});
document.addEventListener('dragleave', (ev) => {
  if (ev.relatedTarget === null) el.zonaLargar?.classList.remove('por-cima');
});
document.addEventListener('drop', (ev) => {
  ev.preventDefault();
  el.zonaLargar?.classList.remove('por-cima');
  const f = ev.dataTransfer?.files?.[0];
  if (!f) return;
  const caminho = window.mcla.caminhoDoFicheiro(f);
  if (caminho && caminho.toLowerCase().endsWith('.iso')) {
    tratarIso(caminho);
  } else {
    el.textoAviso.textContent = 'Isso não é um ficheiro .iso.';
    mostrar(el.painelAviso, true);
  }
});

window.mcla.aoProgresso((p) => {
  if (p.totais > 0) {
    const pc = (p.feitos / p.totais) * 100;
    el.enche.style.width = `${pc.toFixed(1)}%`;
    el.percentagem.textContent = `${pc.toFixed(0)}%`;
    el.tamanhos.textContent = `${bytes(p.feitos)} de ${bytes(p.totais)}`;
  }
  el.ficheiroAtual.textContent = p.ficheiro || '';
});

window.mcla.aoTema((escuro) => {
  document.documentElement.dataset.tema = escuro ? 'escuro' : 'claro';
});


atualizar();
