// mcla - espelho nativo do estado grafico. Ver mcla_estado_nativo.h.

#include "mcla_estado_nativo.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DEFINE_INT32(limite_texturas, 0, "MCLA",
                     "Limite da cache de texturas em MB (0 = deixar como esta). O limite "
                     "rigido fica ao dobro. Com pouca folga, o jogo expulsa e recria "
                     "texturas durante os carregamentos, e isso custa centenas de ms.");

REXCVAR_DEFINE_INT32(cache_indices, 0, "MCLA",
                     "Limiar da cache de indices convertidos: 0 guarda tudo (o de origem), "
                     "-1 desliga. A cache protege paginas para saber quando o jogo altera os "
                     "indices, e neste jogo as falhas de pagina sao caras.");

REXCVAR_DEFINE_UINT32(largura_invalidacao, 64, "MCLA",
                      "Quantas paginas de 4 KB a mais se invalidam alem do que o jogo escreveu. "
                      "Menos = menos memoria reenviada por quadro, mais falhas de pagina.");

REXCVAR_DEFINE_BOOL(caminho_rapido, false, "MCLA",
                    "Nao refaz o estado de desenho que nao mudou desde o desenho "
                    "anterior. Recomendado ligado: a maioria dos desenhos partilha "
                    "estado com o anterior.");

REXCVAR_DEFINE_BOOL(estado_nativo_log, false, "MCLA",
                    "Escreve uma vez por segundo o que o espelho de estado nativo viu: "
                    "desenhos, descargas de estado, superficies e quantos desenhos "
                    "chegaram sem estado completo. So serve para desenvolver o caminho "
                    "de render nativo.");

namespace mcla::nativo {
namespace {

std::mutex g_mutex;

// O estado corrente, tal como o jogo o deixou.
struct Espelho {
  uint32_t largura = 0;
  uint32_t altura = 0;
  uint32_t tipo_superficie = 0;
  uint32_t flags_da_ultima_descarga = 0;
  uint32_t ponteiro_constantes = 0;
  bool tem_superficie = false;
  bool descarregado_desde_o_ultimo_desenho = false;
};
Espelho g_espelho;

// Contagens do quadro. Sao do quadro, nao acumuladas: e a taxa que interessa.
struct Contagem {
  uint64_t desenhos = 0;
  uint64_t descargas = 0;
  uint64_t superficies = 0;
  uint64_t constantes = 0;
  uint64_t desenhos_sem_superficie = 0;
  uint64_t desenhos_sem_descarga = 0;
  uint64_t indices = 0;
};
Contagem g_quadro;
Contagem g_segundo;
uint32_t g_quadros = 0;
std::chrono::steady_clock::time_point g_janela = std::chrono::steady_clock::now();

void Somar(Contagem& destino, const Contagem& fonte) {
  destino.desenhos += fonte.desenhos;
  destino.descargas += fonte.descargas;
  destino.superficies += fonte.superficies;
  destino.constantes += fonte.constantes;
  destino.desenhos_sem_superficie += fonte.desenhos_sem_superficie;
  destino.desenhos_sem_descarga += fonte.desenhos_sem_descarga;
  destino.indices += fonte.indices;
}

}  // namespace

void Superficie(uint32_t tipo, uint32_t largura, uint32_t altura) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_espelho.tipo_superficie = tipo;
  g_espelho.largura = largura;
  g_espelho.altura = altura;
  g_espelho.tem_superficie = largura != 0 && altura != 0;
  ++g_quadro.superficies;
}

void DescargaDeEstado(uint32_t flags) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_espelho.flags_da_ultima_descarga = flags;
  g_espelho.descarregado_desde_o_ultimo_desenho = true;
  ++g_quadro.descargas;
}

void Constantes(uint32_t tipo, uint32_t ponteiro) {
  (void)tipo;
  std::lock_guard<std::mutex> lock(g_mutex);
  g_espelho.ponteiro_constantes = ponteiro;
  ++g_quadro.constantes;
}

void Desenho(uint32_t contagem) {
  std::lock_guard<std::mutex> lock(g_mutex);
  ++g_quadro.desenhos;
  g_quadro.indices += contagem;
  if (!g_espelho.tem_superficie) {
    ++g_quadro.desenhos_sem_superficie;
  }
  if (!g_espelho.descarregado_desde_o_ultimo_desenho) {
    // Nao e necessariamente um buraco: o jogo agrupa por material e varios
    // desenhos seguidos partilham estado. So preocupa se for a maioria.
    ++g_quadro.desenhos_sem_descarga;
  }
  g_espelho.descarregado_desde_o_ultimo_desenho = false;
}

bool SuperficieAtual(uint32_t* largura, uint32_t* altura) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_espelho.tem_superficie) {
    return false;
  }
  *largura = g_espelho.largura;
  *altura = g_espelho.altura;
  return true;
}

void FecharQuadro() {
  // O despejo de registadores vive na DLL da GPU, e as cvars dela nao apanham
  // a linha de comando do executavel -- tem de ser ligada em execucao, tal
  // como o gpu_timing do monitor. Uma so vez, e emparelhada com este espelho
  // para os dois despejos serem do mesmo arranque.
  static bool espelhado = false;
  if (!espelhado) {
    espelhado = true;
    // As cvars da DLL da GPU nao apanham a linha de comando do executavel.
    rex::cvar::SetFlagByName("draw_fast_path", REXCVAR_GET(caminho_rapido) ? "true" : "false");
    rex::cvar::SetFlagByName("invalidation_widen_pages",
                             std::to_string(REXCVAR_GET(largura_invalidacao)));
    rex::cvar::SetFlagByName("primitive_processor_cache_min_indices",
                             std::to_string(REXCVAR_GET(cache_indices)));
    if (REXCVAR_GET(limite_texturas) > 0) {
      const int mb = REXCVAR_GET(limite_texturas);
      rex::cvar::SetFlagByName("texture_cache_memory_limit_soft", std::to_string(mb));
      rex::cvar::SetFlagByName("texture_cache_memory_limit_hard", std::to_string(mb * 2));
    }
  }

  static bool ligado = false;
  if (!ligado && REXCVAR_GET(estado_nativo_log)) {
    ligado = true;
    rex::cvar::SetFlagByName("reg_dump", "true");
  }

  if (!REXCVAR_GET(estado_nativo_log)) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_quadro = Contagem{};
    return;
  }

  Contagem segundo;
  uint32_t quadros = 0;
  bool despejar = false;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    Somar(g_segundo, g_quadro);
    g_quadro = Contagem{};
    ++g_quadros;

    const auto agora = std::chrono::steady_clock::now();
    if (std::chrono::duration<double>(agora - g_janela).count() >= 1.0) {
      g_janela = agora;
      segundo = g_segundo;
      quadros = g_quadros;
      g_segundo = Contagem{};
      g_quadros = 0;
      despejar = true;
    }
  }
  if (!despejar || !quadros) {
    return;
  }

  const double q = double(quadros);
  REXLOG_INFO(
      "MCLA: espelho  {:.0f} quadros/s | por quadro: {:.0f} desenhos ({:.0f} indices), "
      "{:.0f} descargas, {:.1f} superficies, {:.1f} constantes",
      q, segundo.desenhos / q, segundo.indices / q, segundo.descargas / q,
      segundo.superficies / q, segundo.constantes / q);
  REXLOG_INFO(
      "MCLA:          orfaos: {} sem superficie ({:.1f}%), {} partilharam estado com o "
      "desenho anterior ({:.1f}%)",
      segundo.desenhos_sem_superficie,
      segundo.desenhos ? 100.0 * double(segundo.desenhos_sem_superficie) / double(segundo.desenhos)
                       : 0.0,
      segundo.desenhos_sem_descarga,
      segundo.desenhos ? 100.0 * double(segundo.desenhos_sem_descarga) / double(segundo.desenhos)
                       : 0.0);
}

}  // namespace mcla::nativo
