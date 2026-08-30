// mcla - leitura do espelho de registadores do jogo. Peca 1 do render nativo.
//
// O QUE ISTO E
//
// O jogo mantem, dentro do seu proprio contexto de comandos, uma copia do
// ficheiro de registadores do Xenos. Quando quer aplicar estado, emite pacotes
// SET_CONSTANT que copiam pedacos desse espelho para o GPU. Ou seja: o estado
// grafico completo ja esta em memoria do convidado, em texto claro, antes de
// virar pacote nenhum.
//
// Um caminho de render nativo nao precisa de decodificar pacotes -- le aqui.
//
// DE ONDE VEM O MAPA
//
// Nao foi deduzido nem adivinhado por coincidencia de valores. Esta escrito no
// codigo recompilado do jogo, que emite estado sempre com a mesma forma:
//
//     addi r6,rCTX,<offset no bloco>
//     li   r5,<indice de registador Xenos>
//     bl   0x82423548                      // emite o SET_CONSTANT
//
// scratchpad/mapa.py extrai esses pares. Dez funcoes distintas do jogo
// concordam no mesmo mapa, o que e mais forte do que qualquer medicao.
//
// VALIDADO A CORRER
//
// ctx+0x28CC deu RB_SURFACE_INFO = 0x04010140, o mesmo valor que o emulador
// tinha decodificado do seu lado, e a viewport em 0x210F..0x2114 leu
// 128 / 128 / -128 / 128 / -1 / 1 -- uma viewport de 0 a 256 com Y invertido,
// que e exatamente o que a semantica manda. Nao e coincidencia de bits.
//
// AVISO PARA QUEM VIER A SEGUIR
//
// A zona ctx+0x2E00..0x3200 NAO faz parte deste espelho, apesar de ter valores
// com cara de estado grafico. Perdi tempo a mapea-la por diferenca antes de
// ler o codigo. O espelho vai de +0x0780 a cerca de +0x2A50.

#pragma once

#include <cstdint>

namespace mcla::regs {

// Uma zona contigua do espelho: `quantos` registadores a partir de `reg`,
// guardados no contexto do jogo a partir de `offset`.
struct Zona {
  uint32_t reg;
  uint32_t offset;
  uint32_t quantos;
};

// As zonas de estado. As constantes float (0x4000 e 0x4400) e as bool/loop
// (0x4900) ficam de fora de proposito: sao milhares de valores que mudam a
// cada objeto, e quem as quiser le-as diretamente com OffsetDoRegistador.
extern const Zona kZonasDeEstado[7];

// Devolve o offset no contexto onde vive `reg`, ou 0 se nao for um registador
// espelhado. Cobre tambem as constantes float e bool/loop.
uint32_t OffsetDoRegistador(uint32_t reg);

// Le um registador do espelho do jogo. `ctx` e o ponteiro de contexto do
// convidado (o r3 das funcoes da camada de comandos).
uint32_t Ler(uint32_t ctx, uint32_t reg);

// Copia todas as zonas de estado do espelho para `destino`, que tem de ser um
// vetor indexado por numero de registador com pelo menos 0x2400 entradas.
// Devolve quantos registadores foram copiados.
uint32_t LerEstadoTodo(uint32_t ctx, uint32_t* destino, uint32_t capacidade);

}  // namespace mcla::regs
