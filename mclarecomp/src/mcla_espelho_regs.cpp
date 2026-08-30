// mcla - leitura do espelho de registadores do jogo. Ver mcla_espelho_regs.h.

#include "mcla_espelho_regs.h"

#include <rex/runtime.h>

#include "mcla_init.h"  // REX_LOAD_U32 e o resto das macros do codigo gerado

namespace mcla::regs {

// As larguras vem das distancias entre offsets consecutivos: o jogo guarda as
// zonas por ordem, encostadas, por isso o inicio da seguinte marca o fim da
// anterior. A ultima (0x2380) fica com uma largura conservadora.
const Zona kZonasDeEstado[7] = {
    {0x2000, 0x2880, (0x28CC - 0x2880) / 4},  // 19
    {0x2100, 0x28CC, (0x2920 - 0x28CC) / 4},  // 21
    {0x2180, 0x2920, (0x2934 - 0x2920) / 4},  // 5
    {0x2200, 0x2934, (0x2964 - 0x2934) / 4},  // 12
    {0x2280, 0x2964, (0x29B8 - 0x2964) / 4},  // 21
    {0x2300, 0x29B8, (0x2A50 - 0x29B8) / 4},  // 38
    {0x2380, 0x2A50, 32},
};

// As zonas de constantes, fora da tabela de estado por serem enormes.
namespace {
constexpr uint32_t kConstFloatVertexReg = 0x4000;
constexpr uint32_t kConstFloatVertexOff = 0x0780;
constexpr uint32_t kConstFloatPixelReg = 0x4400;
constexpr uint32_t kConstFloatPixelOff = 0x1780;
constexpr uint32_t kConstBoolLoopReg = 0x4900;
constexpr uint32_t kConstBoolLoopOff = 0x2780;
constexpr uint32_t kConstFloatQuantos = 0x400;  // 256 vetores x 4 componentes
constexpr uint32_t kConstBoolLoopQuantos = 40;
}  // namespace

uint32_t OffsetDoRegistador(uint32_t reg) {
  for (const Zona& z : kZonasDeEstado) {
    if (reg >= z.reg && reg < z.reg + z.quantos) {
      return z.offset + (reg - z.reg) * 4;
    }
  }
  if (reg >= kConstFloatVertexReg && reg < kConstFloatVertexReg + kConstFloatQuantos) {
    return kConstFloatVertexOff + (reg - kConstFloatVertexReg) * 4;
  }
  if (reg >= kConstFloatPixelReg && reg < kConstFloatPixelReg + kConstFloatQuantos) {
    return kConstFloatPixelOff + (reg - kConstFloatPixelReg) * 4;
  }
  if (reg >= kConstBoolLoopReg && reg < kConstBoolLoopReg + kConstBoolLoopQuantos) {
    return kConstBoolLoopOff + (reg - kConstBoolLoopReg) * 4;
  }
  return 0;
}

uint32_t Ler(uint32_t ctx, uint32_t reg) {
  const uint32_t offset = OffsetDoRegistador(reg);
  if (!offset || !ctx) {
    return 0;
  }
  auto* runtime = rex::Runtime::instance();
  // A macro REX_LOAD_U32 exige uma variavel chamada 'base' em ambito.
  uint8_t* base = runtime ? runtime->virtual_membase() : nullptr;
  if (!base) {
    return 0;
  }
  return REX_LOAD_U32(ctx + offset);
}

uint32_t LerEstadoTodo(uint32_t ctx, uint32_t* destino, uint32_t capacidade) {
  if (!ctx || !destino) {
    return 0;
  }
  auto* runtime = rex::Runtime::instance();
  uint8_t* base = runtime ? runtime->virtual_membase() : nullptr;
  if (!base) {
    return 0;
  }
  uint32_t copiados = 0;
  for (const Zona& z : kZonasDeEstado) {
    for (uint32_t i = 0; i < z.quantos; ++i) {
      const uint32_t reg = z.reg + i;
      if (reg >= capacidade) {
        continue;
      }
      destino[reg] = REX_LOAD_U32(ctx + z.offset + i * 4);
      ++copiados;
    }
  }
  return copiados;
}

}  // namespace mcla::regs
