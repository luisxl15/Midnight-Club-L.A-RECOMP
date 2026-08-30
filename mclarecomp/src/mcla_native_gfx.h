// mcla - caminho de render nativo (em construcao).
//
// PORQUE EXISTE
//
// Medido nesta build, no atract e em jogo: o jogo faz ~70 resolves de EDRAM por
// frame, ~2.440 por segundo, movendo ~410 Mpixel/s. Distribuicao por segundo:
//
//     <=64x64      477
//     <=256x256   1065
//     <=640x360    212
//     <=1280x720   689     <- e aqui que esta a largura de banda
//
// Na consola isso e barato: a EDRAM e memoria dedicada com 256 GB/s e o resolve
// e uma operacao de hardware. Emulado, cada resolve vira uma copia de render
// target pela pipeline do D3D12. Com a GPU ja a 97-98%, e este o custo
// estrutural -- nao sao os shaders (esses ja sao traduzidos para DXBC e correm
// nativos) nem o codigo recompilado (CPU a 25%).
//
// Um renderer nativo nao tem EDRAM nenhuma: desenha direto para render targets
// normais. E por isso que vale a pena, e e por isso que a metrica de sucesso
// deste modulo e "resolves por frame", nao "FPS".
//
// PLANO POR ETAPAS
//
//   1. (aqui) Esqueleto ligado por cvar, sem efeito nenhum quando desligado.
//   2. Apanhar o swap do convidado e apresentar um frame nosso pelo Presenter
//      do SDK -- primeiro so a copiar o resultado emulado, para provar que a
//      canalizacao funciona sem mudar a imagem.
//   3. Identificar a que passagem pertence cada resolve (agrupando por destino
//      e tamanho) e substituir uma passagem de cada vez, comecando pela que
//      mais largura de banda gasta.
//
// O que NAO se faz: copiar o renderer do Skate 3. Aquele e o motor do Skate 3
// reconstruido a mao (1,7 MB de C++ ligados as estruturas daquele jogo); o que
// se aproveita e a arquitetura, nao o codigo.

#pragma once

namespace mcla::native_gfx {

// True quando o cvar native_gfx esta ligado E a inicializacao correu bem. A
// primeira chamada inicializa; se falhar, fica desligado para sempre e o jogo
// segue pelo caminho normal.
bool Active();

// Chamado uma vez por frame a partir do hook do temporizador. Nao faz nada
// enquanto o modulo estiver desligado.
void Tick();

}  // namespace mcla::native_gfx
