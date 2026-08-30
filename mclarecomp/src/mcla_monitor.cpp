// mcla - monitor de desempenho (F2). Ver mcla_monitor.h.

#include "mcla_monitor.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include <imgui.h>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/perf/counter.h>
#include <rex/ui/imgui_dialog.h>

#include "mcla_settings.h"  // g_mcla_menu_font

REXCVAR_DEFINE_BOOL(perf_log, false, "MCLA",
                    "Escreve uma vez por segundo o reparto do tempo de quadro: CPU de "
                    "desenho, CPU de upload, GPU ocupada e as contagens. Serve para "
                    "decidir onde vale a pena mexer.");

namespace mcla::monitor {
namespace {

// A mesma paleta do menu, para os dois nao parecerem de programas diferentes.
constexpr ImU32 kFundo = IM_COL32(10, 11, 15, 216);
constexpr ImU32 kBorda = IM_COL32(60, 63, 72, 255);
constexpr ImU32 kTitulo = IM_COL32(232, 178, 58, 255);
constexpr ImU32 kRotulo = IM_COL32(150, 153, 162, 255);
constexpr ImU32 kValor = IM_COL32(238, 238, 238, 255);
constexpr ImU32 kLinha = IM_COL32(226, 92, 80, 255);
constexpr ImU32 kGrelha = IM_COL32(255, 255, 255, 26);

constexpr size_t kAmostras = 120;

std::atomic<bool> g_visivel{false};

std::mutex g_mutex;
std::array<float, kAmostras> g_intervalos{};
size_t g_proximo = 0;
size_t g_quantos = 0;

// Copia dos contadores do quadro anterior, para o desenho nao competir com o
// hook de frame por eles.
struct Quadro {
  int64_t draws = 0;
  int64_t resolves = 0;
  int64_t submissoes = 0;
  int64_t upload_kb = 0;
  int64_t upload_chamadas = 0;
  int64_t gpu_us = 0;
  int64_t esperas = 0;
  int64_t draw_cpu_us = 0;
  int64_t upload_cpu_us = 0;
  float intervalo_ms = 0.0f;
};
Quadro g_quadro;

ImFont* Fonte() {
  return g_mcla_menu_font ? g_mcla_menu_font : ImGui::GetFont();
}

void Texto(ImDrawList* dl, float tam, ImVec2 pos, ImU32 cor, const char* txt) {
  dl->AddText(Fonte(), tam, pos, cor, txt);
}

float Largura(float tam, const char* txt) {
  return Fonte()->CalcTextSizeA(tam, FLT_MAX, 0.0f, txt).x;
}

// Uma linha "rotulo .......... valor", com o valor encostado a direita.
void Linha(ImDrawList* dl, float tam, float x, float y, float largura, const char* rotulo,
           const std::string& valor, ImU32 cor_valor) {
  Texto(dl, tam, ImVec2(x, y), kRotulo, rotulo);
  const float w = Largura(tam, valor.c_str());
  Texto(dl, tam, ImVec2(x + largura - w, y), cor_valor, valor.c_str());
}

std::string Numero(int64_t v) {
  // Separador de milhar, que a estas contagens faz falta para se ler.
  std::string s = std::to_string(v < 0 ? -v : v);
  for (int i = int(s.size()) - 3; i > 0; i -= 3) {
    s.insert(size_t(i), ".");
  }
  return v < 0 ? "-" + s : s;
}

std::string Fixo(double v, int casas, const char* sufixo) {
  char buffer[48];
  std::snprintf(buffer, sizeof(buffer), "%.*f%s", casas, v, sufixo);
  return std::string(buffer);
}

}  // namespace

void Alternar() {
  const bool novo = !g_visivel.load(std::memory_order_relaxed);
  g_visivel.store(novo, std::memory_order_relaxed);
  // O tempo de GPU vem de timestamps escritos na lista de comandos, e isso so
  // acontece com o gpu_timing ligado. Liga-se com o painel e desliga-se com
  // ele, para nao pagar nada quando esta fechado.
  rex::cvar::SetFlagByName("gpu_timing", novo ? "true" : "false");
}

bool Visivel() {
  return g_visivel.load(std::memory_order_relaxed);
}

void FecharQuadro(double intervalo_ms) {
  using rex::perf::CounterId;
  using rex::perf::GetCounter;

  Quadro q;
  q.draws = GetCounter(CounterId::kDrawCalls);
  q.resolves = GetCounter(CounterId::kResolves);
  q.submissoes = GetCounter(CounterId::kSubmissions);
  q.upload_kb = GetCounter(CounterId::kUploadKB);
  q.upload_chamadas = GetCounter(CounterId::kUploadCalls);
  q.gpu_us = GetCounter(CounterId::kGpuBusyUs);
  q.esperas = GetCounter(CounterId::kFenceWaits);
  q.draw_cpu_us = GetCounter(CounterId::kDrawCpuUs);
  q.upload_cpu_us = GetCounter(CounterId::kUploadCpuUs);
  q.intervalo_ms = float(intervalo_ms);

  // As sete fases do IssueDraw. Lidas AQUI, antes do ResetFrameCounters mais
  // abaixo -- se fossem lidas depois viriam a zero.
  static const CounterId kFases[10] = {
      CounterId::kFasePrimProcNs,  CounterId::kFaseRtCacheNs,  CounterId::kFasePipelineNs,
      CounterId::kFaseTexturasNs,  CounterId::kFaseFixedFuncNs, CounterId::kFaseSysConstNs,
      CounterId::kFaseBindingsNs,  CounterId::kFaseInicioNs,   CounterId::kFaseVfetchNs,
      CounterId::kFaseSubmissaoNs,
  };
  const int64_t repetidos_agora = GetCounter(CounterId::kDesenhosRepetidos);
  const int64_t completos_agora = GetCounter(CounterId::kDesenhosCompletos);
  int64_t fases_agora[10];
  for (size_t i = 0; i < 10; ++i) {
    fases_agora[i] = GetCounter(kFases[i]);
  }

  // Zera os contadores para o proximo quadro. Sem isto tudo seria acumulado
  // desde o arranque e nao diria nada sobre o quadro atual.
  rex::perf::ResetFrameCounters();

  // Um quadro muito acima do normal: escreve-se o que esse quadro fez. Uma
  // media de 33 ms com picos de 400 ms nao se diagnostica pela media.
  if (REXCVAR_GET(perf_log) && intervalo_ms > 45.0) {
    REXLOG_INFO(
        "MCLA: PICO {:.0f} ms | CPU desenho {:.1f} GPU {:.1f} upload {:.1f} | {} desenhos, "
        "{} resolves, {} submissoes, {} KB, {} esperas",
        intervalo_ms, double(q.draw_cpu_us) / 1000.0, double(q.gpu_us) / 1000.0,
        double(q.upload_cpu_us) / 1000.0, q.draws, q.resolves, q.submissoes, q.upload_kb,
        q.esperas);
    // Sem as fases, um pico de 400 ms so diz "CPU de desenho" e nao diz onde.
    static const char* kNomesPico[10] = {"prim",     "rtcache",  "pipeline", "texturas",
                                         "fixedfn",  "sysconst", "bindings", "inicio",
                                         "vfetch",   "submissao"};
    std::string fases;
    for (size_t i = 0; i < 10; ++i) {
      char buf[48];
      std::snprintf(buf, sizeof(buf), " %s %.1f", kNomesPico[i], double(fases_agora[i]) / 1e6);
      fases += buf;
    }
    REXLOG_INFO("MCLA: PICO fases (ms):{}", fases);
  }

  if (REXCVAR_GET(perf_log)) {
    // Acumula o segundo inteiro: por quadro os numeros saltam demais para se
    // comparar duas corridas.
    static Quadro soma;
    static uint32_t quadros = 0;
    static int64_t soma_fases[10] = {};
    static int64_t soma_repetidos = 0;
    static int64_t soma_completos = 0;
    static auto janela = std::chrono::steady_clock::now();
    soma.draws += q.draws;
    soma.resolves += q.resolves;
    soma.submissoes += q.submissoes;
    soma.upload_kb += q.upload_kb;
    soma.gpu_us += q.gpu_us;
    soma.esperas += q.esperas;
    soma.draw_cpu_us += q.draw_cpu_us;
    soma.upload_cpu_us += q.upload_cpu_us;
    soma.intervalo_ms += q.intervalo_ms;
    ++quadros;
    for (size_t i = 0; i < 10; ++i) {
      soma_fases[i] += fases_agora[i];
    }
    soma_repetidos += repetidos_agora;
    soma_completos += completos_agora;
    const auto agora = std::chrono::steady_clock::now();
    if (std::chrono::duration<double>(agora - janela).count() >= 1.0) {
      janela = agora;
      const double n = double(quadros);
      const double quadro_ms = double(soma.intervalo_ms) / n;
      const double cpu_desenho_ms = double(soma.draw_cpu_us) / n / 1000.0;
      const double cpu_upload_ms = double(soma.upload_cpu_us) / n / 1000.0;
      const double gpu_ms = double(soma.gpu_us) / n / 1000.0;
      REXLOG_INFO(
          "MCLA: reparto  quadro {:.1f} ms | CPU desenho {:.1f} ms  CPU upload {:.1f} ms  "
          "GPU {:.1f} ms",
          quadro_ms, cpu_desenho_ms, cpu_upload_ms, gpu_ms);
      REXLOG_INFO(
          "MCLA:          {:.0f} desenhos/quadro a {:.2f} us cada | {:.0f} KB upload | "
          "{:.0f} resolves | {:.0f} esperas",
          double(soma.draws) / n,
          soma.draws ? double(soma.draw_cpu_us) / double(soma.draws) : 0.0,
          double(soma.upload_kb) / n, double(soma.resolves) / n, double(soma.esperas) / n);
      // As fases em us por desenho. A soma nao fecha exatamente com a CPU de
      // desenho: o que sobra e o codigo entre fases.
      static const char* kNomes[10] = {"prim",     "rtcache",  "pipeline", "texturas",
                                       "fixedfn",  "sysconst", "bindings", "inicio",
                                       "vfetch",   "submissao"};
      std::string linha;
      double total_fases_ms = 0.0;
      for (size_t i = 0; i < 10; ++i) {
        const double us_por_desenho =
            soma.draws ? double(soma_fases[i]) / double(soma.draws) / 1000.0 : 0.0;
        total_fases_ms += double(soma_fases[i]) / n / 1e6;
        char buf[64];
        std::snprintf(buf, sizeof(buf), "  %s %.2f", kNomes[i], us_por_desenho);
        linha += buf;
      }
      REXLOG_INFO("MCLA: fases/desenho (us):{}", linha);
      {
        const int64_t total = soma_repetidos + soma_completos;
        REXLOG_INFO("MCLA:          caminho rapido: {} de {} desenhos ({:.1f}%)",
                    soma_repetidos, total,
                    total ? 100.0 * double(soma_repetidos) / double(total) : 0.0);
      }
      REXLOG_INFO("MCLA:          as fases somam {:.1f} ms/quadro dos {:.1f} ms de CPU de desenho",
                  total_fases_ms, cpu_desenho_ms);

      soma = Quadro{};
      quadros = 0;
      for (size_t i = 0; i < 10; ++i) {
        soma_fases[i] = 0;
      }
      soma_repetidos = 0;
      soma_completos = 0;
    }
  }

  std::lock_guard<std::mutex> lock(g_mutex);
  g_quadro = q;
  g_intervalos[g_proximo] = float(intervalo_ms);
  g_proximo = (g_proximo + 1) % kAmostras;
  if (g_quantos < kAmostras) {
    ++g_quantos;
  }
}

void Desenhar(ImGuiIO& io) {
  if (!Visivel()) {
    return;
  }
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  const ImVec2 ecra = io.DisplaySize;
  if (ecra.x <= 0.0f || ecra.y <= 0.0f) {
    return;
  }
  const float s = std::clamp(ecra.y / 1080.0f, 0.6f, 2.5f);

  Quadro q;
  std::array<float, kAmostras> intervalos{};
  size_t quantos = 0;
  size_t proximo = 0;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    q = g_quadro;
    intervalos = g_intervalos;
    quantos = g_quantos;
    proximo = g_proximo;
  }

  const float pad = 14.0f * s;
  const float largura = 306.0f * s;
  const float t_peq = 13.0f * s;
  const float t_med = 15.0f * s;
  const float alt_grafico = 62.0f * s;
  const float passo = t_med * 1.42f;

  // Media dos ultimos quadros: o numero instantaneo salta demais para se ler.
  float soma = 0.0f;
  float pior = 0.0f;
  for (size_t i = 0; i < quantos; ++i) {
    soma += intervalos[i];
    pior = std::max(pior, intervalos[i]);
  }
  const float medio = quantos ? soma / float(quantos) : 0.0f;
  const float fps = medio > 0.001f ? 1000.0f / medio : 0.0f;

  const float altura = pad * 2.0f + passo * 15.0f + alt_grafico + 22.0f * s;
  const ImVec2 a(24.0f * s, 24.0f * s);
  const ImVec2 b(a.x + largura, a.y + altura);
  dl->AddRectFilled(a, b, kFundo, 8.0f * s);
  dl->AddRect(a, b, kBorda, 8.0f * s, 0, 1.0f * s);

  float x = a.x + pad;
  float y = a.y + pad;
  const float w = largura - pad * 2.0f;

  // --- cabecalho: o que esta a correr -------------------------------------
  Texto(dl, t_med, ImVec2(x, y), kTitulo, "MIDNIGHT CLUB LA");
  {
    const char* api = "D3D12";
    const float wapi = Largura(t_peq, api);
    Texto(dl, t_peq, ImVec2(x + w - wapi, y + 2.0f * s), kRotulo, api);
  }
  y += passo;

  {
    char linha[96];
    std::snprintf(linha, sizeof(linha), "%.0fx%.0f", double(ecra.x), double(ecra.y));
    Linha(dl, t_peq, x, y, w, "Recompilado x86-64", linha, kRotulo);
  }
  y += passo;
  {
    const std::string filtro = rex::cvar::GetFlagByName("present_effect");
    const std::string escala = rex::cvar::GetFlagByName("resolution_scale");
    Linha(dl, t_peq, x, y, w, "Filtro / escala interna",
          (filtro.empty() ? std::string("bilinear") : filtro) + "  " +
              (escala.empty() ? std::string("1") : escala) + "x",
          kRotulo);
  }
  y += passo * 1.4f;

  // --- os tres numeros grandes --------------------------------------------
  Linha(dl, t_med, x, y, w, "FPS", Fixo(double(fps), 2, ""), kValor);
  y += passo;
  Linha(dl, t_med, x, y, w, "GPU", Fixo(double(q.gpu_us) / 1000.0, 2, " ms"), kValor);
  y += passo;
  Linha(dl, t_med, x, y, w, "Intervalo", Fixo(double(medio), 2, " ms"), kValor);
  y += passo * 0.9f;

  // --- grafico do intervalo -----------------------------------------------
  {
    const ImVec2 g0(x, y);
    const ImVec2 g1(x + w, y + alt_grafico);
    dl->AddRectFilled(g0, g1, IM_COL32(0, 0, 0, 90), 3.0f * s);

    // Escala: pelo pior quadro recente, com um minimo para nao exagerar picos
    // pequenos. As linhas de 16,7 e 33,3 ms sao as referencias de 60 e 30 FPS.
    const float topo = std::max(pior * 1.15f, 20.0f);
    for (float marca : {16.667f, 33.333f}) {
      if (marca < topo) {
        const float ly = g1.y - (marca / topo) * alt_grafico;
        dl->AddLine(ImVec2(g0.x, ly), ImVec2(g1.x, ly), kGrelha, 1.0f);
      }
    }
    if (quantos > 1) {
      const float dx = w / float(kAmostras - 1);
      ImVec2 anterior;
      bool tem_anterior = false;
      for (size_t i = 0; i < quantos; ++i) {
        // do mais antigo para o mais novo
        const size_t idx = (proximo + kAmostras - quantos + i) % kAmostras;
        const float v = std::min(intervalos[idx], topo);
        const ImVec2 p(g0.x + dx * float(kAmostras - quantos + i),
                       g1.y - (v / topo) * alt_grafico);
        if (tem_anterior) {
          dl->AddLine(anterior, p, kLinha, 1.4f * s);
        }
        anterior = p;
        tem_anterior = true;
      }
    }
    const std::string tp = Fixo(double(topo), 0, " ms");
    Texto(dl, t_peq * 0.85f, ImVec2(g0.x + 4.0f * s, g0.y + 2.0f * s), kRotulo, tp.c_str());
    y += alt_grafico + 12.0f * s;
  }

  // --- contagens por quadro -----------------------------------------------
  Texto(dl, t_peq, ImVec2(x, y), kTitulo, "POR QUADRO");
  y += passo;
  Linha(dl, t_peq, x, y, w, "Desenhos", Numero(q.draws), kValor);
  y += passo;
  Linha(dl, t_peq, x, y, w, "Resolves de EDRAM", Numero(q.resolves), kValor);
  y += passo;
  Linha(dl, t_peq, x, y, w, "Envios de memória",
        Numero(q.upload_chamadas) + "  (" + Fixo(double(q.upload_kb) / 1024.0, 1, " MB") + ")",
        kValor);
  y += passo;
  Linha(dl, t_peq, x, y, w, "Submissões", Numero(q.submissoes), kValor);
  y += passo;
  Linha(dl, t_peq, x, y, w, "Esperas pela placa", Numero(q.esperas),
        q.esperas > 0 ? kLinha : kValor);
  y += passo * 1.3f;

  // Quanto do quadro e CPU a preparar desenhos. O tempo de envio de memoria
  // esta CONTIDO no de desenho -- os envios acontecem durante a preparacao.
  Texto(dl, t_peq, ImVec2(x, y), kTitulo, "CPU DA EMULAÇÃO");
  y += passo;
  Linha(dl, t_peq, x, y, w, "Preparar desenhos",
        Fixo(double(q.draw_cpu_us) / 1000.0, 2, " ms"), kValor);
  y += passo;
  Linha(dl, t_peq, x, y, w, "   dos quais enviando",
        Fixo(double(q.upload_cpu_us) / 1000.0, 2, " ms"), kValor);
}

namespace {

// Dialogo permanente: nunca se fecha, e o Desenhar sai logo quando o painel
// esta escondido. E a forma mais simples de ter algo que desenha todos os
// quadros sem tocar no SDK.
class PainelMonitor : public rex::ui::ImGuiDialog {
 public:
  explicit PainelMonitor(rex::ui::ImGuiDrawer* drawer) : rex::ui::ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override { Desenhar(io); }
};

}  // namespace

void Criar(rex::ui::ImGuiDrawer* drawer) {
  // Ponteiro cru de proposito: o ImGuiDialog do SDK apaga-se a si proprio.
  new PainelMonitor(drawer);
}

}  // namespace mcla::monitor
