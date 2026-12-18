# Mimea Studio: Dear ImGui (docking) + GLFW + OpenGL 3.3. Third-party code is fetched at configure time
# (pinned versions, never vendored). Licences: ImGui MIT, GLFW zlib, glad MIT (GLFW deps), stb public
# domain/MIT, Lucide ISC, Inter OFL-1.1, nativefiledialog-extended zlib (see THIRD_PARTY.md).
include(FetchContent)
set(FETCHCONTENT_QUIET ON)

FetchContent_Declare(glfw URL https://github.com/glfw/glfw/archive/refs/tags/3.4.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)  # X11 only on Linux: fewer system packages
FetchContent_Declare(imgui URL https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1-docking.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON)
FetchContent_Declare(stb URL https://github.com/nothings/stb/archive/21866938dc8288aec83f31bb02e655a0d3847cd7.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON)
FetchContent_Declare(lucide URL https://registry.npmjs.org/lucide-static/-/lucide-static-1.94.0.tgz DOWNLOAD_EXTRACT_TIMESTAMP ON)
FetchContent_Declare(nfd URL https://github.com/btzy/nativefiledialog-extended/archive/refs/tags/v1.4.1.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON)
set(NFD_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(NFD_INSTALL OFF CACHE BOOL "" FORCE)
set(NFD_PORTAL ON CACHE BOOL "" FORCE)    # Linux: xdg-desktop-portal over D-Bus instead of GTK3
set(NFD_WAYLAND OFF CACHE BOOL "" FORCE)  # the studio window is X11 (GLFW_BUILD_WAYLAND OFF)
FetchContent_MakeAvailable(glfw imgui stb lucide nfd)

set(MIMEA_ASSETS "${CMAKE_BINARY_DIR}/studio_assets")
file(MAKE_DIRECTORY "${MIMEA_ASSETS}")
if(NOT EXISTS "${MIMEA_ASSETS}/InterVariable.ttf")
  file(DOWNLOAD https://github.com/rsms/inter/raw/v4.1/docs/font-files/InterVariable.ttf "${MIMEA_ASSETS}/InterVariable.ttf"
       STATUS _inter_status TLS_VERIFY ON)
  list(GET _inter_status 0 _inter_code)
  if(NOT _inter_code EQUAL 0)
    message(WARNING "Inter font download failed (${_inter_status}); the studio falls back to ImGui's built-in font")
    file(REMOVE "${MIMEA_ASSETS}/InterVariable.ttf")
  endif()
endif()
configure_file("${lucide_SOURCE_DIR}/font/lucide.ttf" "${MIMEA_ASSETS}/lucide.ttf" COPYONLY)

# Dear ImGui (core + GLFW/OpenGL3 backends). IMGUI_USER_CONFIG keeps IM_ASSERT on in release builds.
add_library(mimea_imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp ${imgui_SOURCE_DIR}/imgui_demo.cpp ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp)
target_include_directories(mimea_imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/misc/cpp ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(mimea_imgui PUBLIC IMGUI_USER_CONFIG="imconfig_mimea.h")

# UI and state, no windowing or GL: shared by the app and the headless tests.
add_library(mimea_studio_ui STATIC app_state.cpp ui.cpp theme.cpp platform.cpp widgets.cpp)
target_include_directories(mimea_studio_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${stb_SOURCE_DIR})
target_link_libraries(mimea_studio_ui PUBLIC mimea_core mimea_imgui)
target_compile_definitions(mimea_studio_ui PUBLIC MIMEA_REPO_DIR="${CMAKE_SOURCE_DIR}")

add_executable(mimea_studio WIN32 main.cpp viewport.cpp dialogs_native.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(mimea_studio PRIVATE ${imgui_SOURCE_DIR}/backends ${glfw_SOURCE_DIR}/deps)
target_link_libraries(mimea_studio PRIVATE mimea_studio_ui glfw nfd)
if(APPLE)
  target_link_libraries(mimea_studio PRIVATE "-framework OpenGL")
elseif(WIN32)
  target_link_libraries(mimea_studio PRIVATE opengl32)
  set_target_properties(mimea_studio PROPERTIES WIN32_EXECUTABLE OFF)  # keep the console for logs
endif()
add_custom_command(TARGET mimea_studio POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${MIMEA_ASSETS}" "$<TARGET_FILE_DIR:mimea_studio>/studio_assets")

if(BUILD_TESTING)
  add_executable(mimea_studio_tests studio_tests.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_null.cpp)
  target_include_directories(mimea_studio_tests PRIVATE ${imgui_SOURCE_DIR}/backends)
  target_link_libraries(mimea_studio_tests PRIVATE mimea_studio_ui)
  target_compile_definitions(mimea_studio_tests PRIVATE MIMEA_ASSETS_DIR="${MIMEA_ASSETS}")
  add_test(NAME studio_headless COMMAND mimea_studio_tests)
endif()
