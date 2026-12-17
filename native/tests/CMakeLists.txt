foreach(t test_terrain test_meshopt test_physics test_nav test_data test_anim
          test_profiler test_ecs test_input test_assets test_audio test_csm
          test_net_codec test_net_loopback test_charpipe)
  add_executable(${t} ${t}.cpp)
  target_link_libraries(${t} PRIVATE en_core)
  target_compile_definitions(${t} PRIVATE EN_GAME_ROOT="${NATIVE_GAME_ROOT}")
  add_test(NAME ${t} COMMAND ${t} WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endforeach()
