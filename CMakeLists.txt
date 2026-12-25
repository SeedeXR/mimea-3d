cmake_minimum_required(VERSION 3.16)
# Downloaded archives get the extraction time as timestamp (CMake >= 3.24). Set as a policy, not the
# DOWNLOAD_EXTRACT_TIMESTAMP option: CMake 3.16-3.23 would read that option as an extra URL and fail.
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
# VERSION (repo root) is the single source of truth for the version number.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" MIMEA_VERSION LIMIT_COUNT 1)
string(STRIP "${MIMEA_VERSION}" MIMEA_VERSION)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest macOS Mimea runs on (Big Sur)")  # before project()
project(mimea VERSION ${MIMEA_VERSION} LANGUAGES CXX)
# Reproducible, privacy-safe binaries: __FILE__ and debug paths are written relative to the source and
# build trees, never as the build machine's absolute paths (e.g. a home folder).
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  add_compile_options("-ffile-prefix-map=${CMAKE_SOURCE_DIR}/=" "-ffile-prefix-map=${CMAKE_BINARY_DIR}/=")
endif()
if(APPLE)
  enable_language(OBJCXX)  # studio/platform_mac.mm (Finder open-document handler)
endif()
configure_file(src/version.h.in "${CMAKE_BINARY_DIR}/generated/mimea_version.h" @ONLY)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Autodesk FBX SDK: the FBX backend. Proprietary (free) - install it yourself, never vendor it.
option(MIMEA_WITH_FBXSDK "Build FBX export with the Autodesk FBX SDK" ON)
set(FBXSDK_ROOT "$ENV{FBXSDK_ROOT}" CACHE PATH "Autodesk FBX SDK directory (contains include/ and lib/)")

# stb_image_write (public domain, pinned): compressed PNGs for impostors and generated leaf textures.
include(FetchContent)
FetchContent_Declare(stb URL https://github.com/nothings/stb/archive/21866938dc8288aec83f31bb02e655a0d3847cd7.tar.gz)
FetchContent_MakeAvailable(stb)

add_library(mimea_core STATIC
  src/species.cpp src/generator.cpp src/flow.cpp src/scatter.cpp src/export_gltf.cpp src/export_text.cpp src/export_fbx.cpp src/impostor.cpp src/log.cpp src/params.cpp
  src/leaftex.cpp src/barktex.cpp src/png_stb.cpp)
target_include_directories(mimea_core PUBLIC src "${CMAKE_BINARY_DIR}/generated")
target_include_directories(mimea_core SYSTEM PRIVATE "${stb_SOURCE_DIR}")
if(MSVC)
  set_source_files_properties(src/png_stb.cpp PROPERTIES COMPILE_OPTIONS "/W0")
else()
  set_source_files_properties(src/png_stb.cpp PROPERTIES COMPILE_OPTIONS "-w")
endif()
find_package(Threads REQUIRED)
target_link_libraries(mimea_core PUBLIC Threads::Threads)
if(MSVC)
  target_compile_options(mimea_core PRIVATE /W4 /permissive-)
  target_compile_definitions(mimea_core PUBLIC _CRT_SECURE_NO_WARNINGS NOMINMAX)  # portable fopen; no min/max macros
else()
  target_compile_options(mimea_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(MIMEA_WITH_FBXSDK)
  if(NOT FBXSDK_ROOT)  # newest default install location per platform
    file(GLOB _fbx_candidates
      "/Applications/Autodesk/FBX SDK/*"
      "C:/Program Files/Autodesk/FBX/FBX SDK/*"
      "/usr/autodesk/fbxsdk*" "/opt/fbxsdk*" "$ENV{HOME}/fbxsdk*")
    list(SORT _fbx_candidates)
    list(REVERSE _fbx_candidates)
    foreach(_c IN LISTS _fbx_candidates)
      if(EXISTS "${_c}/include/fbxsdk.h")
        set(FBXSDK_ROOT "${_c}" CACHE PATH "" FORCE)
        break()
      endif()
    endforeach()
  endif()
  # Static library: one self-contained mimea binary, no SDK dylib to ship.
  if(WIN32)
    # SDK 2020.3.9 (vs2022 installer, listed with 7-Zip): lib/x64/release and lib/arm64/release; older SDKs had
    # lib/vs20xx/x64/release.
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|arm64|aarch64")
      set(_fbx_arch arm64)
    else()
      set(_fbx_arch x64)
    endif()
    file(GLOB_RECURSE _fbx_lib "${FBXSDK_ROOT}/lib/${_fbx_arch}/release/libfbxsdk-md.lib" "${FBXSDK_ROOT}/lib/*/${_fbx_arch}/release/libfbxsdk-md.lib")
  else()
    # macOS: lib/clang/release/libfbxsdk.a; Linux: lib/release/libfbxsdk.a (verified with SDK 2020.3.9 in Docker)
    file(GLOB_RECURSE _fbx_lib "${FBXSDK_ROOT}/lib/*/release/libfbxsdk.a" "${FBXSDK_ROOT}/lib/release/libfbxsdk.a")
    list(FILTER _fbx_lib EXCLUDE REGEX "/legacy/")
  endif()
  if(NOT EXISTS "${FBXSDK_ROOT}/include/fbxsdk.h" OR NOT _fbx_lib)
    message(FATAL_ERROR "Autodesk FBX SDK not found. Install it from https://aps.autodesk.com/developer/overview/fbx-sdk "
                        "and pass -DFBXSDK_ROOT=<dir>, or build without FBX: -DMIMEA_WITH_FBXSDK=OFF")
  endif()
  list(GET _fbx_lib 0 _fbx_lib)
  message(STATUS "FBX SDK: ${_fbx_lib}")
  target_compile_definitions(mimea_core PRIVATE MIMEA_WITH_FBXSDK FBXSDK_SHARED=0)
  target_include_directories(mimea_core SYSTEM PRIVATE "${FBXSDK_ROOT}/include")
  target_link_libraries(mimea_core PRIVATE "${_fbx_lib}")
  if(APPLE)
    target_link_libraries(mimea_core PRIVATE xml2 z iconv "-framework CoreFoundation")
  elseif(WIN32)
    get_filename_component(_fbx_dir "${_fbx_lib}" DIRECTORY)
    target_link_libraries(mimea_core PRIVATE "${_fbx_dir}/libxml2-md.lib" "${_fbx_dir}/zlib-md.lib" wininet)
  else()
    target_link_libraries(mimea_core PRIVATE xml2 z dl pthread)
  endif()
endif()

add_executable(mimea src/main.cpp)
if(MSVC)
  target_sources(mimea PRIVATE packaging/windows/utf8.manifest)
endif()
target_link_libraries(mimea PRIVATE mimea_core $<$<PLATFORM_ID:Windows>:psapi>)

include(CTest)
if(BUILD_TESTING)
  add_executable(mimea_tests tests/tests.cpp)
  target_link_libraries(mimea_tests PRIVATE mimea_core)
  target_include_directories(mimea_tests SYSTEM PRIVATE "${stb_SOURCE_DIR}")  # stb_image: decode written PNGs
  target_compile_definitions(mimea_tests PRIVATE MIMEA_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  if(MIMEA_WITH_FBXSDK)
    target_compile_definitions(mimea_tests PRIVATE MIMEA_WITH_FBXSDK)
    target_include_directories(mimea_tests SYSTEM PRIVATE "${FBXSDK_ROOT}/include")
  endif()
  # Independent groups of one binary: run them side by side with `ctest -j`. Regression = every preset, in shards.
  foreach(_g core mesh export)
    add_test(NAME unit_${_g} COMMAND mimea_tests ${_g})
  endforeach()
  foreach(_k RANGE 0 3)
    add_test(NAME regression_${_k} COMMAND mimea_tests regression ${_k} 4)
    set_tests_properties(regression_${_k} PROPERTIES PROCESSORS 2)  # timed: two tests on one physical core slow each other
    add_test(NAME validity_${_k} COMMAND mimea_tests validity ${_k} 4)
  endforeach()
  add_test(NAME cli_render COMMAND mimea render ${CMAKE_SOURCE_DIR}/presets/oak.species -o ${CMAKE_BINARY_DIR}/eyes/oak_lods.png --lod all --view iso --size 128)
  add_test(NAME cli_verify_pass COMMAND mimea verify ${CMAKE_SOURCE_DIR}/presets/oak.species -o ${CMAKE_BINARY_DIR}/verify --json)
  set_tests_properties(cli_verify_pass PROPERTIES PASS_REGULAR_EXPRESSION "\"pass\": true")
  add_test(NAME cli_verify_fail COMMAND mimea verify ${CMAKE_SOURCE_DIR}/presets/oak.species -o ${CMAKE_BINARY_DIR}/verify_fail --max-tris 10 --json)
  set_tests_properties(cli_verify_fail PROPERTIES PASS_REGULAR_EXPRESSION "\"pass\": false.*\"name\": \"lod0_triangles\", \"ok\": false")
  add_test(NAME cli_version COMMAND mimea --version)
  set_tests_properties(cli_version PROPERTIES PASS_REGULAR_EXPRESSION "mimea ${MIMEA_VERSION}")
  add_test(NAME cli_batch COMMAND mimea batch ${CMAKE_SOURCE_DIR}/presets -o ${CMAKE_BINARY_DIR}/batch -f glb -j 4)
  add_test(NAME cli_smoke COMMAND mimea ${CMAKE_SOURCE_DIR}/presets/oak.species -o ${CMAKE_BINARY_DIR}/smoke -f glb,usda,obj --json)
  find_package(Python3 COMPONENTS Interpreter)
  if(Python3_FOUND)
    add_test(NAME mcp_e2e COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tests/test_mcp.py $<TARGET_FILE:mimea>)
    add_test(NAME cli_safety COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tests/test_cli_safety.py $<TARGET_FILE:mimea>)
    add_test(NAME cli_portable COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tests/test_cli_portable.py $<TARGET_FILE:mimea>)
    add_test(NAME flow_copies COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tests/test_flow_copies.py)
    # Optional: the Blender wind integration, only where Blender is installed
    find_program(BLENDER_EXECUTABLE NAMES blender Blender PATHS /Applications/Blender.app/Contents/MacOS)
    if(BLENDER_EXECUTABLE)
      add_test(NAME blender_wind COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tests/test_blender_wind.py
               $<TARGET_FILE:mimea> ${BLENDER_EXECUTABLE})
      # glb/fbx/usda import: LODs, per-part materials, images, vertex colours, wind UV + modifier
      add_test(NAME blender_import COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tests/test_blender_import.py
               $<TARGET_FILE:mimea> ${BLENDER_EXECUTABLE} ${CMAKE_SOURCE_DIR}/datasets)
    endif()
    # Optional: the Maya integration (mayapy + fbxmaya + mayaUsd), only where Maya is installed
    find_program(MAYAPY_EXECUTABLE NAMES mayapy
                 PATHS /Applications/Autodesk/maya2027/Maya.app/Contents/bin /Applications/Autodesk/maya2026/Maya.app/Contents/bin
                       /Applications/Autodesk/maya2025/Maya.app/Contents/bin /usr/autodesk/maya2027/bin
                       "C:/Program Files/Autodesk/Maya2027/bin" NO_DEFAULT_PATH)
    if(MAYAPY_EXECUTABLE)
      add_test(NAME maya_import COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tests/test_maya_import.py
               $<TARGET_FILE:mimea> ${MAYAPY_EXECUTABLE} ${CMAKE_SOURCE_DIR}/datasets)
      add_test(NAME maya_wind COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tests/test_maya_wind.py
               $<TARGET_FILE:mimea> ${MAYAPY_EXECUTABLE})
    endif()
    # One Blender and one Maya at a time: several at once would exhaust memory on small machines.
    foreach(_t blender_wind blender_import maya_import maya_wind)
      if(TEST ${_t})
        string(REGEX REPLACE "_.*" "" _app ${_t})
        set_tests_properties(${_t} PROPERTIES RESOURCE_LOCK ${_app})
      endif()
    endforeach()
    # Crown radius / height vs Tallo genus p5-p95; skips (passes) without datasets/traits/Tallo.csv.
    add_test(NAME allometry_tallo COMMAND Python3::Interpreter -I ${CMAKE_SOURCE_DIR}/tests/test_allometry.py
             $<TARGET_FILE:mimea> ${CMAKE_SOURCE_DIR}/datasets)
    # Without the application or the data these print a line starting with SKIP: report skipped, not passed.
    foreach(_t blender_wind blender_import maya_import maya_wind cli_portable allometry_tallo)
      if(TEST ${_t})
        set_tests_properties(${_t} PROPERTIES SKIP_REGULAR_EXPRESSION "(^|\n)SKIP")
      endif()
    endforeach()
  endif()
endif()

option(MIMEA_BUILD_MAYA_PLUGIN "Build the compiled Maya wind deformer when a Maya install is found" ON)
if(MIMEA_BUILD_MAYA_PLUGIN)
  add_subdirectory(integrations/maya/plugin)
endif()

option(MIMEA_BUILD_STUDIO "Build Mimea Studio (Dear ImGui, fetches GLFW/ImGui/stb/fonts)" ON)
if(MIMEA_BUILD_STUDIO)
  add_subdirectory(studio)
endif()

include(cmake/Packaging.cmake)  # install layout + installers (dmg / NSIS / deb)
