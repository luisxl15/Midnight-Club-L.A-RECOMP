// mcla - caminho de render nativo (em construcao). Ver mcla_native_gfx.h.

#include "mcla_native_gfx.h"

#include <atomic>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>

REXCVAR_DEFINE_BOOL(native_gfx, false, "MCLA",
                    "Caminho de render nativo, em construcao. Desligado, nao toca em "
                    "nada -- o jogo corre pela emulacao de GPU como sempre.");

namespace mcla::native_gfx {
namespace {

enum class Estado { kPorTentar, kLigado, kDesligado };

std::atomic<Estado> g_estado{Estado::kPorTentar};

// Primeira tentativa de inicializacao. Falhar aqui NAO e fatal: o modulo
// desliga-se e o jogo continua pelo caminho emulado.
bool Inicializar() {
  auto* runtime = rex::Runtime::instance();
  if (!runtime) {
    REXLOG_WARN("MCLA: native_gfx sem runtime; fica desligado");
    return false;
  }
  // Etapa 2: e aqui que se vai buscar o D3D12Provider/Presenter do SDK e se
  // apanha o swap do convidado. Por agora so se regista que o interruptor
  // funciona, para o resto do sistema poder ser construido em cima disto sem
  // arriscar o caminho que ja funciona.
  REXLOG_INFO("MCLA: native_gfx ligado (etapa 1: esqueleto, sem efeito no render)");
  return true;
}

}  // namespace

bool Active() {
  if (!REXCVAR_GET(native_gfx)) {
    return false;
  }
  Estado estado = g_estado.load(std::memory_order_relaxed);
  if (estado == Estado::kPorTentar) {
    estado = Inicializar() ? Estado::kLigado : Estado::kDesligado;
    g_estado.store(estado, std::memory_order_relaxed);
  }
  return estado == Estado::kLigado;
}

void Tick() {
  if (!Active()) {
    return;
  }
  // Etapa 2 entra aqui.
}

}  // namespace mcla::native_gfx
