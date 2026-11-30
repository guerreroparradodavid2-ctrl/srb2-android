cmake_minimum_required(VERSION 3.22.1)
project(srb2 C)

# raiz del repositorio: android/app/src/main/cpp -> 5 niveles arriba
get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../.." ABSOLUTE)

file(GLOB ENGINE_SRC "${ROOT}/engine/*.c")
# r_draw8.c / r_draw16.c son plantillas que se incluyen desde otros archivos; qmus2mid_sdl.c es de SDL;
# i_tcp.c es la red por sockets (en Android solo hay partida de un jugador, ver I_InitNetwork en i_port.c)
list(FILTER ENGINE_SRC EXCLUDE REGEX "(qmus2mid_sdl|r_draw16|r_draw8|i_tcp)\\.c$")

add_library(srb2 SHARED ${ENGINE_SRC} "${ROOT}/platform/i_port.c" "${ROOT}/platform/snd_mixer.c" srb2_jni.c)

target_include_directories(srb2 PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/compat" "${ROOT}/engine" "${ROOT}/platform")
target_compile_definitions(srb2 PRIVATE LINUX NORMALUNIX)
# codigo C de 1999: dialecto gnu89, "char" con signo, sin optimizaciones por alias, "common" permitido
target_compile_options(srb2 PRIVATE
    -std=gnu89 -O2 -fno-strict-aliasing -fwrapv -fcommon -fsigned-char
    -w -Wno-error -Wno-error=format-security -Wno-format-security -U_FORTIFY_SOURCE)
target_link_libraries(srb2 m log)
