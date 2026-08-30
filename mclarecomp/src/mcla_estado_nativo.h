// mcla - espelho nativo do estado grafico. PRIMEIRO PASSO do render nativo.
//
// PORQUE ISTO EXISTE E O QUE AINDA NAO FAZ
//
// Nao desenha nada. Ainda nao toca em D3D12. Existe para responder a UMA
// pergunta, antes de haver uma linha de codigo de render escrita:
//
//     o que interceptamos chega para reconstruir o estado de cada desenho?
//
// Se a resposta for nao, e melhor descobrir agora -- com um ficheiro de
// contadores -- do que depois de meses de tradutor de estado.
//
// COMO FUNCIONA
//
// A camada de comandos do jogo sao 39 funcoes, das quais quatro carregam o
// caminho quente (medido, por quadro):
//
//     sub_8241D620   desenho              ~2.700   (80% de todos os desenhos)
//     sub_82424670   descarregar estado     ~640   (41 combinacoes de flags,
//                                                   duas cobrem 86%)
//     sub_82413660   superficie de render   ~280   (largura x altura)
//     sub_82420BA8   constantes / shader     ~38
//
// Os hooks dessas quatro alimentam este espelho. A cada desenho pergunta-se se
// o estado esta completo -- havia superficie definida? houve descarga de
// estado desde o ultimo desenho? -- e conta-se. Um desenho "orfao" e um buraco
// na intercepcao: alguma coisa define estado por um caminho que nao vemos.
//
// A metrica de sucesso desta fase e simples: **zero desenhos orfaos**.

#pragma once

#include <cstdint>

namespace mcla::nativo {

// Alimentados pelos hooks (ver config/mcla_hooks.toml, seccoes 13 a 16).
void Superficie(uint32_t tipo, uint32_t largura, uint32_t altura);
void DescargaDeEstado(uint32_t flags);
void Constantes(uint32_t tipo, uint32_t ponteiro);
void Desenho(uint32_t contagem);

// A superficie corrente, para quem precise de saber em que estado um desenho
// aconteceu. Devolve false enquanto nenhuma tiver sido definida.
bool SuperficieAtual(uint32_t* largura, uint32_t* altura);

// Chamado uma vez por quadro do jogo, do hook do temporizador.
void FecharQuadro();

}  // namespace mcla::nativo
