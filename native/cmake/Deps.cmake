# Dependencias do motor nativo Eldervale (FetchContent, tags fixas, clone raso).
# Versoes/commits: ver native/THIRD_PARTY.md. Para builds offline/espelhados use
# -DFETCHCONTENT_SOURCE_DIR_<NOME>=<pasta> (ver native/README.md).
include(FetchContent)
set(FETCHCONTENT_QUIET ON)

# ---- bgfx (via bgfx.cmake: bx + bimg + bgfx + shaderc) ----------------------
set(BGFX_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
# Por padrao SEM shaderc (puxa dawn/tint: >2000 TUs): shaders GLSL 4.3 "raw" embutidos (render/shaders_glsl.cpp).
# -DEV_BUILD_SHADERC=ON liga o shaderc (para compilar offline os .sc de native/shaders para D3D11/Vulkan/Metal;
# so faz sentido numa maquina com RAM, ex.: Windows + MSVC). Ver native/README.md.
option(EV_BUILD_SHADERC "Compila o shaderc do bgfx e os shaders .sc offline (desligado por padrao; nao testado na VM)" OFF)
if(EV_BUILD_SHADERC)
  set(BGFX_BUILD_TOOLS ON CACHE BOOL "" FORCE)
  set(BGFX_BUILD_TOOLS_SHADER ON CACHE BOOL "" FORCE)
else()
  set(BGFX_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
  set(BGFX_BUILD_TOOLS_SHADER OFF CACHE BOOL "" FORCE)
endif()
set(BGFX_BUILD_TOOLS_BIN2C OFF CACHE BOOL "" FORCE)
set(BGFX_BUILD_TOOLS_TEXTURE OFF CACHE BOOL "" FORCE)
set(BGFX_BUILD_TOOLS_GEOMETRY OFF CACHE BOOL "" FORCE)
set(BGFX_INSTALL OFF CACHE BOOL "" FORCE)
set(BGFX_WITH_WAYLAND OFF CACHE BOOL "" FORCE)
set(BGFX_CONFIG_VIDEO OFF CACHE BOOL "" FORCE)
FetchContent_Declare(bgfx_cmake
  GIT_REPOSITORY https://github.com/bkaradzic/bgfx.cmake.git
  GIT_TAG v1.176.9687-626 GIT_SHALLOW TRUE GIT_SUBMODULES "")

# ---- Jolt Physics -------------------------------------------------------------
set(TARGET_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(TARGET_HELLO_WORLD OFF CACHE BOOL "" FORCE)
set(TARGET_PERFORMANCE_TEST OFF CACHE BOOL "" FORCE)
set(TARGET_SAMPLES OFF CACHE BOOL "" FORCE)
set(TARGET_VIEWER OFF CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE) # GCC 11 dispara falso-positivo -Werror no HashTable.h
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
FetchContent_Declare(joltphysics
  GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
  GIT_TAG v5.7.0 GIT_SHALLOW TRUE SOURCE_SUBDIR Build)

# ---- Recast / Detour ------------------------------------------------------------
set(RECASTNAVIGATION_DEMO OFF CACHE BOOL "" FORCE)
set(RECASTNAVIGATION_TESTS OFF CACHE BOOL "" FORCE)
set(RECASTNAVIGATION_EXAMPLES OFF CACHE BOOL "" FORCE)
set(RECASTNAVIGATION_DT_POLYREF64 OFF CACHE BOOL "" FORCE)
FetchContent_Declare(recastnavigation
  GIT_REPOSITORY https://github.com/recastnavigation/recastnavigation.git
  GIT_TAG v1.6.0 GIT_SHALLOW TRUE)

# ---- ozz-animation (runtime + offline builder; sem fbx2ozz/gltf2ozz) -------------
set(ozz_build_tools OFF CACHE BOOL "" FORCE)
set(ozz_build_fbx OFF CACHE BOOL "" FORCE)
set(ozz_build_gltf OFF CACHE BOOL "" FORCE)
set(ozz_build_samples OFF CACHE BOOL "" FORCE)
set(ozz_build_howtos OFF CACHE BOOL "" FORCE)
set(ozz_build_tests OFF CACHE BOOL "" FORCE)
set(ozz_build_data OFF CACHE BOOL "" FORCE)
set(ozz_build_postfix OFF CACHE BOOL "" FORCE)
FetchContent_Declare(ozz_animation
  GIT_REPOSITORY https://github.com/guillaumeblanc/ozz-animation.git
  GIT_TAG 0.17.0 GIT_SHALLOW TRUE)

# ---- meshoptimizer ----------------------------------------------------------------
set(MESHOPT_BUILD_DEMO OFF CACHE BOOL "" FORCE)
set(MESHOPT_BUILD_GLTFPACK OFF CACHE BOOL "" FORCE)
set(MESHOPT_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(meshoptimizer
  GIT_REPOSITORY https://github.com/zeux/meshoptimizer.git
  GIT_TAG v1.3 GIT_SHALLOW TRUE)

# ---- ENet (rede UDP; protocolo v2) -------------------------------------------------------
FetchContent_Declare(enet
  GIT_REPOSITORY https://github.com/lsalzman/enet.git
  GIT_TAG v1.3.18 GIT_SHALLOW TRUE)

# ---- header-only: FastNoiseLite, cgltf, nlohmann/json -------------------------------
FetchContent_Declare(fastnoiselite
  GIT_REPOSITORY https://github.com/Auburn/FastNoiseLite.git
  GIT_TAG v1.1.1 GIT_SHALLOW TRUE)
FetchContent_Declare(cgltf
  GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
  GIT_TAG v1.15 GIT_SHALLOW TRUE)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
# miniaudio (header unico, dominio publico/MIT-0): so o .h e usado; o CMakeLists dele nao e adicionado.
FetchContent_Declare(miniaudio
  GIT_REPOSITORY https://github.com/mackron/miniaudio.git
  GIT_TAG 0.11.22 GIT_SHALLOW TRUE SOURCE_SUBDIR no_cmake_here)
FetchContent_Declare(nlohmann_json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG v3.12.0 GIT_SHALLOW TRUE)

# ---- GLFW (so quando a janela GLFW esta ativa) ---------------------------------------
if(NATIVE_WINDOW_BACKEND STREQUAL "GLFW")
  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
  set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(glfw)
endif()

FetchContent_MakeAvailable(enet bgfx_cmake joltphysics recastnavigation ozz_animation
                           meshoptimizer fastnoiselite cgltf miniaudio nlohmann_json)

add_library(en_enet INTERFACE)
target_link_libraries(en_enet INTERFACE enet)
target_include_directories(en_enet SYSTEM INTERFACE ${enet_SOURCE_DIR}/include)
if(WIN32)
  target_link_libraries(en_enet INTERFACE ws2_32 winmm)
endif()
add_library(en_fastnoise INTERFACE)
target_include_directories(en_fastnoise SYSTEM INTERFACE ${fastnoiselite_SOURCE_DIR}/Cpp)
add_library(en_miniaudio INTERFACE)
target_include_directories(en_miniaudio SYSTEM INTERFACE ${miniaudio_SOURCE_DIR})
find_package(Threads REQUIRED)
target_link_libraries(en_miniaudio INTERFACE Threads::Threads ${CMAKE_DL_LIBS})
if(NOT WIN32 AND NOT APPLE)
  target_link_libraries(en_miniaudio INTERFACE m)
endif()
add_library(en_cgltf INTERFACE)
target_include_directories(en_cgltf SYSTEM INTERFACE ${cgltf_SOURCE_DIR})
