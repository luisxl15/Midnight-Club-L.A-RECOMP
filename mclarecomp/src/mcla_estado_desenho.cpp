// mcla - o estado de um desenho. Ver mcla_estado_desenho.h.

#include "mcla_estado_desenho.h"

#include <cstdio>
#include <cstring>

#include "mcla_espelho_regs.h"

namespace mcla::estado {
namespace {

// Os registadores que interessam. Nomes conforme a tabela do Xenos.
constexpr uint32_t kRbSurfaceInfo = 0x2000;
constexpr uint32_t kRbColorInfo = 0x2001;
constexpr uint32_t kRbDepthInfo = 0x2002;
constexpr uint32_t kRbColorMask = 0x2104;
constexpr uint32_t kRbDepthControl = 0x2200;
constexpr uint32_t kPaScWindowScissorTl = 0x2081;
constexpr uint32_t kPaScWindowScissorBr = 0x2082;
constexpr uint32_t kPaClVportXscale = 0x210F;
constexpr uint32_t kPaClVportXoffset = 0x2110;
constexpr uint32_t kPaClVportYscale = 0x2111;
constexpr uint32_t kPaClVportYoffset = 0x2112;
constexpr uint32_t kPaClVportZscale = 0x2113;
constexpr uint32_t kPaClVportZoffset = 0x2114;
constexpr uint32_t kSqProgramCntl = 0x2180;

float ComoFloat(uint32_t bits) {
  float f;
  std::memcpy(&f, &bits, sizeof(f));
  return f;
}

}  // namespace

Desenho Ler(uint32_t ctx) {
  Desenho d;
  if (!ctx) {
    return d;
  }
  const uint32_t surface = regs::Ler(ctx, kRbSurfaceInfo);
  if (!surface) {
    // Sem superficie nao ha desenho que faca sentido.
    return d;
  }

  // RB_SURFACE_INFO: pitch nos 14 bits de baixo, msaa nos bits 16-17.
  d.superficie.pitch = surface & 0x3FFF;
  d.superficie.msaa = (surface >> 16) & 3;
  d.superficie.formato_cor = regs::Ler(ctx, kRbColorInfo) >> 16;
  d.superficie.valida = d.superficie.pitch != 0;

  // Viewport: o Xenos guarda escala e deslocamento; o D3D12 quer canto e
  // tamanho. A escala e METADE da largura, e o deslocamento e o centro.
  const float xs = ComoFloat(regs::Ler(ctx, kPaClVportXscale));
  const float xo = ComoFloat(regs::Ler(ctx, kPaClVportXoffset));
  const float ys = ComoFloat(regs::Ler(ctx, kPaClVportYscale));
  const float yo = ComoFloat(regs::Ler(ctx, kPaClVportYoffset));
  const float zs = ComoFloat(regs::Ler(ctx, kPaClVportZscale));
  const float zo = ComoFloat(regs::Ler(ctx, kPaClVportZoffset));
  // Y com escala negativa quer dizer imagem invertida -- comum no 360, e um
  // sinal trocado aqui poe o mundo de cabeca para baixo.
  d.viewport.y_invertido = ys < 0.0f;
  const float largura = xs * 2.0f;
  const float altura = (ys < 0.0f ? -ys : ys) * 2.0f;
  d.viewport.x = xo - xs;
  d.viewport.y = ys < 0.0f ? yo + ys : yo - ys;
  d.viewport.largura = largura;
  d.viewport.altura = altura;
  // Z: o NDC vai de 0 a 1, logo os extremos sao zo (em 0) e zo+zs (em 1). Com
  // escala negativa a profundidade fica invertida -- o que e normal no 360 --
  // mas o INTERVALO continua a ser 0..1. Usar o valor absoluto aqui dava
  // 0..2, que nao existe.
  const float z_a = zo;
  const float z_b = zo + zs;
  d.viewport.z_min = z_a < z_b ? z_a : z_b;
  d.viewport.z_max = z_a < z_b ? z_b : z_a;

  // ATENCAO: 0x2081 e 0x2082 caem FORA das seis zonas mapeadas (a zona 0x2000
  // so vai ate 0x2012 e a seguinte comeca em 0x2100). Le sempre zero. A
  // tesoura e emitida por outro caminho que ainda nao foi encontrado -- ver
  // scratchpad/mapa.py, que so apanha o padrao `li r5,<reg>`.
  const uint32_t tl = regs::Ler(ctx, kPaScWindowScissorTl);
  const uint32_t br = regs::Ler(ctx, kPaScWindowScissorBr);
  d.tesoura.esquerda = tl & 0x7FFF;
  d.tesoura.topo = (tl >> 16) & 0x7FFF;
  d.tesoura.direita = br & 0x7FFF;
  d.tesoura.fundo = (br >> 16) & 0x7FFF;

  const uint32_t dc = regs::Ler(ctx, kRbDepthControl);
  d.profundidade.stencil_ligado = (dc & 1) != 0;
  d.profundidade.teste_ligado = (dc & 2) != 0;
  d.profundidade.escrita_ligada = (dc & 4) != 0;
  d.profundidade.funcao = (dc >> 4) & 7;

  d.mascara_de_cor = regs::Ler(ctx, kRbColorMask);
  d.programa = regs::Ler(ctx, kSqProgramCntl);
  d.valido = d.superficie.valida;
  return d;
}

void EmTexto(const Desenho& d, char* fora, size_t tamanho) {
  if (!fora || !tamanho) {
    return;
  }
  std::snprintf(
      fora, tamanho,
      "superficie pitch=%u msaa=%u fmt=%u | viewport %.1f,%.1f %.1fx%.1f z=%.2f..%.2f%s | "
      "tesoura %u,%u..%u,%u | prof teste=%d escrita=%d fn=%u stencil=%d | cor=%X prog=%08X",
      d.superficie.pitch, d.superficie.msaa, d.superficie.formato_cor, double(d.viewport.x),
      double(d.viewport.y), double(d.viewport.largura), double(d.viewport.altura),
      double(d.viewport.z_min), double(d.viewport.z_max), d.viewport.y_invertido ? " (Y inv)" : "",
      d.tesoura.esquerda, d.tesoura.topo, d.tesoura.direita, d.tesoura.fundo,
      int(d.profundidade.teste_ligado), int(d.profundidade.escrita_ligada), d.profundidade.funcao,
      int(d.profundidade.stencil_ligado), d.mascara_de_cor, d.programa);
}

}  // namespace mcla::estado
