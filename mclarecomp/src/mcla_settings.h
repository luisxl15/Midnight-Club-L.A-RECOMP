// mcla - menu de definicoes do jogo (F1).
//
// Desenhado a mao com o ImDrawList, no mesmo formato do menu do Guitar Hero III
// (o simple_settings_overlay do ramo 0.8.1 do SDK): barra de categorias a
// esquerda, lista de opcoes ao centro com setas < valor >, painel de descricao
// a direita e legenda de teclas em baixo.
//
// O 0.8.1 nao serve aqui tal e qual -- depende de fontes do proprio drawer, de
// cvars de tema e do rectangulo de imagem do presenter, nada disso existe no
// 0.9.0. O que se manteve foi o desenho e a navegacao; o codigo e deste
// projeto e so usa APIs do 0.9.0.
//
// Navega-se com teclado (setas, Enter, Esc, Q/E, R), com o rato e com o
// comando (D-pad, A, B, LB/RB).

#pragma once

#include <cstdint>
#include <functional>
#include <filesystem>
#include <string>
#include <vector>

#include <rex/ui/imgui_dialog.h>

struct ImDrawList;
struct ImFont;

namespace rex::ui {
class ImGuiDrawer;
}

// Fonte do menu, carregada em MclaApp::OnConfigureFonts. Fica nula se o Windows
// nao tiver nenhuma das fontes procuradas, e nesse caso usa-se a do SDK.
extern ImFont* g_mcla_menu_font;

class MclaSettingsDialog : public rex::ui::ImGuiDialog {
 public:
  // owner_slot: o ImGuiDialog do SDK APAGA-SE A SI PROPRIO quando Close() e
  // chamado (ver imgui_dialog.cpp: Draw() faz `delete this`). Por isso o dono
  // nao pode ser um unique_ptr -- passa-se o endereco do ponteiro dele, que
  // este destrutor poe a nullptr.
  // on_visibility: chamado com true ao abrir e false ao fechar. A app usa-o
  // para mostrar o cursor do sistema, que o driver de teclado/rato esconde --
  // ver MclaApp. O dialogo nao chega a janela sozinho (o ImGuiDrawer nao a
  // expoe).
  MclaSettingsDialog(rex::ui::ImGuiDrawer* drawer, std::filesystem::path config_path,
                     MclaSettingsDialog** owner_slot,
                     std::function<void(bool)> on_visibility = {});
  ~MclaSettingsDialog() override;

  // Close() e protegido na classe base; isto deixa o dono fechar o menu.
  void RequestClose() { Close(); }

 protected:
  void OnDraw(ImGuiIO& io) override;

 private:
  enum class Kind {
    kBool,     // ligado / desligado
    kChoice,   // lista de valores
    kInt,      // numero com passo
    kSlider,   // barra deslizante, com o cvar em virgula flutuante
    kSection,  // barra de titulo dentro da lista, nao e selecionavel
    kAction,   // botao (guardar, repor, fechar)
  };

  enum class Action { kNone, kSave, kReset, kClose };

  struct Item {
    Kind kind = Kind::kBool;
    const char* cvar = nullptr;
    const char* label = "";
    const char* help = "";
    std::vector<const char*> values;        // kChoice
    std::vector<const char*> value_labels;  // kChoice
    int min = 0;                            // kInt
    int max = 0;
    int step = 1;
    bool needs_restart = false;
    Action action = Action::kNone;  // kAction
    // Segundo cvar, para as escolhas que sao UMA coisa para o jogador mas duas
    // definicoes por baixo -- a resolucao, que e largura E altura. Os valores
    // andam a par com `values`, indice a indice.
    const char* cvar2 = nullptr;
    std::vector<const char*> values2;
    // kSlider: os extremos do cvar. fmin e o valor quando a barra esta toda a
    // esquerda e fmax quando esta toda a direita -- pode ser fmin > fmax, e e
    // assim que se inverte um cvar que cresce ao contrario do que o jogador
    // espera (o de nitidez do FSR e uma REDUCAO: menor = mais nitido).
    float fmin = 0.0f;
    float fmax = 1.0f;
  };

  struct Category {
    const char* name = "";
    const char* blurb = "";
    std::vector<Item> items;
  };

  // Intencoes de navegacao, juntas de teclado + rato + comando.
  struct Nav {
    int move_y = 0;
    int move_x = 0;
    bool accept = false;
    bool back = false;
    bool category_prev = false;
    bool category_next = false;
    bool reset = false;
  };

  Nav GatherInput(ImGuiIO& io);
  void PollGamepad(Nav& nav, double now);
  void ApplyDelta(const Item& item, int delta);
  void Activate(const Item& item);
  void Save();
  void ResetCategory();
  int FirstSelectable(int from, int direction) const;
  std::string ValueText(const Item& item) const;

  std::filesystem::path config_path_;
  MclaSettingsDialog** owner_slot_ = nullptr;
  std::vector<Category> categories_;

  int category_ = 0;
  int row_ = 0;
  bool focus_rail_ = false;
  float scroll_ = 0.0f;

  // --- animacao ---------------------------------------------------------
  // Tudo o que se move guarda o valor DESENHADO, nao o logico: a cada frame
  // aproxima-se do alvo. Assim mudar de linha ou de categoria e um movimento,
  // nao um salto, e a lista continua a responder na hora ao teclado.
  float abertura_ = 0.0f;       // 0 a abrir -> 1 aberto
  float sel_y_ = -1.0f;         // seletor da lista: topo desenhado
  float sel_h_ = 0.0f;
  float rail_y_ = -1.0f;        // seletor da barra de categorias
  float scroll_alvo_ = 0.0f;
  double troca_categoria_ = 0.0;  // instante da ultima troca, para o escalonado
  double pulso_ate_ = 0.0;        // brilho na linha que acabou de mudar
  int pulso_row_ = -1;

  // Definicoes mexidas AQUI que so entram no proximo arranque. Nao se usa a
  // lista global do SDK: essa ja vem com entradas do arranque, e dizer ao
  // jogador que ha coisas por aplicar quando ele nao mexeu em nada e mentira.
  std::vector<std::string> pending_restart_;
  std::string status_;
  double status_until_ = 0.0;

  // Repeticao das teclas/direcoes mantidas.
  double next_repeat_ = 0.0;
  uint16_t last_pad_buttons_ = 0;

  // O driver de teclado/rato do SDK captura o cursor; sem isto o menu abre mas
  // nao da para clicar. Guarda-se o valor para o repor ao fechar.
  bool restore_mnk_ = false;
  std::function<void(bool)> on_visibility_;
};
