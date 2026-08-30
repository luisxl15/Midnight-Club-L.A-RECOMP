// mcla - monitor de desempenho (F2).
//
// No formato do overlay do Game Porting Toolkit: um bloco compacto no canto,
// com o que a maquina esta a fazer agora, os tempos do quadro, um grafico do
// intervalo entre quadros e as contagens por quadro.
//
// Os numeros nao sao estimados. Vem dos contadores do SDK (rex/perf/counter.h),
// que vivem no rexruntime.dll -- o plugin de GPU incrementa-os do outro lado da
// fronteira das DLLs e o jogo le-os deste lado. O tempo de GPU vem dos
// timestamps escritos na propria lista de comandos do D3D12, nao de um relogio
// da CPU: e o tempo que a placa passou mesmo a trabalhar.
//
// Porque isto existe: a maior parte do que se descobriu a optimizar este jogo
// veio de medir, e quase sempre de medir a coisa que ninguem estava a olhar. Um
// numero de FPS sozinho nunca disse porque e que estava lento.

#pragma once

#include <cstdint>

struct ImGuiIO;

namespace rex::ui {
class ImGuiDrawer;
}

namespace mcla::monitor {

// Cria o painel, que fica registado para sempre e desenha-se so quando esta
// visivel. Chamado uma vez, no arranque.
void Criar(rex::ui::ImGuiDrawer* drawer);

// Liga e desliga o painel (F2 na app).
void Alternar();
bool Visivel();

// Chamado uma vez por quadro do JOGO, do hook do temporizador. Fecha o quadro
// nos contadores (snapshot + zerar) e guarda o intervalo para o grafico.
void FecharQuadro(double intervalo_ms);

// Desenha. Corre na thread da interface, com o ImGui ja iniciado.
void Desenhar(ImGuiIO& io);

}  // namespace mcla::monitor
