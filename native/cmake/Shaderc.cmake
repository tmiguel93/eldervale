# Caminho OFFLINE de shaders (opcional): compila native/shaders/*.sc com o shaderc do bgfx.
# Ligar com -DEV_BUILD_SHADERC=ON (so em maquina com RAM: o shaderc puxa dawn/tint). Desligado por padrao.
# NAO COMPILADO/TESTADO na VM Linux de 3 GB (nem no Windows): e preparacao documentada em native/README.md.
# Saida: <build>/shaders/<perfil>/{vs,fs}_*.bin  (perfis: dx11, glsl, spirv; metal no macOS).
# O renderer procura esses .bin em EN_SHADER_DIR (ou ./shaders ao lado do executavel) antes de usar o GLSL embutido.
if(NOT EV_BUILD_SHADERC)
  return()
endif()
include(${bgfx_cmake_SOURCE_DIR}/cmake/bgfxToolUtils.cmake)
set(EN_SHADER_SRC ${CMAKE_CURRENT_LIST_DIR}/../shaders)
set(EN_SHADER_OUT ${CMAKE_BINARY_DIR}/shaders)
bgfx_compile_shaders(TYPE VERTEX   SHADERS ${EN_SHADER_SRC}/vs_scene.sc ${EN_SHADER_SRC}/vs_shadow.sc ${EN_SHADER_SRC}/vs_fullscreen.sc
  VARYING_DEF ${EN_SHADER_SRC}/varying.def.sc OUTPUT_DIR ${EN_SHADER_OUT} OUT_FILES_VAR EN_VS_BINS)
bgfx_compile_shaders(TYPE FRAGMENT SHADERS ${EN_SHADER_SRC}/fs_scene.sc ${EN_SHADER_SRC}/fs_shadow.sc ${EN_SHADER_SRC}/fs_bright.sc
  ${EN_SHADER_SRC}/fs_blur.sc ${EN_SHADER_SRC}/fs_composite.sc
  VARYING_DEF ${EN_SHADER_SRC}/varying.def.sc OUTPUT_DIR ${EN_SHADER_OUT} OUT_FILES_VAR EN_FS_BINS)
add_custom_target(en_shaders ALL DEPENDS ${EN_VS_BINS} ${EN_FS_BINS})
