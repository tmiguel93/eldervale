# Nucleo headless (sem janela/GPU): dados, terreno, fisica, navegacao, animacao.
add_library(en_core STATIC
  data/game_data.cpp
  terrain/terrain.cpp
  physics/physics.cpp
  nav/nav.cpp
  anim/rig.cpp
  core/profiler.cpp
  core/assets.cpp
  core/input.cpp
  core/audio.cpp
  core/csm.cpp
  core/proc_tex.cpp
  charpipe/char_bake.cpp
  charpipe/baked_character.cpp
  net/protocol.cpp
  net/session.cpp)
target_include_directories(en_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(en_core PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../third_party)
target_link_libraries(en_core PUBLIC
  en_enet en_fastnoise en_cgltf en_miniaudio nlohmann_json::nlohmann_json
  meshoptimizer Jolt Recast Detour ozz_animation ozz_animation_offline)

# Ferramenta offline de personagens (glb -> ozz + evmesh).
add_executable(eldervale_char_bake ../tools/char_bake.cpp)
target_link_libraries(eldervale_char_bake PRIVATE en_core)

# Renderizador bgfx + janela + executavel do jogo.
if(NOT NATIVE_WINDOW_BACKEND STREQUAL "NONE")
  set(EN_PLATFORM_SRC platform/window_x11.cpp)
  if(NATIVE_WINDOW_BACKEND STREQUAL "GLFW")
    set(EN_PLATFORM_SRC platform/window_glfw.cpp)
  endif()
  add_library(en_render STATIC render/renderer.cpp render/shaders_glsl.cpp ${EN_PLATFORM_SRC})
  target_include_directories(en_render PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(en_render PUBLIC en_core bgfx bimg bimg_decode bx)
  if(NATIVE_WINDOW_BACKEND STREQUAL "GLFW")
    target_link_libraries(en_render PUBLIC glfw)
    target_compile_definitions(en_render PUBLIC EN_WINDOW_GLFW=1)
  else()
    target_link_libraries(en_render PUBLIC X11)
    target_compile_definitions(en_render PUBLIC EN_WINDOW_X11=1)
  endif()
  add_executable(eldervale_native game/main.cpp game/iso_camera.cpp)
  target_link_libraries(eldervale_native PRIVATE en_render)
  target_compile_definitions(eldervale_native PRIVATE EN_GAME_ROOT="${NATIVE_GAME_ROOT}")
endif()
