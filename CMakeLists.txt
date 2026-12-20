cmake_minimum_required(VERSION 3.28...3.30)
project(mr-kimbo-fx VERSION 0.7.2 LANGUAGES C)

set(MKFX_OBS_SOURCE_DIR "" CACHE PATH "OBS Studio source checkout")
set(MKFX_OBS_ROOT "" CACHE PATH "OBS Studio for Windows x64")
if(MKFX_OBS_SOURCE_DIR OR MKFX_OBS_ROOT)
  if(NOT WIN32 OR NOT MINGW OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Direct linking to OBS for Windows x64 requires an x64 MinGW toolchain")
  endif()
  set(obs_headers "${MKFX_OBS_SOURCE_DIR}/libobs")
  set(obs_dll "${MKFX_OBS_ROOT}/bin/64bit/obs.dll")
  if(NOT EXISTS "${obs_headers}/obs.h" OR NOT EXISTS "${obs_dll}")
    message(FATAL_ERROR "Set MKFX_OBS_SOURCE_DIR to the OBS headers and MKFX_OBS_ROOT to a compatible OBS installation")
  endif()
  set(OBS_DATA_PATH "data")
  set(OBS_PLUGIN_PATH "obs-plugins/64bit")
  set(OBS_PLUGIN_DESTINATION "${OBS_PLUGIN_PATH}")
  set(OBS_RELEASE_CANDIDATE 0)
  set(OBS_BETA 0)
  configure_file("${obs_headers}/obsconfig.h.in" "${CMAKE_CURRENT_BINARY_DIR}/obsconfig.h" @ONLY)

  add_library(OBS::libobs UNKNOWN IMPORTED)
  set_target_properties(OBS::libobs PROPERTIES
    IMPORTED_LOCATION "${obs_dll}"
    INTERFACE_INCLUDE_DIRECTORIES "${obs_headers};${CMAKE_CURRENT_BINARY_DIR}")
else()
  find_package(libobs CONFIG REQUIRED)
endif()

add_library(mr-kimbo-fx MODULE src/plugin-main.c src/plugin-extra.c src/plugin-upscale.c src/plugin-rcas.c src/plugin-lut.c)
target_link_libraries(mr-kimbo-fx PRIVATE OBS::libobs)
target_compile_features(mr-kimbo-fx PRIVATE c_std_17)
target_compile_definitions(mr-kimbo-fx PRIVATE MKFX_VERSION="${PROJECT_VERSION}")
set_target_properties(mr-kimbo-fx PROPERTIES PREFIX "" OUTPUT_NAME "mr-kimbo-fx")
install(TARGETS mr-kimbo-fx
  RUNTIME DESTINATION "obs-studio/plugins/mr-kimbo-fx/bin/64bit"
  LIBRARY DESTINATION "obs-studio/plugins/mr-kimbo-fx/bin/64bit")
install(DIRECTORY data/ DESTINATION "obs-studio/plugins/mr-kimbo-fx/data")
install(FILES third_party/AMD-FSR1-LICENSE.txt DESTINATION "obs-studio/plugins/mr-kimbo-fx/data/licenses")

include(CTest)
if(BUILD_TESTING)
  add_executable(mkfx-upscale-limits-test tests/upscale-limits-test.c)
  add_test(NAME mkfx-upscale-limits COMMAND mkfx-upscale-limits-test)
  add_executable(mkfx-rcas-strength-test tests/rcas-strength-test.c)
  add_test(NAME mkfx-rcas-strength COMMAND mkfx-rcas-strength-test)
  if(NOT WIN32)
    target_link_libraries(mkfx-upscale-limits-test PRIVATE m)
  endif()
  find_package(Python3 QUIET COMPONENTS Interpreter)
  if(Python3_Interpreter_FOUND)
    add_test(NAME mkfx-fsr-alpha-contract
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fsr-alpha-contract-test.py")
  endif()
  if(MKFX_OBS_ROOT)
    add_executable(mkfx-obs-render-test tests/obs-render-test.c)
    target_link_libraries(mkfx-obs-render-test PRIVATE OBS::libobs)
    set(invalid_data "${CMAKE_CURRENT_BINARY_DIR}/invalid-shader-data")
    configure_file(data/locale/en-US.ini "${invalid_data}/locale/en-US.ini" COPYONLY)
    # A valid effect with Draw and image, but without Glow's uniforms.
    configure_file(data/effects/mkfx-diagnostic.effect "${invalid_data}/effects/mkfx-glow.effect" COPYONLY)
    add_test(NAME mkfx-obs-d3d11 COMMAND mkfx-obs-render-test
      "$<TARGET_FILE:mr-kimbo-fx>" "${CMAKE_CURRENT_SOURCE_DIR}/data" "${MKFX_OBS_ROOT}"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/lut-swap.cube"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/lut-truncated.cube")
    add_test(NAME mkfx-obs-invalid-shader COMMAND mkfx-obs-render-test
      "$<TARGET_FILE:mr-kimbo-fx>" "${invalid_data}" "${MKFX_OBS_ROOT}" invalid-shaders)
    set_tests_properties(mkfx-obs-d3d11 mkfx-obs-invalid-shader PROPERTIES
      WORKING_DIRECTORY "${MKFX_OBS_ROOT}/bin/64bit"
      ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${MKFX_OBS_ROOT}/bin/64bit"
      SKIP_RETURN_CODE 77 TIMEOUT 45)
  endif()
endif()
