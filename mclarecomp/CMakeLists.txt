# Midnight Club: Los Angeles -- recompilacao estatica para PC
#
# O boilerplate do SDK vive em generated/rexglue.cmake.
# Construido com o rexglue 0.9.0 do projeto PES 2017 (nao ha copia local do SDK):
#   -DREXSDK_DIR="C:/Users/Luis/Desktop/PES 2017 RECOMP/rexglue-sdk-090"

cmake_minimum_required(VERSION 3.25)
project(mcla LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(generated/rexglue.cmake)

# Sources
set(MCLA_SOURCES
    src/main.cpp
    src/mcla_hooks.cpp
    src/mcla_espelho_regs.cpp
    src/mcla_estado_desenho.cpp
    src/mcla_estado_nativo.cpp
    src/mcla_monitor.cpp
    src/mcla_settings.cpp
    src/mcla_native_gfx.cpp
)

if(WIN32)
    # O .rc traz o icone e a informacao de versao. Sem ele o executavel fica
    # com o icone generico e sem nome nas propriedades do ficheiro.
    add_executable(mcla WIN32 ${MCLA_SOURCES} recursos/midnight.rc)
else()
    add_executable(mcla ${MCLA_SOURCES})
endif()

# O nome que o utilizador ve. O alvo do cmake continua a chamar-se `mcla` para
# nao partir os scripts de build; so muda o nome do ficheiro produzido.
set_target_properties(mcla PROPERTIES OUTPUT_NAME "Midnight Club L.A RECOMP")

# GPU_PLUGINS: o 0.9.0 tirou a emulacao de GPU do runtime e po-la num plugin
# carregavel. Sem colocar o rexgpu-xenos ao lado do exe, todas as chamadas de
# kernel Vd* sao ignoradas ("no GPU emulation loaded"), o ring buffer do jogo
# nunca inicializa e rebenta num assert interno. (Diagnosticado no PES 2017 e
# no Guitar Hero III, ambos com este mesmo SDK.)
rexglue_setup_target(mcla GPU_PLUGINS xenos)

# Lacuna do SDK 0.9.0: rexglue_configure_target() compila src/ui/rex_app.cpp e
# windowed_app_main_sdl.cpp para dentro deste alvo, e esses incluem imgui.h --
# mas rexglue_setup_target() so liga rex::runtime, que nao depende de rexui.
# Como o imgui e PUBLIC em rexui, ligar aqui fornece o include path. Sem isto o
# build falha com "'imgui.h' file not found".
target_link_libraries(mcla PRIVATE rex::ui)

# winmm: timeBeginPeriod/timeEndPeriod, usados pelo MclaApp para tirar os
# tempos de frame da grelha de 15,6 ms do temporizador do Windows.
if(WIN32)
    target_link_libraries(mcla PRIVATE winmm)
endif()

# Nota sobre os hooks midasm (src/mcla_hooks.cpp): NAO e preciso injetar as
# declaracoes com -include. O rexglue 0.9.0 emite ele proprio o
# "extern void MclaFrameDeltaClamp(PPCRegister&);" no topo do ficheiro gerado
# que contem a chamada. O src/mcla_hooks.h existe so para o nosso .cpp e para
# quem for ler o codigo -- as assinaturas tem de bater certo com as emitidas.
