# Mimea Studio: Dear ImGui (docking) + GLFW + OpenGL 3.3. Third-party code is fetched at configure time
# (pinned versions, never vendored). Licences: ImGui MIT, GLFW zlib, glad MIT (GLFW deps), stb public
# domain/MIT, Lucide ISC, Inter OFL-1.1, nativefiledialog-extended zlib (see THIRD_PARTY.md).
include(FetchContent)
set(FETCHCONTENT_QUIET ON)

FetchContent_Declare(glfw URL https://github.com/glfw/glfw/archive/refs/tags/3.4.tar.gz)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)  # X11 only on Linux: fewer system packages
FetchContent_Declare(imgui URL https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1-docking.tar.gz)
FetchContent_Declare(stb URL https://github.com/nothings/stb/archive/21866938dc8288aec83f31bb02e655a0d3847cd7.tar.gz)
FetchContent_Declare(lucide URL https://registry.npmjs.org/lucide-static/-/lucide-static-1.94.0.tgz)
FetchContent_Declare(nfd URL https://github.com/btzy/nativefiledialog-extended/archive/refs/tags/v1.4.1.tar.gz)
set(NFD_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(NFD_INSTALL OFF CACHE BOOL "" FORCE)
set(NFD_PORTAL ON CACHE BOOL "" FORCE)    # Linux: xdg-desktop-portal over D-Bus instead of GTK3
set(NFD_WAYLAND OFF CACHE BOOL "" FORCE)  # the studio window is X11 (GLFW_BUILD_WAYLAND OFF)
FetchContent_MakeAvailable(glfw imgui stb lucide nfd)

set(MIMEA_ASSETS "${CMAKE_BINARY_DIR}/studio_assets")
file(MAKE_DIRECTORY "${MIMEA_ASSETS}")
if(NOT EXISTS "${MIMEA_ASSETS}/InterVariable.ttf")
  # Two hosts for the same file: GitHub sometimes refuses shared CI machines, however often they ask.
  foreach(_url https://github.com/rsms/inter/raw/v4.1 https://cdn.jsdelivr.net/gh/rsms/inter@v4.1
               https://github.com/rsms/inter/raw/v4.1 https://cdn.jsdelivr.net/gh/rsms/inter@v4.1)
    file(DOWNLOAD ${_url}/docs/font-files/InterVariable.ttf "${MIMEA_ASSETS}/InterVariable.ttf" STATUS _inter_status TLS_VERIFY ON)
    list(GET _inter_status 0 _inter_code)
    if(_inter_code EQUAL 0)
      file(SHA256 "${MIMEA_ASSETS}/InterVariable.ttf" _inter_sha)
      if(_inter_sha STREQUAL 4989b125924991b90d05b2d16e0e388c48f7d5bb8b30539bbf9c755278d0ccaf)
        break()
      endif()
      set(_inter_code 1)
      set(_inter_status "wrong checksum")
    endif()
    execute_process(COMMAND ${CMAKE_COMMAND} -E sleep 2)
  endforeach()
  if(NOT _inter_code EQUAL 0)
    message(WARNING "Inter font download failed (${_inter_status}); the studio falls back to ImGui's built-in font")
    file(REMOVE "${MIMEA_ASSETS}/InterVariable.ttf")
  endif()
endif()
configure_file("${lucide_SOURCE_DIR}/font/lucide.ttf" "${MIMEA_ASSETS}/lucide.ttf" COPYONLY)
foreach(_s 16 32 48 128 256)  # window icon sizes + the in-app logo (branding/icons, made by scripts/make_icons.sh)
  configure_file("${CMAKE_SOURCE_DIR}/branding/icons/png/mimea-${_s}.png" "${MIMEA_ASSETS}/mimea-${_s}.png" COPYONLY)
endforeach()

# Dear ImGui (core + GLFW/OpenGL3 backends). IMGUI_USER_CONFIG keeps IM_ASSERT on in release builds.
add_library(mimea_imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp ${imgui_SOURCE_DIR}/imgui_demo.cpp ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp)
target_include_directories(mimea_imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/misc/cpp ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(mimea_imgui PUBLIC IMGUI_USER_CONFIG="imconfig_mimea.h")

# UI and state, no windowing or GL: shared by the app and the headless tests.
add_library(mimea_studio_ui STATIC app_state.cpp ui.cpp theme.cpp platform.cpp widgets.cpp downloader.cpp)
target_include_directories(mimea_studio_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${stb_SOURCE_DIR})
target_link_libraries(mimea_studio_ui PUBLIC mimea_core mimea_imgui)
# The public Mimea dataset (Hugging Face). The studio downloads it in-app ("Set up datasets" > Download)
# and links its page. Forks can point at their own copy; an empty repo hides the in-app download.
set(MIMEA_DATASET_REPO "alexmkwizu/mimea-3d-assets" CACHE STRING "Hugging Face dataset repo (owner/name) for the in-app download")
set(MIMEA_DATASET_URL "https://huggingface.co/datasets/${MIMEA_DATASET_REPO}" CACHE STRING "Dataset page shown in the studio")
# Development fallback: the app finds presets/ and datasets/ in this source tree. Release packages turn it
# off so no build-machine path is compiled into shipped binaries.
option(MIMEA_DEV_PATHS "Let the studio fall back to presets/datasets in the source tree (development)" ON)
set(_repo "")
if(MIMEA_DEV_PATHS)
  set(_repo "${CMAKE_SOURCE_DIR}")
endif()
target_compile_definitions(mimea_studio_ui PUBLIC MIMEA_REPO_DIR="${_repo}" MIMEA_DATASET_URL="${MIMEA_DATASET_URL}" MIMEA_DATASET_REPO="${MIMEA_DATASET_REPO}")

add_executable(mimea_studio WIN32 main.cpp viewport.cpp dialogs_native.cpp $<$<PLATFORM_ID:Darwin>:platform_mac.mm>
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(mimea_studio PRIVATE ${imgui_SOURCE_DIR}/backends ${glfw_SOURCE_DIR}/deps)
target_link_libraries(mimea_studio PRIVATE mimea_studio_ui glfw nfd)
# Product identity per platform: Mimea.app (bundle, Info.plist, icns), Mimea.exe (icon + version
# resource), mimea-studio on Linux (icon via .desktop + window icon). Resources live where main.cpp's
# resource_dirs() looks: Contents/Resources, next to the exe, or share/mimea.
set(MIMEA_ICONS "${CMAKE_SOURCE_DIR}/branding/icons")
if(APPLE)
  target_link_libraries(mimea_studio PRIVATE "-framework OpenGL" "-framework Cocoa")
  configure_file("${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in" "${CMAKE_CURRENT_BINARY_DIR}/Info.plist" @ONLY)
  target_sources(mimea_studio PRIVATE "${MIMEA_ICONS}/mimea.icns")
  set_source_files_properties("${MIMEA_ICONS}/mimea.icns" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_target_properties(mimea_studio PROPERTIES MACOSX_BUNDLE ON OUTPUT_NAME Mimea
                        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/Info.plist")
  set(MIMEA_STUDIO_RES "$<TARGET_BUNDLE_CONTENT_DIR:mimea_studio>/Resources")
elseif(WIN32)
  set(MIMEA_ICO "${MIMEA_ICONS}/mimea.ico")
  configure_file("${CMAKE_SOURCE_DIR}/packaging/windows/mimea.rc.in" "${CMAKE_CURRENT_BINARY_DIR}/mimea.rc" @ONLY)
  target_sources(mimea_studio PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/mimea.rc")
  target_link_libraries(mimea_studio PRIVATE opengl32)
  # GUI subsystem (no console window); logs go to %APPDATA%/Mimea/studio.log and the Console panel.
  set_target_properties(mimea_studio PROPERTIES OUTPUT_NAME Mimea)
  if(MSVC)
    target_sources(mimea_studio PRIVATE "${CMAKE_SOURCE_DIR}/packaging/windows/utf8.manifest")
    target_link_options(mimea_studio PRIVATE /ENTRY:mainCRTStartup)  # keep int main() with WIN32
  endif()
  set(MIMEA_STUDIO_RES "$<TARGET_FILE_DIR:mimea_studio>")
else()
  set_target_properties(mimea_studio PROPERTIES OUTPUT_NAME mimea-studio)
  set(MIMEA_STUDIO_RES "$<TARGET_FILE_DIR:mimea_studio>")
endif()
add_custom_command(TARGET mimea_studio POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${MIMEA_ASSETS}" "${MIMEA_STUDIO_RES}/studio_assets")
set(MIMEA_ASSETS "${MIMEA_ASSETS}" PARENT_SCOPE)

if(BUILD_TESTING)
  add_executable(mimea_studio_tests studio_tests.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_null.cpp)
  target_include_directories(mimea_studio_tests PRIVATE ${imgui_SOURCE_DIR}/backends)
  target_link_libraries(mimea_studio_tests PRIVATE mimea_studio_ui)
  target_compile_definitions(mimea_studio_tests PRIVATE MIMEA_ASSETS_DIR="${MIMEA_ASSETS}" MIMEA_TEST_REPO="${CMAKE_SOURCE_DIR}")
  add_test(NAME studio_headless COMMAND mimea_studio_tests)
endif()
