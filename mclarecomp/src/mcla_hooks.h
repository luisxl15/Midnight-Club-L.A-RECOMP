// mcla - hooks a meio de funcao (midasm)
//
// So DECLARACOES: este ficheiro e injetado com -include em cada ficheiro do
// codigo gerado (ver CMakeLists.txt), porque o rexglue 0.9.0 emite a chamada ao
// hook sem emitir nenhum #include para ela. Manter leve e sem dependencias
// alem do contexto PPC.
//
// As fronteiras e o porque de cada um estao em config/mcla_hooks.toml.

#pragma once

#include <rex/ppc/context.h>

// 0x821BDAB0, depois de `subf r8,r10,r11`: teto aos ticks decorridos.
void MclaFrameDeltaClamp(PPCRegister& r8);

// 0x821BDB58: true salta o bloco de timestep fixo (goto loc_821BDC34).
bool MclaUseRealDelta();

// 0x821BDB90, depois de `lfs f11,0x20(r3)`: troca o passo fixo pelo delta medido.
void MclaFixedStepPath(PPCRegister& r3, PPCRegister& f11);

// 0x821D5510: true salta o ciclo de dcbf/dcbst inteiro.
bool MclaFlushDataCache();

// --- opcoes graficas -------------------------------------------------------
// 0x8260D0B8 e 0x8260D0D4: true poe r3 a 0 e salta a chamada que calcula o
// desfoque de movimento.
bool MclaMotionBlurA(PPCRegister& r3);
bool MclaMotionBlurB(PPCRegister& r3);

// 0x822E4B80, depois de `lwz r11,4(r10)`: forca 1 amostra quando o MSAA do
// jogo esta desligado.
void MclaMsaaSamples(PPCRegister& r11);

// 0x8230C87C: true salta o desenho das sombras da folhagem.
bool MclaFoliageShadows();


// Transicoes do mcCineScript: onde o jogo anuncia que uma cutscene comecou,
// acabou ou foi saltada. Ver config/mcla_hooks.toml, seccao 11.
void MclaCutsceneComecou();
void MclaCutsceneAcabou();
void MclaCutsceneSaltada();


// Contadores de emissao de desenho do jogo (ver seccao 12 do manifesto).
void MclaDrawA();  // DRAW_INDX     sub_82413068
void MclaDrawB();  // DRAW_INDX_2   sub_82417538
void MclaDrawC();  // DRAW_INDX_2   sub_82417538
void MclaDrawD();  // DRAW_INDX_2   sub_82418350
void MclaDrawE();  // DRAW_INDX     sub_8241CD88
void MclaDrawF();  // DRAW_INDX     sub_8241D230
void MclaDrawG();  // DRAW_INDX     sub_8241D620
void MclaDrawH();  // DRAW_INDX_2   sub_82422488

void MclaDrawI();  // DRAW_INDX     sub_8241CD88 (outro ramo)
void MclaDrawJ();  // DRAW_INDX     sub_8241D230 (outro ramo)
void MclaDrawK();  // DRAW_INDX     sub_8241D620 (outro ramo)
void MclaDrawL();  // DRAW_INDX_2   sub_82422488 (outro ramo)
void MclaDrawM();  // DRAW_INDX_2
void MclaDrawN();  // DRAW_INDX_2

// 0x8241D628: argumentos do desenho principal (ver seccao 13 do manifesto).
void MclaDrawArgs(PPCRegister& r3, PPCRegister& r4, PPCRegister& r5, PPCRegister& r6,
                  PPCRegister& r7);

// 0x82413668: argumentos da funcao de estado principal (seccao 14).
void MclaEstado(PPCRegister& r3, PPCRegister& r4, PPCRegister& r5, PPCRegister& r6,
                PPCRegister& r7);

// 0x82424678: descarregador de estado (seccao 15).
void MclaFlushEstado(PPCRegister& r3, PPCRegister& r4);

// 0x82420BB4: constantes de shader (seccao 16).
void MclaConstShader(PPCRegister& r3, PPCRegister& r4, PPCRegister& r5, PPCRegister& r6,
                     PPCRegister& r7);

// 0x821C06EC: fim do registo de uma opcao de programador; r3 tem o no.
void MclaDevOptionRegistered(PPCRegister& r3);

// 0x8260EBB8: entrada do composite de DoF; r3 tem o objeto. Zera o vetor de
// circulo-de-confusao quando o desfoque esta desligado.
void MclaDofComposite(PPCRegister& r3);
