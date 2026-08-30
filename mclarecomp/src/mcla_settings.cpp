// mcla - menu de definicoes do jogo (F1). Ver mcla_settings.h.

#include "mcla_settings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

// So para o GetSystemMetrics, que diz o tamanho do ecra. NOMINMAX e obrigatorio:
// sem ele o windows.h define min/max como macros e parte o std::clamp aqui de
// baixo.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <imgui.h>

#include <rex/cvar.h>
#include <rex/input/input.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/ui/imgui_drawer.h>

ImFont* g_mcla_menu_font = nullptr;

namespace {

// --- paleta ---------------------------------------------------------------
// Base do menu do Guitar Hero III -- painel escuro, ambar no que esta
// selecionado -- mas com gradientes e sombras em vez de cor chapada, que era a
// queixa: tudo o que e superficie tem duas cores e uma sombra por baixo.
constexpr ImU32 kCorFundo = IM_COL32(6, 7, 10, 214);
constexpr ImU32 kCorPainelTopo = IM_COL32(43, 45, 52, 250);
constexpr ImU32 kCorPainel = IM_COL32(24, 25, 30, 250);
constexpr ImU32 kCorPainelClaro = IM_COL32(58, 60, 68, 250);
constexpr ImU32 kCorLinhaTopo = IM_COL32(46, 48, 56, 235);
constexpr ImU32 kCorLinha = IM_COL32(30, 31, 37, 235);
constexpr ImU32 kCorAmbar = IM_COL32(232, 178, 58, 255);
constexpr ImU32 kCorAmbarTopo = IM_COL32(255, 209, 106, 255);
constexpr ImU32 kCorAmbarEscuro = IM_COL32(150, 110, 24, 255);
constexpr ImU32 kCorTextoEscuro = IM_COL32(22, 19, 12, 255);
constexpr ImU32 kCorTextoClaro = IM_COL32(238, 238, 238, 255);
constexpr ImU32 kCorTextoApagado = IM_COL32(146, 149, 158, 255);
constexpr ImU32 kCorVermelho = IM_COL32(226, 92, 80, 255);

// --- ajudas de cor e de tempo ---------------------------------------------

ImU32 Alfa(ImU32 cor, float k) {
  const float a = float((cor >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(k, 0.0f, 1.0f);
  return (cor & ~ImU32(0xFFu << IM_COL32_A_SHIFT)) | (ImU32(a) << IM_COL32_A_SHIFT);
}

ImU32 Mistura(ImU32 a, ImU32 b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  auto canal = [&](int desloc) {
    const float ca = float((a >> desloc) & 0xFF);
    const float cb = float((b >> desloc) & 0xFF);
    return ImU32(ca + (cb - ca) * t) << desloc;
  };
  return canal(IM_COL32_R_SHIFT) | canal(IM_COL32_G_SHIFT) | canal(IM_COL32_B_SHIFT) |
         canal(IM_COL32_A_SHIFT);
}

// Aproximacao exponencial, independente do FPS: a `velocidade` e quantas vezes
// por segundo a distancia que falta e cortada a metade, mais ou menos. Usa-se
// isto em vez de um passo fixo porque o menu tanto corre a 30 como a 140 FPS.
float Suave(float atual, float alvo, float dt, float velocidade) {
  if (atual < 0.0f) {
    return alvo;  // primeira vez: assenta sem voar do canto do ecra
  }
  const float k = 1.0f - std::exp(-velocidade * std::clamp(dt, 0.0f, 0.1f));
  return atual + (alvo - atual) * k;
}

float EaseOut(float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
}

// Sombra projetada: aneis concentricos cada vez maiores e mais transparentes.
void Sombra(ImDrawList* dl, ImVec2 a, ImVec2 b, float r, float alcance, float forca) {
  const int passos = 5;
  for (int i = passos; i >= 1; --i) {
    const float e = alcance * float(i) / float(passos);
    const float k = forca * (1.0f - float(i - 1) / float(passos)) * 0.35f;
    dl->AddRectFilled(ImVec2(a.x - e, a.y - e + e * 0.4f), ImVec2(b.x + e, b.y + e + e * 0.4f),
                      IM_COL32(0, 0, 0, int(k * 255.0f)), r + e);
  }
}

// Superficie com gradiente vertical. O ImGui nao sabe arredondar um
// AddRectFilledMultiColor, por isso vai o fundo arredondado primeiro e a luz
// por cima, encolhida o suficiente para nao passar por fora dos cantos.
void Painel(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 topo, ImU32 base, float r) {
  dl->AddRectFilled(a, b, base, r);
  if (b.y - a.y > r * 2.0f + 2.0f) {
    dl->AddRectFilledMultiColor(ImVec2(a.x + r, a.y + 1.0f),
                                ImVec2(b.x - r, a.y + (b.y - a.y) * 0.62f), topo, topo,
                                Alfa(topo, 0.0f), Alfa(topo, 0.0f));
  }
}

// kSlider: converte entre o valor do cvar e a posicao da barra, 0 a 1.
float ValorParaFracao(float valor, float fmin, float fmax) {
  if (fmax == fmin) {
    return 0.0f;
  }
  return std::clamp((valor - fmin) / (fmax - fmin), 0.0f, 1.0f);
}

float FracaoParaValor(float fracao, float fmin, float fmax) {
  return fmin + std::clamp(fracao, 0.0f, 1.0f) * (fmax - fmin);
}

std::string TextoDeFloat(float v) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%.4f", double(v));
  return std::string(buffer);
}

bool AsBool(const std::string& v) {

  return v == "true" || v == "1" || v == "on" || v == "yes";
}

bool CvarExists(const char* name) {
  if (!name) {
    return true;  // itens sem cvar (seccoes, botoes) existem sempre
  }
  const auto& registry = rex::cvar::GetRegistry();
  return std::any_of(registry.begin(), registry.end(),
                     [name](const rex::cvar::FlagEntry& e) { return e.name == name; });
}

ImFont* Fonte() {
  return g_mcla_menu_font ? g_mcla_menu_font : ImGui::GetFont();
}

void Texto(ImDrawList* dl, float size, ImVec2 pos, ImU32 col, const char* txt) {
  dl->AddText(Fonte(), size, pos, col, txt);
}

float LarguraTexto(float size, const char* txt) {
  return Fonte()->CalcTextSizeA(size, FLT_MAX, 0.0f, txt).x;
}

// Texto centrado na vertical dentro de uma faixa de altura h.
void TextoNaFaixa(ImDrawList* dl, float size, float x, float faixa_y, float faixa_h, ImU32 col,
                  const char* txt) {
  Texto(dl, size, ImVec2(x, faixa_y + (faixa_h - size) * 0.5f - size * 0.08f), col, txt);
}

// Seta redonda de mudar valor. Apagada quando nao ha para onde ir; `brilho`
// acende-a por um instante quando o valor acabou de mudar por aquele lado.
void Seta(ImDrawList* dl, ImVec2 centro, float raio, bool aponta_direita, bool ativa,
          float brilho = 0.0f) {
  const ImU32 base = ativa ? kCorAmbar : IM_COL32(96, 98, 106, 255);
  const ImU32 luz = ativa ? kCorAmbarTopo : IM_COL32(126, 128, 136, 255);
  const float r = raio * (1.0f + 0.18f * brilho);
  if (ativa) {
    dl->AddCircleFilled(centro, r + 4.0f * brilho, Alfa(kCorAmbarTopo, 0.35f * brilho), 20);
  }
  dl->AddCircleFilled(centro, r, base, 22);
  // meia-lua clara em cima: da relevo sem precisar de textura
  dl->AddCircleFilled(ImVec2(centro.x, centro.y - r * 0.22f), r * 0.74f, Alfa(luz, 0.55f), 22);
  const float a = r * 0.44f;
  const ImU32 cor = ativa ? kCorTextoEscuro : IM_COL32(230, 230, 230, 255);
  if (aponta_direita) {
    dl->AddTriangleFilled(ImVec2(centro.x - a * 0.5f, centro.y - a),
                          ImVec2(centro.x - a * 0.5f, centro.y + a),
                          ImVec2(centro.x + a * 0.9f, centro.y), cor);
  } else {
    dl->AddTriangleFilled(ImVec2(centro.x + a * 0.5f, centro.y - a),
                          ImVec2(centro.x + a * 0.5f, centro.y + a),
                          ImVec2(centro.x - a * 0.9f, centro.y), cor);
  }
}

// Etiqueta pequena em capsula, para marcas como "reiniciar".
void Capsula(ImDrawList* dl, float size, ImVec2 pos, ImU32 fundo, ImU32 cor, const char* txt) {
  const float w = LarguraTexto(size, txt);
  const float pad = size * 0.5f;
  const ImVec2 a(pos.x, pos.y);
  const ImVec2 b(pos.x + w + pad * 2.0f, pos.y + size * 1.65f);
  dl->AddRectFilled(a, b, fundo, (b.y - a.y) * 0.5f);
  Texto(dl, size, ImVec2(a.x + pad, a.y + size * 0.32f), cor, txt);
}

bool DentroDe(const ImVec2& p, const ImVec2& min, const ImVec2& max) {
  return p.x >= min.x && p.x <= max.x && p.y >= min.y && p.y <= max.y;
}

}  // namespace

MclaSettingsDialog::MclaSettingsDialog(rex::ui::ImGuiDrawer* drawer,
                                       std::filesystem::path config_path,
                                       MclaSettingsDialog** owner_slot,
                                       std::function<void(bool)> on_visibility)
    : rex::ui::ImGuiDialog(drawer),
      config_path_(std::move(config_path)),
      owner_slot_(owner_slot),
      on_visibility_(std::move(on_visibility)) {
  // A lista de resolucoes e montada agora, nao escrita a mao, porque depende do
  // ECRA. Numa janela o Windows nao deixa o cliente passar do tamanho do
  // ambiente de trabalho: num monitor 1080p, pedir 1440p ou 4K da exatamente a
  // mesma janela de 1920x1080 -- medido. Oferecer essas entradas era pedir ao
  // jogador que escolhesse entre tres opcoes iguais e ficasse a achar que a
  // definicao nao funciona. Se ligar um ecra maior, elas aparecem sozinhas.
  struct Modo {
    const char* largura;
    const char* altura;
    const char* nome;
  };
  static const Modo kModos[] = {
      {"1280", "720", "720p"},
      {"1920", "1080", "1080p"},
      {"2560", "1440", "1440p"},
      {"3840", "2160", "4K"},
  };
  const int ecra_w = GetSystemMetrics(SM_CXSCREEN);
  const int ecra_h = GetSystemMetrics(SM_CYSCREEN);
  std::vector<const char*> res_larguras;
  std::vector<const char*> res_alturas;
  std::vector<const char*> res_nomes;
  for (const Modo& m : kModos) {
    // O primeiro entra sempre: se o ecra for mais pequeno que 720p, mais vale
    // uma opcao que nao serve do que uma lista vazia.
    if (res_larguras.empty() ||
        (std::atoi(m.largura) <= ecra_w && std::atoi(m.altura) <= ecra_h)) {
      res_larguras.push_back(m.largura);
      res_alturas.push_back(m.altura);
      res_nomes.push_back(m.nome);
    }
  }

  categories_ = {
      {"Imagem",
       "Resolução, janela e taxa de quadros.",
       {
           {Kind::kBool, "fullscreen", "Tela cheia", "Ocupa a tela inteira.",
            {}, {}, 0, 0, 1, true},
           {Kind::kChoice, "resolution_scale", "Resolução interna",
            "A resolução em que o jogo é desenhado. 720p é o do console. "
            "Subir aqui desenha tudo com mais pixels e reduz para a janela, "
            "tirando serrilhado e limpando fios, grades e palmeiras ao longe.\n\n"
            "Recomendado: 720p. O 2x pesa cerca de 4 vezes mais e derruba muito "
            "o FPS. Só suba se sobrar folga.",
            {"1", "2", "3"},
            {"720p (1x)", "1440p (2x)", "4K (3x)"},
            0, 0, 1, true},
           {Kind::kChoice, "window_width", "Tamanho da janela",
            "O tamanho da imagem final na tela. Diferente da resolução interna: "
            "aqui a mesma imagem só é esticada, o que deixa o HUD mais nítido e "
            "quase não custa FPS.\n\n"
            "Recomendado: o maior da lista, que é o tamanho da sua tela.",
            res_larguras, res_nomes,
            0, 0, 1, true, Action::kNone, "window_height", res_alturas},
           {Kind::kChoice, "fps_limit", "Limite de FPS",
            "Trava a taxa de quadros no valor escolhido.\n\n"
            "Recomendado: sem limite, a não ser que queira menos calor e barulho "
            "da placa. Um limite só abaixa o FPS, nunca aumenta: se o jogo já "
            "roda abaixo do valor escolhido, ele não faz nada.",
            {"0", "30", "60", "120"},
            {"sem limite", "30", "60", "120"},
            0, 0, 1, false},
           {Kind::kBool, "vsync", "Sincronização vertical",
            "Sincroniza a imagem com a tela para não rasgar.\n\n"
            "Recomendado: desligado. Aqui ele prende os quadros a uma grade do "
            "Windows e custa fluidez e FPS.",
            {}, {}, 0, 0, 1, false},
           {Kind::kChoice, "present_effect", "Filtro de imagem",
            "Como a imagem do jogo é esticada até o tamanho da janela." 
            "\n\n"
            "Recomendado: FSR, principalmente se você baixou a resolução interna. "
            "Ele reconstrói as bordas em vez de só borrar, e devolve boa parte da "
            "nitidez que a ampliação tira. O bilinear é o que existia antes: "
            "simples e mole. O CAS não amplia, só afia o que já está na tela."
            "\n\n"
            "O FSR 2 e o FSR 3 precisam de informações que um jogo de console não "
            "entrega (vetores de movimento e profundidade). O emulador tenta "
            "inventá-las e pode acabar caindo de volta no FSR normal. Estão aí "
            "para testar, mas não espere o mesmo que num jogo de PC.",
            {"bilinear", "cas", "fsr", "fsr2", "fsr3"},
            {"bilinear (simples)", "CAS (só nitidez)", "FSR (recomendado)",
             "FSR 2 (experimental)", "FSR 3 (experimental)"},
            0, 0, 1, false},
           {Kind::kChoice, "present_fsr_quality_mode", "Qualidade do FSR 2/3",
            "Quanto o FSR 2 e o FSR 3 encolhem a imagem antes de reconstruí-la. "
            "Quanto mais agressivo, mais FPS e menos detalhe."
            "\n\n"
            "Recomendado: automático. Não faz nada nos outros filtros.",
            {"auto", "nativeaa", "quality", "balanced", "performance", "ultra_performance"},
            {"automático", "sem encolher", "qualidade", "equilibrado", "desempenho",
             "desempenho máximo"},
            0, 0, 1, false},
           {Kind::kSlider, "present_fsr_sharpness_reduction", "Nitidez do FSR",
            "O quanto o FSR realça as bordas depois de ampliar a imagem."
            "\n\n"
            "Para a direita fica mais nítido, para a esquerda mais suave. "
            "Exagerar deixa halos claros em volta dos postes e das grades; "
            "de menos devolve o aspecto borrado do bilinear. Só faz efeito "
            "com o filtro em FSR.",
            {}, {}, 0, 100, 5, false, Action::kNone, nullptr, {}, 2.0f, 0.0f},
           {Kind::kChoice, "anisotropic_override", "Filtragem anisotrópica",
            "Nitidez das texturas vistas de lado, como o asfalto à frente do carro.\n\n"
            "Recomendado: 16x. É praticamente de graça em placas atuais.",
            {"-1", "0", "1", "2", "3", "4", "5"},
            {"do jogo", "desligada", "1x", "2x", "4x", "8x", "16x"},
            0, 0, 1, false},
       }},
      {"Efeitos",
       "Desfoque, sombras e partículas. Valem na hora, sem reabrir o jogo.",
       {
           {Kind::kSection, nullptr, "Desfoque", "", {}, {}, 0, 0, 1, false},
           {Kind::kBool, "motion_blur", "Desfoque de movimento",
            "O rastro que aparece quando você acelera.\n\n"
            "Recomendado: a gosto. Desligado deixa a imagem mais limpa e dá um "
            "pouco de FPS; ligado dá mais sensação de velocidade.",
            {}, {}, 0, 0, 1, false},
           {Kind::kBool, "dof_blur", "Desfoque de profundidade",
            "O borrão da câmera em volta do carro e ao longe.\n\n"
            "Recomendado: desligado. É o desfoque que mais incomoda dirigindo, e "
            "sem ele o horizonte fica bem mais nítido.",
            {}, {}, 0, 0, 1, false},
           {Kind::kBool, "fs_blur", "Desfoque de tela cheia",
            "O borrão das transições e da tela de pausa.\n\n"
            "Recomendado: ligado. Não custa FPS enquanto você dirige.",
            {}, {}, 0, 0, 1, false},
           {Kind::kSection, nullptr, "Sombras", "", {}, {}, 0, 0, 1, false},
           {Kind::kBool, "all_shadows", "Sombras",
            "Liga e desliga todas as sombras de uma vez.\n\n"
            "Recomendado: ligado. Desligar dá cerca de 40% de FPS, mas a cidade "
            "fica sem sombra nenhuma e chapada. Se precisar desse FPS, prefira "
            "as duas opções abaixo, que dão quase o mesmo sem estragar a imagem.",
            {}, {}, 0, 0, 1, false},
           {Kind::kBool, "race_shadows", "Sombras nas corridas",
            "Sombras extras que só aparecem durante as corridas.\n\n"
            "Recomendado: desligado se quiser FPS. Nas corridas a câmera é "
            "rápida e quase não dá para notar a falta.",
            {}, {}, 0, 0, 1, false},
           {Kind::kBool, "fast_vehicle_shadows", "Sombra rápida nos carros",
            "Usa uma sombra mais simples embaixo dos carros.\n\n"
            "Recomendado: ligado. Sozinha dá cerca de 15% de FPS e a diferença "
            "na imagem é pequena.",
            {}, {}, 0, 0, 1, false},
           {Kind::kBool, "foliage_shadows", "Sombras das árvores",
            "As sombras que árvores e arbustos jogam no chão.\n\n"
            "Recomendado: ligado. Desligar dá um pouco de FPS, mas as ruas "
            "arborizadas ficam com aparência estranha.",
            {}, {}, 0, 0, 1, false},
           {Kind::kSection, nullptr, "Outros", "", {}, {}, 0, 0, 1, false},
           {Kind::kBool, "particles", "Partículas",
            "Fumaça, faíscas e poeira.\n\n"
            "Recomendado: ligado. Sem elas as batidas e as derrapagens ficam sem graça.",
            {}, {}, 0, 0, 1, false},
           {Kind::kBool, "msaa", "Suavização de serrilhado",
            "Suaviza as bordas dos objetos.\n\n"
            "Recomendado: ligado. Desligar dá cerca de 14% de FPS, ao custo de "
            "bordas mais duras. Se subir a resolução interna, pode desligar sem perder nada.",
            {}, {}, 0, 0, 1, false},
       }},
      {"Mundo",
       "Quanta coisa o jogo coloca na cidade. Só valem quando você reabre o jogo.",
       {
           {Kind::kSection, nullptr, "Trânsito e pessoas", "", {}, {}, 0, 0, 1, false},
           {Kind::kBool, "traffic", "Trânsito",
            "Os carros que circulam pela cidade.\n\n"
            "Recomendado: ligado. Desligar alivia bastante o processador e ajuda "
            "no FPS, mas a cidade fica vazia e as corridas perdem a graça.",
            {}, {}, 0, 0, 1, true},
           {Kind::kChoice, "road_density", "Quantidade de trânsito",
            "Quantos carros o jogo coloca em cada rua.\n\n"
            "Recomendado: automático, que é como o jogo foi feito. Baixar é um "
            "meio-termo entre ter trânsito e ganhar FPS.",
            {"-1", "0", "10", "25", "50", "75", "100"},
            {"automático", "nenhum", "muito pouco", "pouco", "metade", "quase cheio", "cheio"},
            0, 0, 1, true},
           {Kind::kBool, "traffic_clearing", "Abrir caminho no trânsito",
            "O jogo tira carros da sua frente durante perseguições e corridas.\n\n"
            "Recomendado: ligado. Desligado as corridas ficam bem mais difíceis.",
            {}, {}, 0, 0, 1, false},
           {Kind::kBool, "pedestrians", "Pedestres",
            "As pessoas paradas nas calçadas.\n\n"
            "Recomendado: ligado. Custa pouco FPS e a cidade fica bem mais viva.",
            {}, {}, 0, 0, 1, true},
           {Kind::kBool, "car_drivers", "Motoristas nos carros",
            "As pessoas dentro dos carros do trânsito.\n\n"
            "Recomendado: ligado. Praticamente não custa FPS.",
            {}, {}, 0, 0, 1, true},
           {Kind::kSection, nullptr, "Cenário", "", {}, {}, 0, 0, 1, false},
           {Kind::kBool, "trees", "Árvores",
            "As palmeiras e demais árvores da cidade.\n\n"
            "Recomendado: ligado. Desligar dá FPS, mas Los Angeles sem palmeira "
            "não parece Los Angeles.",
            {}, {}, 0, 0, 1, true},
           {Kind::kBool, "props", "Objetos de rua",
            "Lixeiras, bancos, placas e o resto do que enfeita as ruas.\n\n"
            "Recomendado: ligado. Desligar deixa as calçadas vazias e limpas demais.",
            {}, {}, 0, 0, 1, true},
           {Kind::kChoice, "draw_distance", "Distância de visão",
            "Até onde o jogo desenha o cenário.\n\n"
            "Recomendado: a do jogo. Diminuir dá FPS, mas os prédios aparecem "
            "na sua frente conforme você anda.",
            {"0", "4000", "6000", "8000", "10000", "16000"},
            {"do jogo", "muito curta", "curta", "média", "quase normal", "longa"},
            0, 0, 1, true},
       }},
      {"Correções",
       "Ajustes para o jogo se comportar bem fora do console.",
       {
           {Kind::kBool, "real_frame_delta", "Velocidade certa acima de 30 FPS",
            "O jogo foi feito para 30 FPS fixos e, sem isto, o mundo inteiro "
            "anda rápido demais quando o FPS sobe.\n\n"
            "Recomendado: ligado, sempre. Só desligue para comparar.",
            {}, {}, 0, 0, 1, false},
           {Kind::kInt, "max_frame_ms", "Limite de avanço por quadro (ms)",
            "Quanto o relógio do jogo pode andar em um único quadro.\n\n"
            "Recomendado: 100. Protege a física e o som quando o carregamento "
            "engasga. Valores altos deixam o carro dar saltos.",
            {}, {}, 10, 250, 10, false},
           {Kind::kBool, "alpha_to_mask", "Folhagem e sombras pontilhadas",
            "Reproduz o padrão pontilhado que o console fazia nas folhas e nas "
            "bordas das sombras.\n\n"
            "Recomendado: desligado. No monitor esse padrão aparece como "
            "furinhos nas palmeiras; desligado as bordas ficam sólidas.",
            {}, {}, 0, 0, 1, false},
           {Kind::kChoice, "readback_resolve", "Prédios ao longe",
            "Os prédios distantes são desenhados numa textura e reaproveitados; "
            "esta opção decide quando essa textura é atualizada.\n\n"
            "Recomendado: completa, se a placa estiver só para o jogo -- medido, "
            "ela dá mais FPS e não deixa nada piscando. Mas ela para e espera a "
            "placa umas 45 vezes por quadro, então se houver vídeo tocando ou "
            "outro programa usando a placa, essa espera fica cara e a rápida "
            "passa na frente.\n\n"
            "Se estiver piscando, suba para rápida ou completa; se o FPS estiver "
            "baixo com a placa disputada, desça.",
            {"full", "fast", "some", "none"},
            {"completa (recomendado)", "rápida", "só quando falta (pisca)",
             "nenhuma (pisca muito)"},
            0, 0, 1, false},
           {Kind::kChoice, "license_mask", "Conteúdo do Complete Edition",
            "Libera os carros e mapas extras que já vêm no disco.\n\n"
            "Recomendado: tudo liberado. Sem isso o jogo trata esse conteúdo "
            "como não comprado.",
            {"0", "1"}, {"bloqueado", "tudo liberado"}, 0, 0, 1, false},
           {Kind::kBool, "clear_memory_page_state", "Reenvio de memória por quadro",
            "A cada quadro o emulador pode esquecer o que já mandou para a placa "
            "e mandar tudo de novo, por segurança."
            "\n\n"
            "Recomendado: desligado. Medido aqui: ligado copia 571 MB por segundo "
            "e dá 26 FPS; desligado copia 209 MB e dá 29,6 FPS, com os travões "
            "grandes caindo pela metade. A imagem sai igual.\n\n"
            "Se em alguma parte do jogo aparecer textura errada ou geometria "
            "presa, ligue de volta -- é exatamente disso que ele protege.",
            {}, {}, 0, 0, 1, false},
           {Kind::kBool, "clock_no_scaling", "Relógio estável",
            "Corrige uma falha que faz o jogo despencar para menos de 10 FPS "
            "depois de 7 a 30 minutos e nunca mais voltar.\n\n"
            "Recomendado: ligado, sempre.",
            {}, {}, 0, 0, 1, true},
       }},
      {"Controles",
       "O jogo enxerga sempre um controle; o teclado é traduzido para ele.",
       {
           {Kind::kBool, "mnk_mode", "Teclado e mouse como controle",
            "Deixa jogar no teclado, com o mouse fazendo o analógico direito.\n\n"
            "Recomendado: ligado se você não tem controle. F9 liga e desliga "
            "durante o jogo. Enquanto este menu está aberto ele fica desligado, "
            "senão não daria para clicar.",
            {}, {}, 0, 0, 1, false},
       }},
      {"Sistema",
       "Registro e manutenção.",
       {
           {Kind::kChoice, "log_level", "Detalhe do registro",
            "Quanta informação o jogo escreve no arquivo de registro.\n\n"
            "Recomendado: normal. Em depuração o jogo perde dois terços do FPS, "
            "porque cada linha é gravada em disco na hora.",
            {"error", "warning", "info", "debug", "trace"},
            {"só erros", "avisos", "normal", "depuração", "tudo"},
            0, 0, 1, false},
           {Kind::kBool, "log_verbose", "Registro detalhado",
            "Escreve muito mais coisa no registro.\n\n"
            "Recomendado: desligado. Só serve para investigar problema.",
            {}, {}, 0, 0, 1, false},
           {Kind::kBool, "log_fps", "Anotar o FPS no registro",
            "Grava uma linha por segundo com o FPS e o pior quadro.\n\n"
            "Recomendado: desligado. Ligue só para medir.",
            {}, {}, 0, 0, 1, false},
           {Kind::kSection, nullptr, "Arquivo de configuração", "", {}, {}, 0, 0, 1, false},
           {Kind::kAction, nullptr, "Salvar",
            "Grava as configurações para valerem na próxima vez que abrir o jogo.",
            {}, {}, 0, 0, 1, false, Action::kSave},
           {Kind::kAction, nullptr, "Restaurar esta categoria",
            "Volta as opções desta categoria para o padrão.",
            {}, {}, 0, 0, 1, false, Action::kReset},
       }},
  };

  // Tira as entradas cujo cvar nao exista nesta build (por exemplo se o plugin
  // de GPU nao tiver sido carregado).
  for (auto& category : categories_) {
    auto& items = category.items;
    items.erase(std::remove_if(items.begin(), items.end(),
                               [](const Item& it) {
                                 if (CvarExists(it.cvar) && CvarExists(it.cvar2)) {
                                   return false;
                                 }
                                 REXLOG_WARN("MCLA: menu: cvar '{}' nao existe, linha omitida",
                                             it.cvar);
                                 return true;
                               }),
                items.end());
  }

  row_ = FirstSelectable(0, 1);

  // O driver de teclado/rato do SDK captura o cursor; sem o libertar o menu
  // abre mas nao da para clicar em nada.
  restore_mnk_ = AsBool(rex::cvar::GetFlagByName("mnk_mode"));
  if (restore_mnk_) {
    rex::cvar::SetFlagByName("mnk_mode", "false");
  }
  // Cursor: o driver mnk esconde-o ao capturar e, ao largar, repoe o estado
  // que encontrou -- que ja era escondido. Pede-se a janela (via app) para o
  // mostrar.
  //
  // NAO ligar tambem o io.MouseDrawCursor: dava DOIS cursores, e o do ImGui
  // pisca, porque o drawer do SDK poe o io.MousePos em -FLT_MAX quando o rato
  // nao se mexe (imgui_drawer.cpp) e nesses frames o cursor de software nao e
  // desenhado.
  if (on_visibility_) {
    on_visibility_(true);
  }
}

MclaSettingsDialog::~MclaSettingsDialog() {
  if (on_visibility_) {
    on_visibility_(false);
  }
  if (restore_mnk_) {
    rex::cvar::SetFlagByName("mnk_mode", "true");
  }
  if (owner_slot_) {
    *owner_slot_ = nullptr;
  }
}

int MclaSettingsDialog::FirstSelectable(int from, int direction) const {
  const auto& items = categories_[size_t(category_)].items;
  const int n = int(items.size());
  if (n == 0) {
    return 0;
  }
  int i = std::clamp(from, 0, n - 1);
  for (int passos = 0; passos < n; ++passos) {
    if (items[size_t(i)].kind != Kind::kSection) {
      return i;
    }
    i += direction;
    if (i < 0) {
      i = n - 1;
    }
    if (i >= n) {
      i = 0;
    }
  }
  return 0;
}

std::string MclaSettingsDialog::ValueText(const Item& item) const {
  const std::string atual = item.cvar ? rex::cvar::GetFlagByName(item.cvar) : std::string();
  switch (item.kind) {
    case Kind::kBool:
      return AsBool(atual) ? "Ligado" : "Desligado";
    case Kind::kChoice: {
      const std::string outro =
          item.cvar2 ? rex::cvar::GetFlagByName(item.cvar2) : std::string();
      for (size_t i = 0; i < item.values.size(); ++i) {
        if (atual != item.values[i]) {
          continue;
        }
        // Com dois cvars os dois tem de bater: 1920x720 nao e 1080p nem 720p, e
        // dizer que era mentia ao jogador.
        if (item.cvar2 && (i >= item.values2.size() || outro != item.values2[i])) {
          break;
        }
        return item.value_labels[i];
      }
      if (item.cvar2) {
        return atual + "x" + outro;
      }
      return atual;
    }
    case Kind::kInt:
      return atual;
    case Kind::kSlider: {
      const float fracao =
          ValorParaFracao(float(std::atof(atual.c_str())), item.fmin, item.fmax);
      return std::to_string(int(fracao * 100.0f + 0.5f)) + "%";
    }
    default:
      return std::string();
  }
}

void MclaSettingsDialog::ApplyDelta(const Item& item, int delta) {
  if (delta == 0 || !item.cvar) {
    return;
  }
  const std::string atual = rex::cvar::GetFlagByName(item.cvar);
  bool mudou = false;

  switch (item.kind) {
    case Kind::kBool:
      mudou = rex::cvar::SetFlagByName(item.cvar, AsBool(atual) ? "false" : "true");
      break;
    case Kind::kChoice: {
      int i = 0;
      for (size_t k = 0; k < item.values.size(); ++k) {
        if (atual == item.values[k]) {
          i = int(k);
          break;
        }
      }
      const int n = int(item.values.size());
      i = std::clamp(i + delta, 0, n - 1);
      mudou = rex::cvar::SetFlagByName(item.cvar, item.values[size_t(i)]);
      if (item.cvar2 && size_t(i) < item.values2.size()) {
        mudou = rex::cvar::SetFlagByName(item.cvar2, item.values2[size_t(i)]) || mudou;
      }
      break;
    }
    case Kind::kInt: {
      const int v = std::clamp(std::atoi(atual.c_str()) + delta * item.step, item.min, item.max);
      mudou = rex::cvar::SetFlagByName(item.cvar, std::to_string(v));
      break;
    }
    case Kind::kSlider: {
      const float fracao =
          ValorParaFracao(float(std::atof(atual.c_str())), item.fmin, item.fmax);
      const float passo = float(item.step ? item.step : 5) / 100.0f;
      const float nova = std::clamp(fracao + float(delta) * passo, 0.0f, 1.0f);
      mudou = rex::cvar::SetFlagByName(
          item.cvar, TextoDeFloat(FracaoParaValor(nova, item.fmin, item.fmax)));
      break;
    }
    default:
      break;
  }

  if (mudou) {
    pulso_row_ = row_;
    pulso_ate_ = ImGui::GetTime() + 0.22;
  }
  if (mudou && item.needs_restart &&
      std::find(pending_restart_.begin(), pending_restart_.end(), item.label) ==
          pending_restart_.end()) {
    pending_restart_.push_back(item.label);
  }
}

void MclaSettingsDialog::Activate(const Item& item) {
  switch (item.kind) {
    case Kind::kBool:
      ApplyDelta(item, 1);
      break;
    case Kind::kAction:
      switch (item.action) {
        case Action::kSave:
          Save();
          break;
        case Action::kReset:
          ResetCategory();
          break;
        case Action::kClose:
          RequestClose();
          break;
        default:
          break;
      }
      break;
    default:
      ApplyDelta(item, 1);
      break;
  }
}

void MclaSettingsDialog::Save() {
  rex::cvar::SaveConfig(config_path_);
  // O SaveConfig do SDK reescreve o ficheiro so com as opcoes mudadas: os
  // comentarios do config de fabrica desaparecem. Vale a pena dize-lo.
  status_ = "Salvo em " + config_path_.filename().string();
  status_until_ = ImGui::GetTime() + 4.0;
  REXLOG_INFO("MCLA: definicoes gravadas em {}", config_path_.string());
}

void MclaSettingsDialog::ResetCategory() {
  for (const auto& item : categories_[size_t(category_)].items) {
    if (item.cvar) {
      rex::cvar::ResetToDefault(item.cvar);
    }
    if (item.cvar2) {
      rex::cvar::ResetToDefault(item.cvar2);
    }
  }
  status_ = "Categoria restaurada para o padrão";
  status_until_ = ImGui::GetTime() + 4.0;
}

// Le o comando pelo sistema de input do SDK. O IInputSystem so expoe
// Setup/Shutdown, mas o objeto e sempre um rex::input::InputSystem (ver
// rex_app.cpp: input_factory = CreateDefaultInputSystem), por isso o cast e
// seguro. Nao ha outro caminho: o driver mnk esta desligado enquanto o menu
// esta aberto, portanto o teclado nao chega aqui como comando.
void MclaSettingsDialog::PollGamepad(Nav& nav, double now) {
  auto* runtime = rex::Runtime::instance();
  if (!runtime || !runtime->input_system()) {
    return;
  }
  // As constantes dos botoes e o X_INPUT_STATE vivem em rex::input; o
  // X_ERROR_SUCCESS e uma macro que se expande para rex::X_RESULT, por isso
  // tambem e preciso ter o rex a vista.
  using namespace rex;
  using namespace rex::input;
  auto* input = static_cast<InputSystem*>(runtime->input_system());
  X_INPUT_STATE state = {};
  if (input->GetState(0, &state) != X_ERROR_SUCCESS) {
    return;
  }

  uint16_t botoes = state.gamepad.buttons;
  // Stick esquerdo tambem navega.
  const int16_t ly = state.gamepad.thumb_ly;
  const int16_t lx = state.gamepad.thumb_lx;
  constexpr int16_t kZonaMorta = 16000;
  if (ly > kZonaMorta) {
    botoes |= X_INPUT_GAMEPAD_DPAD_UP;
  }
  if (ly < -kZonaMorta) {
    botoes |= X_INPUT_GAMEPAD_DPAD_DOWN;
  }
  if (lx < -kZonaMorta) {
    botoes |= X_INPUT_GAMEPAD_DPAD_LEFT;
  }
  if (lx > kZonaMorta) {
    botoes |= X_INPUT_GAMEPAD_DPAD_RIGHT;
  }

  const uint16_t novos = uint16_t(botoes & ~last_pad_buttons_);
  const bool repete = (botoes & (X_INPUT_GAMEPAD_DPAD_UP | X_INPUT_GAMEPAD_DPAD_DOWN |
                                 X_INPUT_GAMEPAD_DPAD_LEFT | X_INPUT_GAMEPAD_DPAD_RIGHT)) &&
                      now >= next_repeat_;

  auto premido = [&](uint16_t mask) {
    return (novos & mask) != 0 || ((botoes & mask) != 0 && repete);
  };

  if (premido(X_INPUT_GAMEPAD_DPAD_UP)) {
    nav.move_y -= 1;
  }
  if (premido(X_INPUT_GAMEPAD_DPAD_DOWN)) {
    nav.move_y += 1;
  }
  if (premido(X_INPUT_GAMEPAD_DPAD_LEFT)) {
    nav.move_x -= 1;
  }
  if (premido(X_INPUT_GAMEPAD_DPAD_RIGHT)) {
    nav.move_x += 1;
  }
  if (novos & X_INPUT_GAMEPAD_A) {
    nav.accept = true;
  }
  if (novos & X_INPUT_GAMEPAD_B) {
    nav.back = true;
  }
  if (novos & X_INPUT_GAMEPAD_LEFT_SHOULDER) {
    nav.category_prev = true;
  }
  if (novos & X_INPUT_GAMEPAD_RIGHT_SHOULDER) {
    nav.category_next = true;
  }
  if (novos & X_INPUT_GAMEPAD_Y) {
    nav.reset = true;
  }

  if (novos != 0 || repete) {
    next_repeat_ = now + (novos != 0 ? 0.40 : 0.09);
  }
  last_pad_buttons_ = botoes;
}

MclaSettingsDialog::Nav MclaSettingsDialog::GatherInput(ImGuiIO& io) {
  (void)io;
  Nav nav;
  const double now = ImGui::GetTime();

  if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true)) {
    nav.move_y -= 1;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true)) {
    nav.move_y += 1;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true)) {
    nav.move_x -= 1;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)) {
    nav.move_x += 1;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
    nav.accept = true;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    nav.back = true;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Q, false)) {
    nav.category_prev = true;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_E, false)) {
    nav.category_next = true;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_R, false)) {
    nav.reset = true;
  }

  PollGamepad(nav, now);
  return nav;
}

void MclaSettingsDialog::OnDraw(ImGuiIO& io) {
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  const ImVec2 ecra = io.DisplaySize;
  if (ecra.x <= 0.0f || ecra.y <= 0.0f) {
    return;
  }
  // As medidas estao pensadas para 1080p e escalam com a altura.
  const float s = std::clamp(ecra.y / 1080.0f, 0.5f, 3.0f);

  // --- entrada ------------------------------------------------------------
  Nav nav = GatherInput(io);
  auto& categoria = categories_[size_t(category_)];

  if (nav.back) {
    RequestClose();
    return;
  }
  if (nav.reset) {
    ResetCategory();
  }
  const int n_cat = int(categories_.size());
  if (nav.category_prev || nav.category_next) {
    category_ = (category_ + (nav.category_next ? 1 : n_cat - 1)) % n_cat;
    row_ = FirstSelectable(0, 1);
    scroll_ = 0.0f;
    scroll_alvo_ = 0.0f;
    sel_y_ = -1.0f;
    troca_categoria_ = ImGui::GetTime();
    nav.move_y = 0;
  }

  auto& itens = categories_[size_t(category_)].items;
  const int n_itens = int(itens.size());

  if (focus_rail_) {
    if (nav.move_y != 0) {
      category_ = (category_ + nav.move_y + n_cat) % n_cat;
      row_ = FirstSelectable(0, 1);
      scroll_ = 0.0f;
      scroll_alvo_ = 0.0f;
      sel_y_ = -1.0f;
      troca_categoria_ = ImGui::GetTime();
    }
    if (nav.move_x > 0 || nav.accept) {
      focus_rail_ = false;
    }
  } else {
    if (nav.move_y != 0 && n_itens > 0) {
      int i = row_;
      for (int passos = 0; passos < n_itens; ++passos) {
        i += nav.move_y;
        if (i < 0) {
          i = n_itens - 1;
        }
        if (i >= n_itens) {
          i = 0;
        }
        if (itens[size_t(i)].kind != Kind::kSection) {
          break;
        }
      }
      row_ = i;
    }
    if (n_itens > 0) {
      const Item& atual = itens[size_t(std::clamp(row_, 0, n_itens - 1))];
      if (nav.move_x != 0) {
        if (atual.kind == Kind::kAction && nav.move_x < 0) {
          focus_rail_ = true;
        } else {
          ApplyDelta(atual, nav.move_x);
        }
      }
      if (nav.accept) {
        Activate(atual);
      }
    }
  }

  const float dt = io.DeltaTime > 0.0f ? io.DeltaTime : 1.0f / 60.0f;
  const double agora_s = ImGui::GetTime();
  abertura_ = std::min(1.0f, abertura_ + dt * 4.5f);
  const float e_abre = EaseOut(abertura_);
  // Tudo desliza um pouco para o seu lugar enquanto o menu abre.
  const float desliza = (1.0f - e_abre) * 46.0f;

  // --- fundo --------------------------------------------------------------
  // Nao e preto chapado: escurece para o centro e tem vinheta nos cantos, para
  // o painel nao parecer colado por cima da imagem do jogo.
  dl->AddRectFilled(ImVec2(0.0f, 0.0f), ecra, Alfa(kCorFundo, e_abre));
  dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(ecra.x, ecra.y * 0.55f),
                              Alfa(IM_COL32(0, 0, 0, 150), e_abre),
                              Alfa(IM_COL32(0, 0, 0, 150), e_abre), IM_COL32(0, 0, 0, 0),
                              IM_COL32(0, 0, 0, 0));
  dl->AddRectFilledMultiColor(ImVec2(0.0f, ecra.y * 0.45f), ecra, IM_COL32(0, 0, 0, 0),
                              IM_COL32(0, 0, 0, 0), Alfa(IM_COL32(0, 0, 0, 170), e_abre),
                              Alfa(IM_COL32(0, 0, 0, 170), e_abre));

  // --- medidas ------------------------------------------------------------
  const float margem_x = 190.0f * s;
  const float topo = 128.0f * s;
  const float rail_w = 276.0f * s;
  const float rail_h = 54.0f * s;
  const float lista_x = margem_x + rail_w + 26.0f * s;
  const float lista_w = 740.0f * s;
  const float linha_h = 53.0f * s;
  const float passo_h = linha_h + 3.0f * s;
  const float desc_x = lista_x + lista_w + 26.0f * s;
  const float desc_w = std::max(220.0f * s, ecra.x - desc_x - margem_x * 0.6f);
  const float lista_y = topo + 96.0f * s;
  const float fonte_titulo = 44.0f * s;
  const float fonte_linha = 21.0f * s;
  const float fonte_pequena = 17.0f * s;
  const float raio = 7.0f * s;

  // --- cabecalho ----------------------------------------------------------
  {
    const float x = margem_x - desliza;
    Texto(dl, fonte_titulo, ImVec2(x, topo - fonte_titulo * 0.2f),
          Alfa(kCorTextoClaro, e_abre), "Configurações");
    const float w = LarguraTexto(fonte_titulo, "Configurações");
    // Risco ambar por baixo do titulo, a crescer com a abertura.
    dl->AddRectFilled(ImVec2(x, topo + fonte_titulo * 0.95f),
                      ImVec2(x + w * e_abre, topo + fonte_titulo * 0.95f + 3.0f * s),
                      Alfa(kCorAmbar, e_abre), 2.0f * s);
    // Migalha: categoria atual, alinhada com a lista.
    Texto(dl, fonte_pequena, ImVec2(lista_x, topo + fonte_titulo * 0.45f),
          Alfa(kCorTextoApagado, e_abre * 0.9f), categoria.name);
  }

  // --- barra de categorias ------------------------------------------------
  const float rail_x = margem_x - desliza;
  {
    const ImVec2 a(rail_x - 10.0f * s, lista_y - 10.0f * s);
    const ImVec2 b(rail_x + rail_w + 10.0f * s,
                   lista_y + float(n_cat) * (rail_h + 2.0f * s) + 10.0f * s);
    Sombra(dl, a, b, raio, 14.0f * s, e_abre);
    Painel(dl, a, b, Alfa(kCorPainelTopo, e_abre), Alfa(kCorPainel, e_abre), raio);
  }

  // O realce da categoria escolhida desliza entre as entradas em vez de saltar.
  {
    const float alvo = lista_y + float(category_) * (rail_h + 2.0f * s);
    rail_y_ = Suave(rail_y_, alvo, dt, 18.0f);
    const ImVec2 a(rail_x + 6.0f * s, rail_y_);
    const ImVec2 b(rail_x + rail_w - 6.0f * s, rail_y_ + rail_h);
    Painel(dl, a, b, Alfa(kCorPainelClaro, e_abre), Alfa(kCorPainelTopo, e_abre), raio - 2.0f * s);
    // Barra ambar a marcar a escolha; mais acesa quando o foco esta na barra.
    dl->AddRectFilled(ImVec2(a.x, a.y + 8.0f * s), ImVec2(a.x + 4.0f * s, b.y - 8.0f * s),
                      Alfa(focus_rail_ ? kCorAmbarTopo : kCorAmbar, e_abre), 2.0f * s);
  }

  for (int i = 0; i < n_cat; ++i) {
    const ImVec2 a(rail_x, lista_y + float(i) * (rail_h + 2.0f * s));
    const ImVec2 b(a.x + rail_w, a.y + rail_h);
    const bool selecionada = (i == category_);
    const bool sob_rato = DentroDe(io.MousePos, a, b);
    const ImU32 cor = selecionada ? kCorTextoClaro
                                  : (sob_rato ? kCorTextoClaro : kCorTextoApagado);
    TextoNaFaixa(dl, fonte_linha, a.x + 24.0f * s, a.y, rail_h, Alfa(cor, e_abre),
                 categories_[size_t(i)].name);
    if (sob_rato && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      if (category_ != i) {
        troca_categoria_ = agora_s;
      }
      category_ = i;
      row_ = FirstSelectable(0, 1);
      focus_rail_ = true;
      scroll_ = 0.0f;
      scroll_alvo_ = 0.0f;
      sel_y_ = -1.0f;
    }
  }

  // Botao de fechar, preso em baixo da barra (como o "Close Game" do GH3).
  {
    const ImVec2 a(rail_x, lista_y + float(n_cat) * (rail_h + 2.0f * s) + 30.0f * s);
    const ImVec2 b(a.x + rail_w, a.y + rail_h);
    const bool sob_rato = DentroDe(io.MousePos, a, b);
    Sombra(dl, a, b, raio, 8.0f * s, e_abre * 0.8f);
    Painel(dl, a, b, Alfa(sob_rato ? kCorPainelClaro : kCorPainelTopo, e_abre),
           Alfa(kCorPainel, e_abre), raio);
    dl->AddRect(a, b, Alfa(kCorVermelho, e_abre * (sob_rato ? 0.9f : 0.35f)), raio, 0, 1.6f * s);
    TextoNaFaixa(dl, fonte_linha, a.x + 24.0f * s, a.y, rail_h, Alfa(kCorVermelho, e_abre),
                 "Fechar o menu");
    if (sob_rato && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      RequestClose();
      return;
    }
  }

  // --- lista de opcoes ----------------------------------------------------
  const float lista_alt_max = ecra.y - lista_y - 140.0f * s;
  const float altura_total = float(n_itens) * passo_h;
  {
    const float sel_topo = float(row_) * passo_h;
    const float sel_fundo = sel_topo + linha_h;
    if (sel_topo < scroll_alvo_) {
      scroll_alvo_ = sel_topo;
    }
    if (sel_fundo > scroll_alvo_ + lista_alt_max) {
      scroll_alvo_ = sel_fundo - lista_alt_max;
    }
    scroll_alvo_ = std::clamp(scroll_alvo_, 0.0f, std::max(0.0f, altura_total - lista_alt_max));
    scroll_ = Suave(scroll_ < 0.0f ? 0.0f : scroll_, scroll_alvo_, dt, 16.0f);
  }

  // Caixa da lista.
  {
    const ImVec2 a(lista_x - 12.0f * s, lista_y - 12.0f * s);
    const ImVec2 b(lista_x + lista_w + 12.0f * s, lista_y + lista_alt_max + 12.0f * s);
    Sombra(dl, a, b, raio, 16.0f * s, e_abre);
    Painel(dl, a, b, Alfa(kCorPainelTopo, e_abre), Alfa(kCorPainel, e_abre), raio);
  }

  // Escalonado ao trocar de categoria: as linhas entram uma a seguir a outra.
  const float t_cat = float(std::clamp(agora_s - troca_categoria_, 0.0, 1.0));

  dl->PushClipRect(ImVec2(lista_x - 4.0f * s, lista_y),
                   ImVec2(lista_x + lista_w + 4.0f * s, lista_y + lista_alt_max), true);

  // Seletor animado: uma so faixa ambar que percorre a lista. Desenha-se antes
  // dos textos para eles ficarem por cima.
  float sel_alvo_y = lista_y + float(std::clamp(row_, 0, std::max(0, n_itens - 1))) * passo_h -
                     scroll_;
  if (focus_rail_) {
    sel_alvo_y = sel_y_;  // com o foco na barra o seletor fica onde estava
  }
  sel_y_ = Suave(sel_y_, sel_alvo_y, dt, 22.0f);
  sel_h_ = Suave(sel_h_, linha_h, dt, 22.0f);

  for (int i = 0; i < n_itens; ++i) {
    const Item& item = itens[size_t(i)];
    const float y = lista_y + float(i) * passo_h - scroll_;
    if (y + linha_h < lista_y - passo_h || y > lista_y + lista_alt_max + passo_h) {
      continue;
    }
    const float atraso = std::min(0.30f, float(i) * 0.022f);
    const float ei = EaseOut(std::clamp((t_cat - atraso) / 0.26f, 0.0f, 1.0f)) * e_abre;
    if (ei <= 0.01f) {
      continue;
    }
    const float dx = (1.0f - ei) * 34.0f * s;
    const ImVec2 a(lista_x + dx, y);
    const ImVec2 b(lista_x + lista_w + dx, y + linha_h);

    if (item.kind == Kind::kSection) {
      // Cabecalho de seccao: risco fino + rotulo, em vez da barra macica que
      // cortava a lista ao meio.
      const float meio = a.y + linha_h * 0.62f;
      Texto(dl, fonte_pequena, ImVec2(a.x + 6.0f * s, meio - fonte_pequena * 1.25f),
            Alfa(kCorAmbar, ei), item.label);
      const float w = LarguraTexto(fonte_pequena, item.label);
      dl->AddRectFilled(ImVec2(a.x + 6.0f * s + w + 14.0f * s, meio - 1.0f * s),
                        ImVec2(b.x - 6.0f * s, meio + 1.0f * s),
                        Alfa(IM_COL32(90, 92, 100, 255), ei));
      continue;
    }

    Painel(dl, a, b, Alfa(kCorLinhaTopo, ei), Alfa(kCorLinha, ei), raio - 2.0f * s);
  }

  // O seletor por cima das faixas escuras.
  if (!focus_rail_ && n_itens > 0 && sel_y_ > -1.0f) {
    const ImVec2 a(lista_x, sel_y_);
    const ImVec2 b(lista_x + lista_w, sel_y_ + sel_h_);
    const float pulsa = 0.5f + 0.5f * std::sin(float(agora_s) * 3.4f);
    dl->AddRectFilled(ImVec2(a.x - 3.0f * s, a.y - 3.0f * s), ImVec2(b.x + 3.0f * s, b.y + 3.0f * s),
                      Alfa(kCorAmbarTopo, e_abre * (0.14f + 0.10f * pulsa)), raio);
    Painel(dl, a, b, Alfa(kCorAmbarTopo, e_abre), Alfa(kCorAmbar, e_abre), raio - 2.0f * s);
    dl->AddRectFilled(ImVec2(a.x, a.y + 6.0f * s), ImVec2(a.x + 4.0f * s, b.y - 6.0f * s),
                      Alfa(IM_COL32(255, 240, 210, 255), e_abre), 2.0f * s);
  }

  // Segunda passagem: textos, valores e rato.
  for (int i = 0; i < n_itens; ++i) {
    const Item& item = itens[size_t(i)];
    if (item.kind == Kind::kSection) {
      continue;
    }
    const float y = lista_y + float(i) * passo_h - scroll_;
    if (y + linha_h < lista_y - passo_h || y > lista_y + lista_alt_max + passo_h) {
      continue;
    }
    const float atraso = std::min(0.30f, float(i) * 0.022f);
    const float ei = EaseOut(std::clamp((t_cat - atraso) / 0.26f, 0.0f, 1.0f)) * e_abre;
    if (ei <= 0.01f) {
      continue;
    }
    const float dx = (1.0f - ei) * 34.0f * s;
    const ImVec2 a(lista_x + dx, y);
    const ImVec2 b(lista_x + lista_w + dx, y + linha_h);

    // Quanto desta linha esta coberta pelo seletor: da o tom do texto e evita
    // que a cor salte antes de a faixa la chegar.
    const float perto =
        focus_rail_ ? 0.0f
                    : std::clamp(1.0f - std::fabs(sel_y_ - y) / std::max(1.0f, linha_h), 0.0f, 1.0f);
    const ImU32 cor_texto = Alfa(Mistura(kCorTextoClaro, kCorTextoEscuro, perto), ei);

    TextoNaFaixa(dl, fonte_linha, a.x + 18.0f * s, a.y, linha_h, cor_texto, item.label);
    if (item.needs_restart) {
      const float lx = a.x + 18.0f * s + LarguraTexto(fonte_linha, item.label) + 12.0f * s;
      Capsula(dl, fonte_pequena * 0.82f,
              ImVec2(lx, a.y + linha_h * 0.5f - fonte_pequena * 0.68f),
              Alfa(IM_COL32(0, 0, 0, perto > 0.5f ? 55 : 110), ei),
              Alfa(perto > 0.5f ? kCorTextoEscuro : kCorAmbar, ei * 0.95f), "reabrir");
    }

    if (item.kind == Kind::kAction) {
      const char* t = item.action == Action::kSave ? "Enter" : "R";
      const float w = LarguraTexto(fonte_pequena, t) + fonte_pequena;
      Capsula(dl, fonte_pequena, ImVec2(b.x - 24.0f * s - w, a.y + linha_h * 0.5f - fonte_pequena * 0.82f),
              Alfa(IM_COL32(0, 0, 0, 90), ei), cor_texto, t);
      if (DentroDe(io.MousePos, a, b)) {
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
          row_ = i;
          focus_rail_ = false;
          Activate(item);
        }
      }
      continue;
    }

    // Valor ao centro-direita, com uma seta de cada lado.
    const std::string valor = ValueText(item);
    const float meio_y = a.y + linha_h * 0.5f;
    const float r_seta = 13.0f * s;
    const ImVec2 c_esq(b.x - 350.0f * s, meio_y);
    const ImVec2 c_dir(b.x - 24.0f * s - r_seta, meio_y);

    bool pode_menos = true;
    bool pode_mais = true;
    if (item.kind == Kind::kInt) {
      const int v = std::atoi(rex::cvar::GetFlagByName(item.cvar).c_str());
      pode_menos = v > item.min;
      pode_mais = v < item.max;
    } else if (item.kind == Kind::kChoice) {
      const std::string atual = rex::cvar::GetFlagByName(item.cvar);
      pode_menos = !item.values.empty() && atual != item.values.front();
      pode_mais = !item.values.empty() && atual != item.values.back();
    } else if (item.kind == Kind::kSlider) {
      const float fracao = ValorParaFracao(
          float(std::atof(rex::cvar::GetFlagByName(item.cvar).c_str())), item.fmin, item.fmax);
      pode_menos = fracao > 0.001f;
      pode_mais = fracao < 0.999f;
    }
    const float brilho =
        (pulso_row_ == i) ? float(std::clamp((pulso_ate_ - agora_s) / 0.22, 0.0, 1.0)) : 0.0f;
    Seta(dl, c_esq, r_seta, false, pode_menos, brilho);
    Seta(dl, c_dir, r_seta, true, pode_mais, brilho);

    if (item.kind == Kind::kSlider) {
      // Trilho entre as duas setas, com a parte preenchida a mostrar quanto
      // esta ligado, e a percentagem escrita por cima da ponta.
      const float folga = r_seta + 14.0f * s;
      const float x0 = c_esq.x + folga;
      const float x1 = c_dir.x - folga;
      const float altura = 8.0f * s;
      const float topo_barra = meio_y - altura * 0.5f;
      const float fracao = ValorParaFracao(
          float(std::atof(rex::cvar::GetFlagByName(item.cvar).c_str())), item.fmin, item.fmax);
      const ImU32 cor_trilho = Alfa(perto > 0.5f ? IM_COL32(120, 92, 30, 255)
                                                 : IM_COL32(70, 72, 80, 255), ei);
      const ImU32 cor_cheio = Alfa(perto > 0.5f ? kCorTextoEscuro : kCorAmbar, ei);
      dl->AddRectFilled(ImVec2(x0, topo_barra), ImVec2(x1, topo_barra + altura), cor_trilho,
                        altura * 0.5f);
      const float x_ponta = x0 + (x1 - x0) * fracao;
      if (x_ponta > x0 + 1.0f) {
        dl->AddRectFilled(ImVec2(x0, topo_barra), ImVec2(x_ponta, topo_barra + altura), cor_cheio,
                          altura * 0.5f);
      }
      dl->AddCircleFilled(ImVec2(x_ponta, meio_y), altura * 0.95f, cor_cheio, 20);
      const std::string pct = valor;
      const float wp = LarguraTexto(fonte_pequena, pct.c_str());
      TextoNaFaixa(dl, fonte_pequena, std::clamp(x_ponta - wp * 0.5f, x0, x1 - wp),
                   a.y - linha_h * 0.30f, linha_h, cor_texto, pct.c_str());

      // Arrastar com o rato: enquanto o botao esta em baixo e o cursor sobre o
      // trilho, o valor segue o cursor.
      const float alcance_y = linha_h * 0.5f;
      if (ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
          DentroDe(io.MousePos, ImVec2(x0 - r_seta, meio_y - alcance_y),
                   ImVec2(x1 + r_seta, meio_y + alcance_y))) {
        row_ = i;
        focus_rail_ = false;
        const float nova = std::clamp((io.MousePos.x - x0) / std::max(1.0f, x1 - x0), 0.0f, 1.0f);
        rex::cvar::SetFlagByName(item.cvar,
                                 TextoDeFloat(FracaoParaValor(nova, item.fmin, item.fmax)));
      }
    }

    const float w = LarguraTexto(fonte_linha, valor.c_str());
    const float centro = (c_esq.x + c_dir.x) * 0.5f;
    // O valor acabado de mudar sobe um pouco e volta, para se notar a troca.
    const float salto = -brilho * 3.0f * s;
    if (item.kind != Kind::kSlider) {
      TextoNaFaixa(dl, fonte_linha, centro - w * 0.5f, a.y + salto, linha_h, cor_texto,
                   valor.c_str());
    }

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      const float alcance = r_seta + 6.0f * s;
      if (DentroDe(io.MousePos, ImVec2(c_esq.x - alcance, meio_y - alcance),
                   ImVec2(c_esq.x + alcance, meio_y + alcance))) {
        row_ = i;
        focus_rail_ = false;
        ApplyDelta(item, -1);
      } else if (DentroDe(io.MousePos, ImVec2(c_dir.x - alcance, meio_y - alcance),
                          ImVec2(c_dir.x + alcance, meio_y + alcance))) {
        row_ = i;
        focus_rail_ = false;
        ApplyDelta(item, 1);
      } else if (DentroDe(io.MousePos, a, b)) {
        row_ = i;
        focus_rail_ = false;
      }
    }
  }
  dl->PopClipRect();

  // Indicador de deslocamento a direita da lista, so quando ha o que rolar.
  if (altura_total > lista_alt_max) {
    const float trilho_x = lista_x + lista_w + 5.0f * s;
    const float frac = lista_alt_max / altura_total;
    const float pos = scroll_ / std::max(1.0f, altura_total - lista_alt_max);
    const float alt = std::max(30.0f * s, lista_alt_max * frac);
    const float y = lista_y + (lista_alt_max - alt) * std::clamp(pos, 0.0f, 1.0f);
    dl->AddRectFilled(ImVec2(trilho_x, lista_y), ImVec2(trilho_x + 3.0f * s, lista_y + lista_alt_max),
                      Alfa(IM_COL32(255, 255, 255, 26), e_abre), 2.0f * s);
    dl->AddRectFilled(ImVec2(trilho_x, y), ImVec2(trilho_x + 3.0f * s, y + alt),
                      Alfa(kCorAmbar, e_abre), 2.0f * s);
  }

  // --- painel de descricao ------------------------------------------------
  {
    const float cab_h = 44.0f * s;
    const float dx = (1.0f - e_abre) * 46.0f;
    const ImVec2 a(desc_x + dx, lista_y);
    const ImVec2 b(desc_x + desc_w + dx, lista_y + 400.0f * s);
    Sombra(dl, a, b, raio, 16.0f * s, e_abre);
    Painel(dl, a, b, Alfa(kCorPainelTopo, e_abre), Alfa(kCorPainel, e_abre), raio);
    // Cabecalho ambar so no topo, com os cantos de baixo direitos.
    dl->AddRectFilled(a, ImVec2(b.x, a.y + cab_h), Alfa(kCorAmbar, e_abre), raio,
                      ImDrawFlags_RoundCornersTop);
    TextoNaFaixa(dl, fonte_linha, a.x + 18.0f * s, a.y, cab_h, Alfa(kCorTextoEscuro, e_abre),
                 "Descrição");

    const char* texto = categoria.blurb;
    const char* titulo = categoria.name;
    if (!focus_rail_ && n_itens > 0) {
      const Item& atual = itens[size_t(std::clamp(row_, 0, n_itens - 1))];
      if (atual.help && atual.help[0]) {
        texto = atual.help;
        titulo = atual.label;
      }
    }
    float y = a.y + cab_h + 16.0f * s;
    Texto(dl, fonte_linha, ImVec2(a.x + 18.0f * s, y), Alfa(kCorTextoClaro, e_abre), titulo);
    y += fonte_linha * 1.7f;
    dl->AddRectFilled(ImVec2(a.x + 18.0f * s, y - 6.0f * s),
                      ImVec2(b.x - 18.0f * s, y - 4.5f * s),
                      Alfa(IM_COL32(255, 255, 255, 34), e_abre));
    dl->AddText(Fonte(), fonte_pequena, ImVec2(a.x + 18.0f * s, y + 6.0f * s),
                Alfa(kCorTextoApagado, e_abre), texto, nullptr, desc_w - 36.0f * s);
  }

  // --- rodape -------------------------------------------------------------
  {
    float x = margem_x;
    const float y = ecra.y - 78.0f * s + (1.0f - e_abre) * 30.0f;
    const float chip_h = 30.0f * s;
    struct Chip {
      const char* tecla;
      const char* texto;
    };
    const Chip chips[] = {
        {"Setas", "Navegar"},   {"Enter / A", "Alternar"}, {"Esq/Dir", "Mudar valor"},
        {"Q / E / LB / RB", "Categoria"}, {"R / Y", "Restaurar"},       {"Esc / B", "Fechar"},
    };
    for (const Chip& chip : chips) {
      const float w_tecla = LarguraTexto(fonte_pequena, chip.tecla) + 18.0f * s;
      Painel(dl, ImVec2(x, y), ImVec2(x + w_tecla, y + chip_h),
             Alfa(kCorPainelClaro, e_abre), Alfa(kCorPainel, e_abre), chip_h * 0.3f);
      TextoNaFaixa(dl, fonte_pequena, x + 9.0f * s, y, chip_h, Alfa(kCorTextoClaro, e_abre),
                   chip.tecla);
      x += w_tecla + 8.0f * s;
      TextoNaFaixa(dl, fonte_pequena, x, y, chip_h, Alfa(kCorTextoApagado, e_abre), chip.texto);
      x += LarguraTexto(fonte_pequena, chip.texto) + 26.0f * s;
    }
  }

  // --- avisos e estado ----------------------------------------------------
  {
    const float y = ecra.y - 120.0f * s;
    if (!status_.empty() && agora_s < status_until_) {
      const float resta = float(std::clamp(status_until_ - agora_s, 0.0, 1.0));
      Capsula(dl, fonte_pequena, ImVec2(margem_x, y), Alfa(IM_COL32(24, 74, 48, 235), resta),
              Alfa(IM_COL32(150, 235, 185, 255), resta), status_.c_str());
    } else if (!pending_restart_.empty()) {
      std::string lista = "Só vale ao reabrir o jogo: ";
      for (size_t i = 0; i < pending_restart_.size(); ++i) {
        if (i) {
          lista += ", ";
        }
        lista += pending_restart_[i];
      }
      const float pulsa = 0.75f + 0.25f * std::sin(float(agora_s) * 2.6f);
      Capsula(dl, fonte_pequena, ImVec2(margem_x, y), Alfa(IM_COL32(60, 44, 10, 235), e_abre),
              Alfa(kCorAmbar, e_abre * pulsa), lista.c_str());
    }
  }
}
