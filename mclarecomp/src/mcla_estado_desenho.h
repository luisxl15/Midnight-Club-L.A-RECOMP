// mcla - o estado de um desenho, lido do espelho do jogo. Peca 2 do render
// nativo.
//
// A peca 1 (mcla_espelho_regs) sabe ONDE estao os registadores. Esta sabe o
// que eles QUEREM DIZER: transforma numeros soltos no estado que uma API
// grafica precisa -- superficie, viewport, tesoura, mistura, profundidade,
// que shaders, que texturas.
//
// PORQUE E UMA ESTRUTURA E NAO CHAMADAS DIRETAS A D3D12
//
// Para se poder correr em SOMBRA. O caminho nativo comeca a ler o estado e a
// compara-lo com o que o emulador decodificou pelo caminho dos pacotes, sem
// desenhar nada. Enquanto os dois nao concordarem, nao se troca nada. Foi
// assim que a peca 1 se validou (zero desenhos orfaos) e e a unica forma de
// nao passar semanas a caçar corrupcao visual.
//
// O QUE AINDA NAO ESTA AQUI
//
// Texturas e buffers de vertices vem das constantes de fetch (registadores
// 0x4800+), que o espelho tambem cobre mas ainda nao foram mapeadas para o
// contexto do jogo. Ficam para a peca 3.

#pragma once

#include <cstdint>

namespace mcla::estado {

// A superficie de destino: para onde o desenho vai.
struct Superficie {
  uint32_t pitch = 0;        // em pixeis
  uint32_t msaa = 0;         // 0 = 1x, 1 = 2x, 2 = 4x
  uint32_t formato_cor = 0;  // formato do render target 0
  bool valida = false;
};

// A transformacao de vertices. No Xenos a viewport e escala + deslocamento,
// nao canto + tamanho, por isso convertem-se para o que o D3D12 quer.
struct Viewport {
  float x = 0.0f;
  float y = 0.0f;
  float largura = 0.0f;
  float altura = 0.0f;
  float z_min = 0.0f;
  float z_max = 1.0f;
  bool y_invertido = false;  // escala de Y negativa
};

// A tesoura, em pixeis.
struct Tesoura {
  uint32_t esquerda = 0;
  uint32_t topo = 0;
  uint32_t direita = 0;
  uint32_t fundo = 0;
};

// Teste de profundidade e stencil.
struct Profundidade {
  bool teste_ligado = false;
  bool escrita_ligada = false;
  uint32_t funcao = 0;  // comparacao, no enum do Xenos
  bool stencil_ligado = false;
};

// O estado completo de um desenho.
struct Desenho {
  Superficie superficie;
  Viewport viewport;
  Tesoura tesoura;
  Profundidade profundidade;
  uint32_t mascara_de_cor = 0;  // 4 bits por render target
  uint32_t programa = 0;        // SQ_PROGRAM_CNTL: quantos registadores cada shader usa
  bool valido = false;
};

// Le o estado de um desenho do espelho do jogo. `ctx` e o ponteiro de contexto
// do convidado (o r3 das funcoes da camada de comandos).
Desenho Ler(uint32_t ctx);

// Escreve o estado em texto legivel, para o modo sombra poder dizer em que
// campo os dois caminhos discordam. `fora` tem de ter pelo menos 512 bytes.
void EmTexto(const Desenho& d, char* fora, size_t tamanho);

}  // namespace mcla::estado
