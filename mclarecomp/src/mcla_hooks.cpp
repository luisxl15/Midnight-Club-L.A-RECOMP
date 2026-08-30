// mcla - implementacao dos hooks midasm do temporizador do motor.
//
// O jogo foi escrito para 30 Hz fixos: sub_821BDA90 mede o tempo decorrido e
// depois deita fora a medicao, escrevendo por cima dela o passo fixo de
// 33,3 ms. Num recomp que corre a 60, 100 ou 144 FPS isso faz o mundo andar
// depressa demais -- a fisica, as cameras e o audio avancam um passo de 33 ms
// por cada frame real de 10 ms.
//
// Estes tres hooks fazem o motor consumir o tempo que passou de verdade, sem
// mexer no resto do que a funcao faz. O porque de cada fronteira esta em
// config/mcla_hooks.toml.

#include "mcla_hooks.h"

#include "mcla_estado_desenho.h"
#include "mcla_estado_nativo.h"
#include "mcla_monitor.h"
#include "mcla_native_gfx.h"

#include "mcla_init.h"     // REX_LOAD_U32 e o resto das macros do codigo gerado

#include <algorithm>
#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <rex/chrono/clock.h>
#include <rex/cvar.h>
#include <fmt/format.h>
#include <rex/logging.h>
#include <rex/memory.h>
#include <rex/runtime.h>

REXCVAR_DEFINE_BOOL(real_frame_delta, true, "MCLA",
                    "Faz o motor usar o tempo de frame medido em vez do passo "
                    "fixo de 33,3 ms. Desligar volta ao comportamento do disco: "
                    "o jogo anda depressa demais acima de 30 FPS.");

REXCVAR_DEFINE_BOOL(skip_cache_flush, true, "MCLA",
                    "Salta o ciclo de dcbf/dcbst do jogo (sub_821D5510). No x86_64 as "
                    "caches sao coerentes e o ciclo nao faz nada de util, mas custa "
                    "milhares de chamadas por segundo. A barreira de memoria e mantida.");

REXCVAR_DEFINE_BOOL(log_fps, false, "MCLA",
                    "Escreve no log, uma vez por segundo, os frames desse segundo e o "
                    "tempo do pior frame. Serve para comparar afinacoes sem depender de "
                    "ler o contador no ecra.");

REXCVAR_DEFINE_INT32(max_frame_ms, 100, "MCLA",
                     "Teto, em milissegundos, para o tempo que UM frame pode "
                     "fazer avancar o relogio do jogo. Impede que uma paragem "
                     "de streaming empurre um delta enorme para a fisica e para "
                     "o audio. 100 ms e o mesmo teto que o motor ja aplica ao "
                     "delta ([r3+0x24] = 0.1).");

namespace {

// Ticks do relogio do CONVIDADO correspondentes ao teto. A frequencia e
// 49.875.000 Hz neste jogo, mas nao vale a pena fixa-la aqui: o SDK sabe-a.
uint64_t MaxFrameTicks() {
  static uint64_t cached = 0;
  static int32_t cached_ms = -1;
  const int32_t ms = REXCVAR_GET(max_frame_ms);
  if (ms != cached_ms) {
    const uint64_t hz = rex::chrono::Clock::guest_tick_frequency();
    cached = (hz * uint64_t(ms < 1 ? 1 : ms)) / 1000ull;
    cached_ms = ms;
    REXLOG_INFO("MCLA: teto de frame = {} ms ({} ticks a {} Hz)", ms, cached, hz);
  }
  return cached;
}

}  // namespace

namespace {
// Ligada entre o "cutscene selected" e o "cutscene finishing"/"skipping" do
// mcCineScript. Escrita nas threads do jogo, lida no hook do temporizador.
std::atomic<bool> g_em_cutscene{false};
std::atomic<int64_t> g_cutscene_desde{0};  // segundos desde o arranque

// SEM ECRA DE CARREGAMENTO, e fica escrito para nao se repetir a tentativa:
// 0x8286D810 parecia a bandeira certa (sub_822C2EE0 escreve-lhe um objeto ou
// zero, e logo a seguir consulta a opcao `noloadmovie`, que e o filme do ecra
// de carregamento), mas medido em jogo ele passa a diferente de zero UMA vez no
// arranque e nunca mais volta a zero: e o singleton do gestor, nao o estado do
// ecra. Tambem nao serviram: o campo +0xF34 do objeto de cine (sempre ligado,
// tanto no atract como a conduzir), nem contar chamadas dos hooks que ja havia
// (passo fixo e composite de DoF disparam em todos os frames das duas fases).
}  // namespace

REXCVAR_DEFINE_BOOL(cine_fps_lock, true, "MCLA",
                    "Trava as cutscenes a 30 FPS, que e o ritmo para que foram feitas. "
                    "Nao mexe no limite do jogo a conduzir.");

REXCVAR_DEFINE_INT32(fps_limit, 0, "MCLA",
                     "Teto de frames por segundo: 0 = sem limite, ou 30 / 60 / 120. O SDK "
                     "nao traz limitador, e sem um (nem vsync) o ritmo e irregular por "
                     "construcao quando a GPU esta saturada.");

namespace {

// Trava o frame ate ao instante certo. Corre no hook do temporizador, uma vez
// por frame de JOGO -- por isso limita a simulacao, que e o que se sente, e nao
// so as apresentacoes.
//
// Dorme quase tudo e gira nos ultimos 1,5 ms: o Sleep do Windows tem 1 ms de
// granularidade (ja pedimos timeBeginPeriod(1) no MclaApp) mas acorda tarde com
// frequencia, e um limite de 60 que acorde a 16,9 ms em vez de 16,7 da um
// engasgo visivel a cada poucos frames.
void TravarFrame() {
  int32_t limite = REXCVAR_GET(fps_limit);
  bool trinta = false;
  if (REXCVAR_GET(cine_fps_lock)) {
    if (g_em_cutscene.load(std::memory_order_relaxed)) {
      // Rede de seguranca: se o "finishing" alguma vez nao chegar, o jogo nao
      // pode ficar preso aos 30 para sempre.
      const int64_t agora = int64_t(std::chrono::duration_cast<std::chrono::seconds>(
                                        std::chrono::steady_clock::now().time_since_epoch())
                                        .count());
      if (agora - g_cutscene_desde.load(std::memory_order_relaxed) > 600) {
        g_em_cutscene.store(false, std::memory_order_relaxed);
        REXLOG_WARN("MCLA: cutscene ha mais de 10 minutos sem fim -- a largar o travao");
      } else {
        trinta = true;
      }
    }
  }
  if (trinta) {
    // As cutscenes foram animadas a 30; deixa-las correr a 100 nao as torna
    // mais suaves, so gasta GPU e desalinha o audio com a animacao.
    limite = (limite > 0) ? std::min(limite, 30) : 30;
  }
  if (limite <= 0) {
    return;
  }
  using clock = std::chrono::steady_clock;
  static clock::time_point proximo{};
  static int32_t ultimo_limite = 0;
  if (limite != ultimo_limite) {
    proximo = clock::time_point{};  // recomeca a cadencia quando o limite muda
    ultimo_limite = limite;
  }
  const auto periodo = std::chrono::duration_cast<clock::duration>(
      std::chrono::duration<double>(1.0 / double(limite)));

  const auto agora = clock::now();
  if (proximo == clock::time_point{} || agora > proximo + periodo * 4) {
    // Primeira passagem, ou vinhamos de uma pausa longa (carregamento): nao
    // vale a pena recuperar o atraso, so alinhar a partir de agora.
    proximo = agora + periodo;
    return;
  }

  const auto fiar = std::chrono::milliseconds(1);
  while (true) {
    const auto restante = proximo - clock::now();
    if (restante <= clock::duration::zero()) {
      break;
    }
    if (restante > fiar + std::chrono::microseconds(500)) {
      std::this_thread::sleep_for(restante - fiar);
    } else {
      std::this_thread::yield();
    }
  }
  proximo += periodo;
}

}  // namespace

// ---------------------------------------------------------------------------
// Opcoes de programador do proprio jogo
// ---------------------------------------------------------------------------
//
// O MCLA traz 540 opcoes de linha de comando, registadas por sub_821C06C8 a
// partir dos stubs em 0x827A76E0..0x827B8598. O registador constroi um no:
//
//     no+0x00  nome
//     no+0x04  ponteiro para o TEXTO do argumento   <- e aqui que se mexe
//     no+0x08  valor por omissao
//     no+0x10  tipo
//
// no+0x04 NAO e o valor da opcao: e o ponteiro para o texto que veio na linha
// de comando. Os getters (0x821C0750 para inteiros, 0x821C07C0 para floats)
// fazem atoi/atof desse texto e devolvem "nao definida" quando o ponteiro e
// zero. As opcoes booleanas nem chegam a ler o texto -- so testam se o ponteiro
// e diferente de zero, e e por isso que escrever 1 la funciona nelas. Nas
// numericas e preciso um texto a serio em memoria do convidado.
//
// E SO METADE DELAS FAZ ALGUMA COISA. Das 540, apenas 330 tem uma instrucao que
// lhes toque fora do stub de registo; as restantes ficaram na build retail como
// entradas mortas. `notraffic`, `nopeds` e `notreeshadows` sao tres dessas --
// escreviam-se, reliam-se com o valor certo, e nao mudavam nada no ecra. Para
// saber quais e que valem:
//
//     python tools/dev_options.py ../extracted/default.xex --vivas
//
// So opcoes dessa lista entram na tabela aqui em baixo.
//
// QUANDO E QUE PEGAM: as de render (sombras, particulas, desfoque) sao lidas a
// cada frame e mudam na hora. As do mundo (transito, peoes, arvores) sao lidas
// quando a cidade carrega, e por isso so valem no arranque seguinte -- daqui o
// hook MclaDevOptionRegistered, que escreve no momento do registo, antes de o
// jogo processar a linha de comando.

REXCVAR_DEFINE_BOOL(all_shadows, true, "MCLA",
                    "Sombras em geral (opcao 'noshadows' do jogo). Desligado corta a "
                    "maior fatia de largura de banda de resolve -- as quatro cascatas de "
                    "640x640 sao ~21% do total -- ao preco de a cena ficar sem sombras.");

REXCVAR_DEFINE_BOOL(race_shadows, true, "MCLA",
                    "Sombras durante as corridas (opcao 'noraceshadows').");

REXCVAR_DEFINE_BOOL(fast_vehicle_shadows, false, "MCLA",
                    "Sombras dos veiculos em modo rapido (opcao 'fastVehShadows').");

REXCVAR_DEFINE_BOOL(particles, true, "MCLA",
                    "Particulas (opcao 'noparticles').");

REXCVAR_DEFINE_BOOL(motion_blur, true, "MCLA",
                    "Desfoque de movimento: o rasto que fica ao acelerar (opcao "
                    "'nomotionblur' do jogo).");

REXCVAR_DEFINE_BOOL(dof_blur, true, "MCLA",
                    "Desfoque de profundidade da camara: o borrao a volta do carro e ao "
                    "longe. Nao ha opcao do jogo para isto -- faz-se pelo hook do "
                    "composite, que zera o vetor de circulo-de-confusao.");

REXCVAR_DEFINE_BOOL(fs_blur, true, "MCLA",
                    "Desfoque de ecra inteiro, usado nas transicoes e no menu de pausa "
                    "(opcao 'nofsblur').");

REXCVAR_DEFINE_BOOL(traffic, true, "MCLA",
                    "Transito ambiente (opcoes 'noautomatictraffic' e "
                    "'notriggeredtraffic'). Desligado esvazia as ruas e alivia o CPU. "
                    "So vale no arranque seguinte.");

REXCVAR_DEFINE_BOOL(traffic_clearing, true, "MCLA",
                    "Limpeza de transito a frente do jogador (opcao 'notrafficclearing').");

REXCVAR_DEFINE_BOOL(pedestrians, true, "MCLA",
                    "Peoes parados nos passeios (opcao 'nohangoutpeds'). E a unica opcao "
                    "de peoes que a build retail ainda le. So vale no arranque seguinte.");

REXCVAR_DEFINE_BOOL(car_drivers, true, "MCLA",
                    "Condutores dentro dos carros ambiente (opcao 'nocardrivers'). "
                    "So vale no arranque seguinte.");

REXCVAR_DEFINE_BOOL(trees, true, "MCLA",
                    "Arvores (opcao 'notrees'). So vale no arranque seguinte.");

REXCVAR_DEFINE_BOOL(props, true, "MCLA",
                    "Objetos de rua: caixotes, bancos, sinais (opcao 'noprops'). "
                    "So vale no arranque seguinte.");

REXCVAR_DEFINE_INT32(road_density, -1, "MCLA",
                     "Densidade de transito nas estradas (opcao 'globalroaddensity'). "
                     "-1 deixa o jogo decidir zona a zona, que e o normal; 0 ou mais "
                     "forca o mesmo valor em todo o lado. So vale no arranque seguinte.");

REXCVAR_DEFINE_INT32(draw_distance, 0, "MCLA",
                     "Distancia de desenho em unidades do jogo (opcao 'drawdistance'). "
                     "0 mantem o valor de fabrica, 12500. Baixar corta geometria ao "
                     "longe. So vale no arranque seguinte.");

namespace {

struct OpcaoJogo {
  const char* nome;
  uint32_t endereco;  // no+4, de tools/dev_options.py
  // Texto do argumento, ou vazio para a opcao ficar desligada -- escreve-se 0
  // no ponteiro, que e como o jogo representa "nao veio na linha de comando".
  std::string (*argumento)();
};

// Para as opcoes que sao so um interruptor: o jogo nunca chega a ler o texto,
// so testa o ponteiro, mas escreve-se "1" na mesma para o log ficar legivel.
std::string LigadoSe(bool condicao) {
  return condicao ? std::string("1") : std::string();
}

const OpcaoJogo kOpcoes[] = {
    // Render: lidas a cada frame, mudam na hora.
    {"noshadows", 0x8287E084, [] { return LigadoSe(!REXCVAR_GET(all_shadows)); }},
    {"noraceshadows", 0x8288B9C8, [] { return LigadoSe(!REXCVAR_GET(race_shadows)); }},
    {"fastVehShadows", 0x8288DD34, [] { return LigadoSe(REXCVAR_GET(fast_vehicle_shadows)); }},
    {"noparticles", 0x8287E1C8, [] { return LigadoSe(!REXCVAR_GET(particles)); }},
    {"nomotionblur", 0x8288BA98, [] { return LigadoSe(!REXCVAR_GET(motion_blur)); }},
    {"nofsblur", 0x8288BA84, [] { return LigadoSe(!REXCVAR_GET(fs_blur)); }},

    // Mundo: lidas quando a cidade carrega.
    {"noautomatictraffic", 0x828CC984, [] { return LigadoSe(!REXCVAR_GET(traffic)); }},
    {"notriggeredtraffic", 0x828CCABC, [] { return LigadoSe(!REXCVAR_GET(traffic)); }},
    {"notrafficclearing", 0x828CCAD0, [] { return LigadoSe(!REXCVAR_GET(traffic_clearing)); }},
    {"nohangoutpeds", 0x828CD484, [] { return LigadoSe(!REXCVAR_GET(pedestrians)); }},
    {"nocardrivers", 0x82874530, [] { return LigadoSe(!REXCVAR_GET(car_drivers)); }},
    {"notrees", 0x8288D0F0, [] { return LigadoSe(!REXCVAR_GET(trees)); }},
    {"noprops", 0x828CCB0C, [] { return LigadoSe(!REXCVAR_GET(props)); }},
    {"globalroaddensity", 0x8288E7B8,
     [] {
       const int32_t v = REXCVAR_GET(road_density);
       return v < 0 ? std::string() : std::to_string(v);
     }},
    {"drawdistance", 0x8287952C,
     [] {
       const int32_t v = REXCVAR_GET(draw_distance);
       return v <= 0 ? std::string() : std::to_string(v);
     }},
};

constexpr size_t kNumOpcoes = sizeof(kOpcoes) / sizeof(kOpcoes[0]);

// Um buffer por opcao, na heap do sistema do convidado, onde vive o texto do
// argumento. Aloca-se a pedido e reaproveita-se: o ponteiro que fica no no tem
// de continuar valido enquanto o jogo correr.
uint32_t BufferDoArgumento(size_t indice) {
  static uint32_t enderecos[kNumOpcoes] = {};
  if (enderecos[indice]) {
    return enderecos[indice];
  }
  auto* runtime = rex::Runtime::instance();
  if (!runtime || !runtime->memory()) {
    return 0;
  }
  enderecos[indice] = runtime->memory()->SystemHeapAlloc(32, 4);
  return enderecos[indice];
}

// Escreve uma opcao. Texto vazio poe o ponteiro a zero (opcao ausente); com
// texto, copia-o para o buffer do convidado e poe la o endereco.
void EscreverOpcao(uint8_t* base, size_t indice, const std::string& texto) {
  const uint32_t destino = kOpcoes[indice].endereco;
  if (texto.empty()) {
    REX_STORE_U32(destino, 0u);
    return;
  }
  const uint32_t buffer = BufferDoArgumento(indice);
  if (!buffer) {
    REXLOG_WARN("MCLA: sem memoria para o argumento de '{}'", kOpcoes[indice].nome);
    return;
  }
  const size_t n = std::min(texto.size(), size_t(31));
  for (size_t i = 0; i < n; ++i) {
    base[buffer + i] = uint8_t(texto[i]);
  }
  base[buffer + n] = 0;
  REX_STORE_U32(destino, buffer);
}

// Reescreve as opcoes quando alguma muda. Corre no hook de frame, e serve as
// que o jogo rele a cada frame; as do mundo ja foram postas no registo.
void AplicarOpcoesJogo() {
  static std::string ultimo[kNumOpcoes];
  static bool primeira = true;

  std::string agora[kNumOpcoes];
  bool mudou = primeira;
  for (size_t i = 0; i < kNumOpcoes; ++i) {
    agora[i] = kOpcoes[i].argumento();
    if (agora[i] != ultimo[i]) {
      mudou = true;
    }
  }
  if (!mudou) {
    return;
  }
  auto* runtime = rex::Runtime::instance();
  uint8_t* base = runtime ? runtime->virtual_membase() : nullptr;
  if (!base) {
    return;
  }
  for (size_t i = 0; i < kNumOpcoes; ++i) {
    if (primeira || agora[i] != ultimo[i]) {
      EscreverOpcao(base, i, agora[i]);
    }
    ultimo[i] = agora[i];
  }
  primeira = false;
}

}  // namespace

namespace {


// Um contador por sitio de emissao de desenho. Sao somas atomicas simples:
// a estes ritmos (mais de 100 mil por segundo) qualquer coisa mais cara
// falsearia a propria medicao.
std::atomic<uint32_t> g_desenhos[14];

// Contador de frames para o cvar log_fps. Corre no hook do temporizador, que
// dispara uma vez por frame -- por isso conta frames do JOGO, nao do host.
void TickFpsLog() {
  // O monitor (F2) precisa do intervalo de cada quadro, esteja o log_fps
  // ligado ou nao -- por isso a medicao do tempo vem antes do desvio.
  if (!REXCVAR_GET(log_fps) && !mcla::monitor::Visivel() &&
      !rex::cvar::GetFlagByName("estado_nativo_log").starts_with("t")) {
    return;
  }
  static std::chrono::steady_clock::time_point janela = std::chrono::steady_clock::now();
  static std::chrono::steady_clock::time_point ultimo = janela;
  static uint32_t frames = 0;
  static double pior_ms = 0.0;

  const auto agora = std::chrono::steady_clock::now();
  const double ms = std::chrono::duration<double, std::milli>(agora - ultimo).count();
  ultimo = agora;
  mcla::monitor::FecharQuadro(ms);
  mcla::nativo::FecharQuadro();
  if (ms > pior_ms) {
    pior_ms = ms;
  }
  ++frames;

  const double decorrido = std::chrono::duration<double>(agora - janela).count();
  if (decorrido >= 1.0) {
    REXLOG_INFO("MCLA: fps={:.1f} pior_frame={:.1f}ms", frames / decorrido, pior_ms);
    {
      uint32_t d[14];
      uint32_t soma = 0;
      for (int i = 0; i < 14; ++i) {
        d[i] = g_desenhos[i].exchange(0);
        soma += d[i];
      }
      REXLOG_INFO("MCLA: desenhos/s total={}  D={} E={} G={} I={} J={} K={} L={} M={} N={}",
                  soma, d[3], d[4], d[6], d[8], d[9], d[10], d[11], d[12], d[13]);
    }
    janela = agora;
    frames = 0;
    pior_ms = 0.0;
  }
}

}  // namespace

void MclaFrameDeltaClamp(PPCRegister& r8) {
  TravarFrame();
  mcla::native_gfx::Tick();
  TickFpsLog();
  AplicarOpcoesJogo();
  // Sem gate no real_frame_delta de proposito: desligar a correcao do delta
  // nao deve tirar a protecao contra picos. A 30 Hz isto nunca dispara.
  const uint64_t cap = MaxFrameTicks();
  if (r8.u64 > cap) {
    r8.u64 = cap;
  }
}

bool MclaUseRealDelta() {
  return REXCVAR_GET(real_frame_delta);
}

bool MclaFlushDataCache() {
  if (!REXCVAR_GET(skip_cache_flush)) {
    return false;  // deixa o ciclo original correr
  }
  // A barreira fica: o ciclo tambem e um ponto de publicacao, e o descodificador
  // XMA e o worker de audio correm noutras threads do host.
  std::atomic_thread_fence(std::memory_order_seq_cst);
  return true;
}

void MclaFixedStepPath(PPCRegister& r3, PPCRegister& f11) {
  if (!REXCVAR_GET(real_frame_delta)) {
    return;
  }
  auto* base = rex::Runtime::instance()->virtual_membase();
  if (!base) {
    return;
  }
  // [r3+0x58] e o delta medido SEM escala de tempo, gravado em 0x821BDAF8.
  // O REX_LOAD_U32 e a mesma macro que o codigo gerado usa para um lfs: le
  // big-endian da memoria do convidado. Precisa do 'base' em ambito.
  PPCRegister temp;
  temp.u32 = REX_LOAD_U32(r3.u32 + 0x58);
  f11.f64 = double(temp.f32);
}

// ---------------------------------------------------------------------------
// Opcoes graficas e densidade do mundo
// ---------------------------------------------------------------------------

REXCVAR_DEFINE_BOOL(msaa, true, "MCLA",
                    "MSAA do jogo (2 amostras). Desligado tira serrilhado ao custo de "
                    "imagem mais dura, mas alivia a emulacao de EDRAM.");

REXCVAR_DEFINE_BOOL(foliage_shadows, true, "MCLA",
                    "Sombras projetadas por arvores e folhagem.");



namespace {

// Diagnostico: diz uma vez por hook que ele chegou a disparar. Sem isto nao se
// distingue "o hook nao faz efeito" de "o hook nunca e chamado".
void PrimeiraVez(const char* nome) {
  static std::mutex m;
  static std::vector<const char*> vistos;
  std::lock_guard<std::mutex> lock(m);
  for (const char* v : vistos) {
    if (v == nome) {
      return;
    }
  }
  vistos.push_back(nome);
  REXLOG_INFO("MCLA: hook {} disparou pela primeira vez", nome);
}

}  // namespace

bool MclaMotionBlurA(PPCRegister& r3) {
  PrimeiraVez("MotionBlur");
  if (REXCVAR_GET(motion_blur)) {
    return false;  // deixa a chamada original correr
  }
  r3.u64 = 0;
  return true;
}

bool MclaMotionBlurB(PPCRegister& r3) {
  return MclaMotionBlurA(r3);
}

void MclaMsaaSamples(PPCRegister& r11) {
  PrimeiraVez("MsaaSamples");
  if (!REXCVAR_GET(msaa)) {
    r11.u64 = 1;
  }
}

bool MclaFoliageShadows() {
  PrimeiraVez("FoliageShadows");
  return !REXCVAR_GET(foliage_shadows);
}

void MclaCutsceneComecou() {
  g_cutscene_desde.store(int64_t(std::chrono::duration_cast<std::chrono::seconds>(
                                     std::chrono::steady_clock::now().time_since_epoch())
                                     .count()),
                         std::memory_order_relaxed);
  g_em_cutscene.store(true, std::memory_order_relaxed);
  REXLOG_INFO("MCLA: cutscene a comecar");
}

void MclaCutsceneAcabou() {
  g_em_cutscene.store(false, std::memory_order_relaxed);
  REXLOG_INFO("MCLA: cutscene a acabar");
}

void MclaCutsceneSaltada() {
  g_em_cutscene.store(false, std::memory_order_relaxed);
  REXLOG_INFO("MCLA: cutscene saltada");
}




void MclaDrawA() { g_desenhos[0].fetch_add(1, std::memory_order_relaxed); }
void MclaDrawB() { g_desenhos[1].fetch_add(1, std::memory_order_relaxed); }
void MclaDrawC() { g_desenhos[2].fetch_add(1, std::memory_order_relaxed); }
void MclaDrawD() { g_desenhos[3].fetch_add(1, std::memory_order_relaxed); }
void MclaDrawE() { g_desenhos[4].fetch_add(1, std::memory_order_relaxed); }
void MclaDrawF() { g_desenhos[5].fetch_add(1, std::memory_order_relaxed); }
void MclaDrawG() { g_desenhos[6].fetch_add(1, std::memory_order_relaxed); }
void MclaDrawH() { g_desenhos[7].fetch_add(1, std::memory_order_relaxed); }
void MclaDrawI() { g_desenhos[8].fetch_add(1, std::memory_order_relaxed); }
void MclaDrawJ() { g_desenhos[9].fetch_add(1, std::memory_order_relaxed); }
void MclaDrawK() { g_desenhos[10].fetch_add(1, std::memory_order_relaxed); }
void MclaDrawL() { g_desenhos[11].fetch_add(1, std::memory_order_relaxed); }
void MclaDrawM() { g_desenhos[12].fetch_add(1, std::memory_order_relaxed); }
void MclaDrawN() { g_desenhos[13].fetch_add(1, std::memory_order_relaxed); }

void MclaDrawArgs(PPCRegister& r3, PPCRegister& r4, PPCRegister& r5, PPCRegister& r6,
                  PPCRegister& r7) {
  // r3 e o contexto de comandos (constante), r4..r6 sao constantes e r7 varia
  // com o desenho.
  (void)r3;
  (void)r4;
  (void)r5;
  (void)r6;
  mcla::nativo::Desenho(r7.u32);

  // MODO SOMBRA: le o estado do desenho pelo espelho do jogo e escreve-o. Nao
  // muda nada no que e desenhado -- serve para comparar com o que o emulador
  // decodifica pelo caminho dos pacotes. So se troca o caminho quando os dois
  // concordarem.
  static std::once_flag uma_vez;
  if (rex::chrono::Clock::QueryHostUptimeMillis() > 75000 && r3.u32) {
    std::call_once(uma_vez, [&]() {
      const mcla::estado::Desenho d = mcla::estado::Ler(r3.u32);
      char texto[512];
      mcla::estado::EmTexto(d, texto, sizeof(texto));
      REXLOG_INFO("MCLA: sombra {}", texto);
    });
  }
}

void MclaEstado(PPCRegister& r3, PPCRegister& r4, PPCRegister& r5, PPCRegister& r6,
                PPCRegister& r7) {
  // Decifrado por histograma: r6 e r7 sao dimensoes (1280x720, 640x360,
  // 320x180, 512x256) -- a cadeia de render targets do pos-processamento.
  (void)r3;
  (void)r5;
  mcla::nativo::Superficie(r4.u32, r6.u32, r7.u32);
}

void MclaFlushEstado(PPCRegister& r3, PPCRegister& r4) {
  // r4 e uma mascara de estado sujo: 41 combinacoes vistas, das quais 0x80000
  // e 0x1A0000 sao 86% das chamadas.
  (void)r3;
  mcla::nativo::DescargaDeEstado(r4.u32);
}

void MclaConstShader(PPCRegister& r3, PPCRegister& r4, PPCRegister& r5, PPCRegister& r6,
                     PPCRegister& r7) {
  // r5 aponta para o bloco de dados (heap do convidado). Raro: ~38 por quadro.
  (void)r3;
  (void)r6;
  (void)r7;
  mcla::nativo::Constantes(r4.u32, r5.u32);
}

void MclaDevOptionRegistered(PPCRegister& r3) {
  // Chamado no `blr` de sub_821C06C8, com o no ja construido e ainda por ler.
  // E o unico ponto que esta depois de o registador zerar o no+4 e antes de o
  // jogo processar a linha de comando -- escrever aqui e o mesmo que ter posto
  // a opcao no atalho do executavel.
  auto* runtime = rex::Runtime::instance();
  uint8_t* base = runtime ? runtime->virtual_membase() : nullptr;
  if (!base || !r3.u32) {
    return;
  }
  const uint32_t valor_addr = r3.u32 + 4;
  for (size_t i = 0; i < kNumOpcoes; ++i) {
    if (kOpcoes[i].endereco != valor_addr) {
      continue;
    }
    const std::string texto = kOpcoes[i].argumento();
    if (texto.empty()) {
      return;  // o registador ja a deixou a zero
    }
    EscreverOpcao(base, i, texto);
    REXLOG_INFO("MCLA: opcao '{}' = '{}' posta no registo", kOpcoes[i].nome, texto);
    return;
  }
}

void MclaDofComposite(PPCRegister& r3) {
  PrimeiraVez("DofComposite");
  if (REXCVAR_GET(dof_blur)) {
    return;
  }
  auto* runtime = rex::Runtime::instance();
  uint8_t* base = runtime ? runtime->virtual_membase() : nullptr;
  if (!base || !r3.u32) {
    return;
  }
  // +0xF0 e um vetor de 4 floats (mcDofObject::coc_vector), entregue a um
  // setter de parametros de shader com `addi rN, rBase, 0xF0`.
  static int relatados = 0;
  if (relatados < 3) {
    ++relatados;
    PPCRegister v0, v1, v2, v3;
    v0.u32 = REX_LOAD_U32(r3.u32 + 0xF0);
    v1.u32 = REX_LOAD_U32(r3.u32 + 0xF4);
    v2.u32 = REX_LOAD_U32(r3.u32 + 0xF8);
    v3.u32 = REX_LOAD_U32(r3.u32 + 0xFC);
    REXLOG_INFO("MCLA: dof 0x{:08X} +0xF0 = {:.4f} {:.4f} {:.4f} {:.4f}", r3.u32, v0.f32,
                v1.f32, v2.f32, v3.f32);
  }
  // Medido: o vetor traz coisas como (520.99, 1139.95, 0.77, 1.0) e
  // (800.0, 3000.0, 1.0, 1.0) -- ou seja distancias de foco perto/longe e um
  // fator. Zerar tudo poe o foco a zero, o que BORRA tudo em vez de desligar.
  //
  // Empurrar as distancias para muito longe deixa a cena inteira dentro do
  // intervalo de foco, que e como se desliga isto sem tocar no resto.
  PPCRegister longe;
  longe.f32 = 1.0e9f;
  REX_STORE_U32(r3.u32 + 0xF0, longe.u32);      // perto
  REX_STORE_U32(r3.u32 + 0xF4, longe.u32);      // longe
  PPCRegister zero;
  zero.f32 = 0.0f;
  REX_STORE_U32(r3.u32 + 0xF8, zero.u32);       // fator/intensidade
}

