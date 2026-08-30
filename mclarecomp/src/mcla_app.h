// Midnight Club: Los Angeles -- aplicacao
//
// Ver rex_app.h para a lista completa de hooks virtuais.

#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <unordered_map>

#include <rex/filesystem/vfs.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>
#include <rex/system/function_dispatcher.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/window.h>

#include <imgui.h>

#include "mcla_monitor.h"
#include "mcla_settings.h"

#include <chrono>

#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>  // CommandLineToArgvW
#include <timeapi.h>
#endif

class MclaApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext& ctx) {
    // No 0.9.0 o codegen emite o simbolo SEM prefixo do projeto
    // (PPCImageConfig); o ramo 0.8.x emitia-o como mcla_PPCImageConfig.
    // Confirma em generated/default/mcla_init.h se mudares de ramo.
    return std::unique_ptr<MclaApp>(new MclaApp(ctx, "mclarecomp", PPCImageConfig));
  }

  // Por omissao o SDK monta o titulo como GetName() + o carimbo de build, e a
  // janela ficava "mclarecomp [rexglue-v0.9.0...]". O GetWindowTitle() virtual
  // foi acrescentado ao SDK para isto -- ver rexglue-sdk.patch.
  //
  // Atencao ao nome passado ao construtor: e ele que da nome a pasta de logs.
  std::string GetWindowTitle() const override { return "Midnight Club L.A RECOMP"; }

  // --- Ritmo de frames ----------------------------------------------------
  //
  // Por omissao o temporizador do Windows tem granularidade de ~15,6 ms, e os
  // tempos de frame ficam presos a essa grelha (1/64 s): um frame que passe o
  // quantum por 1 ms espera outros 15,6 ms inteiros. Custa suavidade E debito.
  //
  // timeBeginPeriod(1) sozinho nao chega -- entrega o ritmo ao vsync real. E
  // preciso o par com vsync = false, que esta no config de fabrica.
  // (Medido pelo LARecomp: 95% -> 34% dos frames na grelha, +30% de debito.)
  void OnPostSetup() override {
#if defined(_WIN32)
    if (timeBeginPeriod(1) == TIMERR_NOERROR) {
      timer_period_set_ = true;
      REXLOG_INFO("MCLA: resolucao do temporizador do Windows posta a 1 ms");
    } else {
      REXLOG_WARN("MCLA: timeBeginPeriod(1) falhou; o ritmo de frames vai "
                  "ficar preso a grelha de 15,6 ms");
    }
#endif
    MapDevDrive();
    InstallStubSafetyNet();
  }

  // --- a linha de comandos tem de ganhar ao ficheiro -----------------------
  //
  // O SDK faz cvar::Init(argc, argv) e SO DEPOIS LoadConfig(config_path), por
  // isso o ficheiro sobrepoe-se ao que se passa em `--flag=valor` -- ao
  // contrario do que qualquer pessoa espera, e o que torna impossivel testar
  // uma afinacao sem editar o toml. Aqui reaplica-se a linha de comandos, que
  // e o ultimo a falar.
  //
  // OnPreSetup corre depois do LoadConfig (rex_app.cpp: OnConfigurePaths ->
  // LoadConfig -> ... -> SetupPresentation -> OnPreSetup), que e o que faz isto
  // funcionar.
  void OnPreSetup(rex::RuntimeConfig& config) override {
    (void)config;
#if defined(_WIN32)
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) {
      return;
    }
    for (int i = 1; i < argc; ++i) {
      std::wstring arg(argv[i]);
      if (arg.rfind(L"--", 0) != 0) {
        continue;
      }
      arg.erase(0, 2);
      std::wstring nome, valor;
      const size_t igual = arg.find(L'=');
      if (igual != std::wstring::npos) {
        nome = arg.substr(0, igual);
        valor = arg.substr(igual + 1);
      } else if (i + 1 < argc && argv[i + 1][0] != L'-') {
        nome = arg;
        valor = argv[++i];
      } else {
        nome = arg;
        valor = L"true";  // "--flag" sozinho e um booleano
      }
      const std::string nome8(nome.begin(), nome.end());
      const std::string valor8(valor.begin(), valor.end());
      if (rex::cvar::SetFlagByName(nome8, valor8)) {
        REXLOG_INFO("MCLA: linha de comandos: {} = {}", nome8, valor8);
      }
    }
    LocalFree(argv);
#endif
  }

  // A fonte do SDK e uma bitmap de 10 px, dura de ler num menu com texto de
  // ajuda. Carrega-se uma do sistema em 17 px so para o nosso menu -- fica
  // depois da do SDK no atlas, por isso nao substitui nada: o menu escolhe-a
  // com PushFont. Se nenhuma existir, g_mcla_menu_font fica nula e o menu usa
  // a do SDK na mesma.
  void OnConfigureFonts(ImFontAtlas* atlas) override {
    if (!atlas) {
      return;
    }
    // Raw strings de proposito: "C:\Windows\..." num literal normal e um
    // escape invalido, e o clang come as barras (ja aconteceu neste ficheiro
    // com o symlink do t:).
    for (const char* path : {R"(C:\Windows\Fonts\segoeui.ttf)",
                             R"(C:\Windows\Fonts\tahoma.ttf)",
                             R"(C:\Windows\Fonts\arial.ttf)"}) {
      std::error_code ec;
      if (!std::filesystem::exists(path, ec)) {
        continue;
      }
      ImFontConfig cfg;
      cfg.OversampleH = 1;
      cfg.OversampleV = 1;
      // 0x20-0xFF cobre o portugues todo (Latin-1).
      static const ImWchar ranges[] = {0x0020, 0x00FF, 0};
      g_mcla_menu_font = atlas->AddFontFromFileTTF(path, 44.0f, &cfg, ranges);
      if (g_mcla_menu_font) {
        REXLOG_INFO("MCLA: fonte do menu: {}", path);
        return;
      }
    }
    REXLOG_WARN("MCLA: sem fonte do sistema; o menu usa a do SDK");
  }

  // --- menu de definicoes (F1) ---------------------------------------------
  //
  // O SDK ja poe um overlay em F4, mas e um navegador de TODOS os cvars, em
  // ingles e com nomes internos: serve para depurar, nao para jogar. Este
  // mostra so o que interessa neste jogo. Ver src/mcla_settings.cpp.
  //
  // Teclas ja tomadas pelo SDK: F3 estatisticas, F4 definicoes cruas,
  // F7 achievements, F9 teclado-como-comando, ` consola.
  void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {
    rex::ui::RegisterBind("bind_mcla_settings", "F1", "Menu de definicoes do jogo",
                          [this, drawer] {
                            if (settings_menu_) {
                              // O dialogo apaga-se a si proprio e poe o nosso
                              // ponteiro a nullptr (ver mcla_settings.h).
                              settings_menu_->RequestClose();
                            } else {
                              settings_menu_ = new MclaSettingsDialog(
                                  drawer, config_path_, &settings_menu_,
                                  [this](bool aberto) { SetCursorForMenu(aberto); });
                            }
                          });
    // Monitor de desempenho. F2 estava livre (F3 e F4 sao do SDK).
    mcla::monitor::Criar(drawer);
    rex::ui::RegisterBind("bind_mcla_monitor", "F2", "Monitor de desempenho",
                          [] { mcla::monitor::Alternar(); });
    REXLOG_INFO("MCLA: menu de definicoes em F1, monitor de desempenho em F2");
  }

  // O driver de teclado/rato esconde o cursor enquanto captura, e ao largar
  // repoe o estado que encontrou -- que ja era escondido, por isso o cursor
  // nunca reaparecia sozinho com o menu aberto. Aqui forca-se.
  void SetCursorForMenu(bool aberto) {
    if (auto* w = window()) {
      w->SetCursorVisibility(aberto ? rex::ui::Window::CursorVisibility::kVisible
                                    : rex::ui::Window::CursorVisibility::kAutoHidden);
    }
  }

  // --- t: o disco de desenvolvimento ---------------------------------------
  //
  // O jogo pede caminhos como t:\mc4rt\city\*.loc, que so existiam nas
  // maquinas da Rockstar. Sem o dispositivo registado, o VFS responde
  // "device not found" -- um erro diferente de "ficheiro nao existe", e ha
  // codigo que trata os dois de maneira diferente. Aponta-se o t: para a mesma
  // particao do disco: os ficheiros continuam a nao existir, mas agora falham
  // pela razao certa.
  void MapDevDrive() {
    auto* rt = rex::Runtime::instance();
    auto* fs = rt ? rt->file_system() : nullptr;
    if (fs && fs->RegisterSymbolicLink("t:", R"(\Device\Harddisk0\Partition1)")) {
      REXLOG_INFO("MCLA: t: apontado a particao do disco");
    }
  }

  // --- rede de seguranca para chamadas indiretas nao mapeadas --------------
  //
  // Uma chamada por ponteiro para um endereco que o codegen nao emitiu mata o
  // processo:
  //     [FATAL] Call to invalid or unregistered function at guest address 0x...
  // Foi assim que morreram os dois primeiros arranques deste projeto. As
  // ferramentas (find_orphans, find_gaps) reduzem muito o numero de buracos,
  // mas nao ha garantia de os apanhar todos -- so se descobre o que falta
  // quando o jogo la bate, e ai ja e tarde.
  //
  // Isto preenche TODOS os enderecos ainda vazios da regiao de codigo com um
  // no-op que regista o sitio. O jogo passa a continuar (possivelmente com
  // comportamento errado nesse caminho) em vez de morrer, e o stubs.txt diz
  // exatamente que enderecos acrescentar aos hints.
  //
  // Ideia tirada do LARecomp (larecomp_app.h). Custa ~0,4 s no arranque.
  void InstallStubSafetyNet() {
#if defined(REX_CODE_BASE) && defined(REX_CODE_SIZE)
    auto* rt = rex::Runtime::instance();
    auto* fd = rt ? rt->function_dispatcher() : nullptr;
    if (!fd) {
      REXLOG_WARN("MCLA: sem function_dispatcher; rede de stubs nao instalada");
      return;
    }
    const auto t0 = std::chrono::steady_clock::now();
    uint32_t stubbed = 0;
    for (uint64_t addr = REX_CODE_BASE; addr < REX_CODE_BASE + REX_CODE_SIZE; addr += 4) {
      const auto a = static_cast<uint32_t>(addr);
      if (!fd->GetFunction(a)) {
        fd->SetFunction(a, &MclaStubFunc);
        ++stubbed;
      }
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - t0).count();
    REXLOG_INFO("MCLA: rede de stubs instalada -- {} enderecos por mapear, {} ms",
                stubbed, ms);
#endif
  }

  // Nao faz nada; so aponta onde e que o jogo caiu num buraco. Deduplicado por
  // (alvo, quem chamou), com relatorio nas potencias de 2 para nao inundar.
  static void MclaStubFunc(PPCContext& ctx, uint8_t*) noexcept {
    struct Hit {
      std::atomic<uint32_t> count{0};
    };
    static std::mutex mutex;
    static std::unordered_map<uint64_t, Hit> hits;

    const uint32_t target = ctx.ctr.u32;
    const uint32_t lr = static_cast<uint32_t>(ctx.lr);
    const uint64_t key = (uint64_t(target) << 32) | lr;

    std::lock_guard<std::mutex> lock(mutex);
    auto [it, inserted] = hits.try_emplace(key);
    const uint32_t n = it->second.count.fetch_add(1) + 1;
    if (inserted || (n & (n - 1)) == 0) {
      REXLOG_WARN("MCLA: [stub] funcao por mapear em 0x{:08X} (chamada de "
                  "0x{:08X}, {}x) -- junta-a a config/mcla_functions.toml",
                  target, lr, n);
    }
  }

  void OnShutdown() override {
#if defined(_WIN32)
    if (timer_period_set_) {
      timeEndPeriod(1);
      timer_period_set_ = false;
    }
#endif
  }

  // --- Onde ficam as definicoes -------------------------------------------
  //
  // Em mclarecomp.toml, ao lado do executavel. O build nunca escreve por cima
  // desse ficheiro: copia so a SEMENTE (mclarecomp.default.toml, gerada de
  // config/mcla.toml) e e dela que este hook parte na primeira execucao.
  //
  // Corre ANTES do LoadConfig (rex_app.cpp: OnConfigurePaths -> config_path_ ->
  // LoadConfig), por isso o ficheiro semeado aqui ja e lido neste arranque.
  void OnConfigurePaths(rex::PathConfig& paths) override {
    std::error_code ec;
    const auto pasta_exe = paths.config_path.parent_path();

    // As definicoes vivem com o jogo, em game/, e nao ao lado do executavel:
    // assim a pasta game/ leva consigo os dados E a configuracao, e o
    // executavel fica um binario sem estado.
    const auto pasta_jogo = pasta_exe / "game";
    std::filesystem::create_directories(pasta_jogo, ec);
    paths.config_path = pasta_jogo / "Midnight Club L.A RECOMP.toml";

    const auto seed = pasta_exe / "mclarecomp.default.toml";
    if (!std::filesystem::exists(paths.config_path, ec) &&
        std::filesystem::exists(seed, ec)) {
      std::filesystem::copy_file(seed, paths.config_path, ec);
      if (ec) {
        // Nao e fatal: sem ficheiro do utilizador ficam os valores compilados.
        REXLOG_WARN("Nao consegui semear {} a partir de {}: {}",
                    paths.config_path.string(), seed.string(), ec.message());
      }
    }

    config_path_ = paths.config_path;

    // Dados do jogo em ../game (o conteudo do ISO), montado como d: pelo VFS.
    // So define o padrao: game_data_root no config ou na linha de comando ganha.
    if (paths.game_data_root.empty() &&
        std::filesystem::exists(pasta_jogo / "default.xex", ec)) {
      paths.game_data_root = pasta_jogo;
    }
  }

 private:
  bool timer_period_set_ = false;
  std::filesystem::path config_path_;
  // Ponteiro cru de proposito: o ImGuiDialog do SDK apaga-se a si proprio.
  MclaSettingsDialog* settings_menu_ = nullptr;
};
