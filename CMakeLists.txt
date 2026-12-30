cmake_minimum_required(VERSION 3.20)
project(lamflow_llama VERSION 0.12.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(LAMFLOW_LLAMA_BUILD_TESTS "Build lamflow-llama unit and integration tests" ON)
option(LAMFLOW_LLAMA_BUILD_SHARED_PLUGIN "Build dynamic LamFlow plugin library" ON)
option(LAMFLOW_LLAMA_BUILD_STATIC_LIB "Build static lamflow_llama_static library (for Android/iOS embedding)" ON)
option(LAMFLOW_LLAMA_ENABLE_VULKAN "Enable llama.cpp Vulkan GPU backend" OFF)
option(LAMFLOW_LLAMA_ENABLE_CUDA "Enable llama.cpp CUDA GPU backend" OFF)
set(LLAMA_CPP_SOURCE_DIR "" CACHE PATH "Path to a local ggml-org/llama.cpp checkout")
set(LLAMA_CPP_TAG "b13602" CACHE STRING "llama.cpp tag fetched via FetchContent if LLAMA_CPP_SOURCE_DIR is empty")

if(ANDROID)
  # Android embeds plugins statically into the app JNI library.
  set(LAMFLOW_LLAMA_BUILD_SHARED_PLUGIN OFF CACHE BOOL "" FORCE)
  set(LAMFLOW_LLAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
endif()

find_package(lamflow CONFIG REQUIRED)

# Detect LamFlow v0.8.0+ cooperative streaming C API (additive Core ABI v6).
# Inspect flow.h directly so detection works cleanly in cross-compilation (Android NDK)
# and never depends on host linker flags.
get_target_property(_lamflow_inc lamflow::plugin INTERFACE_INCLUDE_DIRECTORIES)
set(LAMFLOW_HAS_CONTINUE_STREAMING_VAL 0)
foreach(_inc IN LISTS _lamflow_inc)
  if(EXISTS "${_inc}/lamflow/flow.h")
    file(READ "${_inc}/lamflow/flow.h" _lamflow_flow_h_text)
    string(FIND "${_lamflow_flow_h_text}" "lamflow_ctx_request_continue" _lamflow_cont_pos)
    if(NOT _lamflow_cont_pos EQUAL -1)
      set(LAMFLOW_HAS_CONTINUE_STREAMING_VAL 1)
    endif()
    break()
  endif()
endforeach()
if(LAMFLOW_HAS_CONTINUE_STREAMING_VAL)
  message(STATUS "lamflow-llama: cooperative streaming continuation (lamflow_ctx_request_continue) ENABLED")
else()
  message(STATUS "lamflow-llama: lamflow_ctx_request_continue not in SDK headers; using inline token streaming fallback")
endif()

# Configure llama.cpp + standalone libmtmd (static, zero OpenSSL/CLI/server/video deps)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_COMMON OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_SERVER OFF CACHE BOOL "" FORCE)
set(LLAMA_BUILD_MTMD ON CACHE BOOL "" FORCE)
set(MTMD_VIDEO OFF CACHE BOOL "" FORCE)
set(LLAMA_OPENSSL OFF CACHE BOOL "" FORCE)
set(LLAMA_CURL OFF CACHE BOOL "" FORCE)
set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
set(GGML_VULKAN ${LAMFLOW_LLAMA_ENABLE_VULKAN} CACHE BOOL "" FORCE)
set(GGML_CUDA ${LAMFLOW_LLAMA_ENABLE_CUDA} CACHE BOOL "" FORCE)
if(APPLE)
  set(GGML_METAL ON CACHE BOOL "" FORCE)
  set(GGML_METAL_EMBED_LIBRARY ON CACHE BOOL "" FORCE)
else()
  set(GGML_METAL OFF CACHE BOOL "" FORCE)
endif()

if(LLAMA_CPP_SOURCE_DIR)
  add_subdirectory("${LLAMA_CPP_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/llama.cpp" EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(
    llama_cpp
    GIT_REPOSITORY https://github.com/ggml-org/llama.cpp.git
    GIT_TAG ${LLAMA_CPP_TAG}
    GIT_SHALLOW TRUE
  )
  FetchContent_MakeAvailable(llama_cpp)
endif()

set(LAMFLOW_LLAMA_WARNING_FLAGS)
if(MSVC)
  list(APPEND LAMFLOW_LLAMA_WARNING_FLAGS /W4)
else()
  list(APPEND LAMFLOW_LLAMA_WARNING_FLAGS -Wall -Wextra -Werror)
endif()

# Dynamic LamFlow Plugin ABI v3 shared library
if(LAMFLOW_LLAMA_BUILD_SHARED_PLUGIN)
  lamflow_add_plugin(lamflow_llama src/plugin.cc)
  target_include_directories(lamflow_llama PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_link_libraries(lamflow_llama PRIVATE llama mtmd)
  target_compile_definitions(lamflow_llama PRIVATE
    LAMFLOW_HAS_CONTINUE_STREAMING=${LAMFLOW_HAS_CONTINUE_STREAMING_VAL}
    LAMFLOW_LLAMA_HAS_MTMD=1
    $<$<BOOL:${MSVC}>:NOMINMAX;_CRT_SECURE_NO_WARNINGS>
  )
  target_compile_options(lamflow_llama PRIVATE ${LAMFLOW_LLAMA_WARNING_FLAGS})
  if(APPLE)
    target_link_options(lamflow_llama PRIVATE
      "-Wl,-exported_symbols_list,${CMAKE_CURRENT_SOURCE_DIR}/cmake/plugin_exports_macos.txt"
    )
  elseif(UNIX)
    target_link_options(lamflow_llama PRIVATE
      -Wl,--exclude-libs,ALL
      "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/cmake/plugin_exports.map"
    )
  endif()
endif()

# Static registration library (for direct C++ / Android / iOS embedding)
if(LAMFLOW_LLAMA_BUILD_STATIC_LIB)
  add_library(lamflow_llama_static STATIC src/plugin_static.cc)
  target_include_directories(lamflow_llama_static PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_link_libraries(lamflow_llama_static PUBLIC lamflow::lamflow llama mtmd)
  target_compile_definitions(lamflow_llama_static PUBLIC
    LAMFLOW_HAS_CONTINUE_STREAMING=${LAMFLOW_HAS_CONTINUE_STREAMING_VAL}
    LAMFLOW_LLAMA_HAS_MTMD=1
  )
  target_compile_definitions(lamflow_llama_static PRIVATE
    $<$<BOOL:${MSVC}>:NOMINMAX;_CRT_SECURE_NO_WARNINGS>
  )
  target_compile_options(lamflow_llama_static PRIVATE ${LAMFLOW_LLAMA_WARNING_FLAGS})
endif()

# Unit & integration tests
if(LAMFLOW_LLAMA_BUILD_TESTS)
  enable_testing()
  find_package(Python3 REQUIRED COMPONENTS Interpreter)

  add_executable(llama_plugin_test tests/llama_plugin_test.cc)
  target_include_directories(llama_plugin_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_link_libraries(llama_plugin_test PRIVATE lamflow::lamflow llama mtmd)
  target_compile_definitions(llama_plugin_test PRIVATE
    LAMFLOW_HAS_CONTINUE_STREAMING=${LAMFLOW_HAS_CONTINUE_STREAMING_VAL}
    LAMFLOW_LLAMA_HAS_MTMD=1
    $<$<BOOL:${MSVC}>:NOMINMAX;_CRT_SECURE_NO_WARNINGS>
  )
  target_compile_options(llama_plugin_test PRIVATE ${LAMFLOW_LLAMA_WARNING_FLAGS})
  if(WIN32)
    foreach(_lamflow_shared_tgt lamflow::lamflow lamflow::core)
      if(TARGET ${_lamflow_shared_tgt})
        get_target_property(_tgt_type ${_lamflow_shared_tgt} TYPE)
        if(_tgt_type STREQUAL "SHARED_LIBRARY")
          add_custom_command(TARGET llama_plugin_test POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
              "$<TARGET_FILE:${_lamflow_shared_tgt}>"
              "$<TARGET_FILE_DIR:llama_plugin_test>"
            COMMENT "Copying ${_lamflow_shared_tgt} DLL next to llama_plugin_test"
          )
        endif()
      endif()
    endforeach()
  endif()

  set(TINY_GGUF_PATH "${CMAKE_BINARY_DIR}/tiny_test_model.gguf")
  add_custom_command(
    OUTPUT "${TINY_GGUF_PATH}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/make_tiny_gguf.py" "${TINY_GGUF_PATH}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/make_tiny_gguf.py"
    COMMENT "Generating deterministic tiny GGUF test model"
  )
  add_custom_target(tiny_gguf_fixture ALL DEPENDS "${TINY_GGUF_PATH}")
  add_dependencies(llama_plugin_test tiny_gguf_fixture)

  add_test(
    NAME llama_plugin_cpp_tests
    COMMAND llama_plugin_test "${TINY_GGUF_PATH}"
  )

  if(TARGET lamflow::cli AND LAMFLOW_LLAMA_BUILD_SHARED_PLUGIN)
    add_test(
      NAME llama_cli_contract_and_pipeline
      COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cli_pipeline.py"
        --cli "$<TARGET_FILE:lamflow::cli>"
        --plugin-dir "$<TARGET_FILE_DIR:lamflow_llama>"
        --model "${TINY_GGUF_PATH}"
    )
  endif()
endif()
