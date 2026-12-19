# Install layout + CPack installers. Driven by scripts/package.py; usable directly:
#   cmake --build build --config Release && cpack --config build/CPackConfig.cmake -C Release
# macOS: Mimea.dmg (drag Mimea.app to Applications). Windows: NSIS installer (.mimea association) + ZIP.
# Linux: .deb (desktop entry, MIME types, icons) + .tar.gz.
include_guard(GLOBAL)

option(MIMEA_BUNDLE_DATASETS "Ship the open datasets inside the package (offline/local use)" OFF)
# The PlantFactory-catalog equivalents (presets/catalog) are for local use: only packages built for yourself carry them.
option(MIMEA_BUNDLE_CATALOG "Include the PlantFactory-catalog equivalents (local packages only)" OFF)
set(MIMEA_DATASETS_SOURCE "${CMAKE_SOURCE_DIR}/datasets" CACHE PATH "Datasets folder copied when MIMEA_BUNDLE_DATASETS=ON")
set(MIMEA_CODESIGN_IDENTITY "-" CACHE STRING "macOS codesign identity for Mimea.app ('-' = ad-hoc)")

if(APPLE AND MIMEA_BUILD_STUDIO)
  # The CLI goes to Contents/Helpers: on the default case-insensitive APFS, MacOS/mimea would overwrite
  # the app executable MacOS/Mimea. Same on Windows (bin\mimea.exe beside Mimea.exe).
  set(_bin "Mimea.app/Contents/MacOS")
  set(_cli "Mimea.app/Contents/Helpers")
  set(_res "Mimea.app/Contents/Resources")
  set(_doc "${_res}")
elseif(WIN32)
  set(_bin ".")
  set(_cli "bin")  # same clash on case-insensitive NTFS: .\mimea.exe would overwrite .\Mimea.exe
  set(_res ".")
  set(_doc ".")
else()
  include(GNUInstallDirs)
  set(_bin "${CMAKE_INSTALL_BINDIR}")
  set(_cli "${CMAKE_INSTALL_BINDIR}")  # mimea vs mimea-studio: no clash
  set(_res "${CMAKE_INSTALL_DATADIR}/mimea")
  set(_doc "${CMAKE_INSTALL_DOCDIR}")
endif()

if(MIMEA_BUILD_STUDIO)
  install(TARGETS mimea_studio BUNDLE DESTINATION . RUNTIME DESTINATION "${_bin}")
  install(DIRECTORY "${MIMEA_ASSETS}/" DESTINATION "${_res}/studio_assets")
endif()
install(TARGETS mimea RUNTIME DESTINATION "${_cli}")
if(MIMEA_BUNDLE_CATALOG)
  install(DIRECTORY presets/ DESTINATION "${_res}/presets")
else()
  install(DIRECTORY presets/ DESTINATION "${_res}/presets" PATTERN "catalog" EXCLUDE)
endif()
install(FILES mcp/mimea_mcp.py DESTINATION "${_res}/mcp")
install(DIRECTORY integrations/ DESTINATION "${_res}/integrations" PATTERN "__pycache__" EXCLUDE)
if(TARGET mimea_flow)  # the compiled Maya deformer, when Maya was found at build time (mimea_maya.py loads it from here)
  install(TARGETS mimea_flow LIBRARY DESTINATION "${_res}/integrations/maya/plug-ins" RUNTIME DESTINATION "${_res}/integrations/maya/plug-ins")
endif()
install(FILES LICENSE THIRD_PARTY.md README.md VERSION DESTINATION "${_doc}")

if(MIMEA_BUNDLE_DATASETS)
  if(NOT IS_DIRECTORY "${MIMEA_DATASETS_SOURCE}/textures")
    message(FATAL_ERROR "MIMEA_BUNDLE_DATASETS: no textures/ in ${MIMEA_DATASETS_SOURCE}. Run scripts/fetch_datasets.py first.")
  endif()
  # Open-licence data only. proprietary/ (Bentley PlantFactory catalogs) must never be redistributed, and
  # packages get passed around: it is excluded unconditionally. Texture zips duplicate the extracted files.
  install(DIRECTORY "${MIMEA_DATASETS_SOURCE}/" DESTINATION "${_res}/datasets"
          PATTERN "proprietary" EXCLUDE PATTERN ".cache" EXCLUDE PATTERN "*.part" EXCLUDE PATTERN ".DS_Store" EXCLUDE
          REGEX "/textures/.*\\.zip$" EXCLUDE)
  message(STATUS "Packaging bundles open datasets from ${MIMEA_DATASETS_SOURCE} (proprietary/ excluded)")
endif()

if(UNIX AND NOT APPLE)
  install(FILES packaging/linux/mimea.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
  install(FILES packaging/linux/mimea-mime.xml DESTINATION "${CMAKE_INSTALL_DATADIR}/mime/packages" RENAME mimea.xml)
  foreach(_s 16 24 32 48 64 128 256 512)
    install(FILES branding/icons/png/mimea-${_s}.png DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/${_s}x${_s}/apps" RENAME mimea.png)
  endforeach()
endif()

# macOS: sign the staged bundle before it goes into the DMG (ad-hoc unless an identity is given).
if(APPLE AND MIMEA_BUILD_STUDIO)
  install(CODE "
    set(_app \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/Mimea.app\")
    execute_process(COMMAND codesign --force --options runtime --timestamp=none --sign \"${MIMEA_CODESIGN_IDENTITY}\" \"\${_app}/Contents/Helpers/mimea\" RESULT_VARIABLE _r1)
    execute_process(COMMAND codesign --force --options runtime --timestamp=none --sign \"${MIMEA_CODESIGN_IDENTITY}\" \"\${_app}\" RESULT_VARIABLE _r2)
    if(_r1 OR _r2)
      message(FATAL_ERROR \"codesign failed for \${_app}\")
    endif()")
endif()

set(CPACK_PACKAGE_NAME "Mimea")
set(CPACK_PACKAGE_VENDOR "Mimea contributors")
set(CPACK_PACKAGE_VERSION "${MIMEA_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Procedural vegetation with proper LODs for Unity, Unreal, Maya and Blender")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/SeedeXR/mimea-3d")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "Mimea")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")
set(CPACK_PACKAGE_EXECUTABLES "Mimea" "Mimea")
set(_suffix "")
if(MIMEA_BUNDLE_DATASETS)
  set(_suffix "-with-datasets")
endif()
if(MIMEA_BUNDLE_CATALOG)
  string(APPEND _suffix "-local-catalog")
endif()
string(TOLOWER "${CMAKE_SYSTEM_NAME}" _os)
set(CPACK_PACKAGE_FILE_NAME "Mimea-${MIMEA_VERSION}-${_os}-${CMAKE_SYSTEM_PROCESSOR}${_suffix}")

# macOS DMG
set(CPACK_DMG_VOLUME_NAME "Mimea ${MIMEA_VERSION}")
set(CPACK_DMG_FORMAT "UDZO")
if(APPLE)
  set(CPACK_PACKAGE_ICON "${CMAKE_SOURCE_DIR}/branding/icons/mimea.icns")  # DMG volume icon (NSIS would need a .bmp)
endif()
set(CPACK_DMG_SLA_USE_RESOURCE_FILE_LICENSE OFF)  # Apache-2.0 needs no click-through; LICENSE ships inside the app

# Windows NSIS: Start menu + desktop shortcut, .mimea/.species open with Mimea, both with the Mimea icon.
set(CPACK_NSIS_MUI_ICON "${CMAKE_SOURCE_DIR}/branding/icons/mimea.ico")
set(CPACK_NSIS_MUI_UNIICON "${CMAKE_SOURCE_DIR}/branding/icons/mimea.ico")
set(CPACK_NSIS_INSTALLED_ICON_NAME "Mimea.exe")
set(CPACK_NSIS_EXECUTABLES_DIRECTORY ".")  # Start-menu shortcut: Mimea.exe sits at the top of the install folder
set(CPACK_NSIS_DISPLAY_NAME "Mimea ${MIMEA_VERSION}")
set(CPACK_NSIS_PACKAGE_NAME "Mimea")
set(CPACK_NSIS_URL_INFO_ABOUT "${CPACK_PACKAGE_HOMEPAGE_URL}")
set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
set(CPACK_NSIS_CREATE_ICONS_EXTRA "CreateShortCut '$DESKTOP\\\\Mimea.lnk' '$INSTDIR\\\\Mimea.exe'")
set(CPACK_NSIS_DELETE_ICONS_EXTRA "Delete '$DESKTOP\\\\Mimea.lnk'")
set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS "
  WriteRegStr HKCR '.mimea' '' 'Mimea.Project'
  WriteRegStr HKCR 'Mimea.Project' '' 'Mimea project'
  WriteRegStr HKCR 'Mimea.Project\\\\DefaultIcon' '' '$INSTDIR\\\\Mimea.exe,0'
  WriteRegStr HKCR 'Mimea.Project\\\\shell\\\\open\\\\command' '' '\\\"$INSTDIR\\\\Mimea.exe\\\" \\\"%1\\\"'
  WriteRegStr HKCR '.species' '' 'Mimea.Preset'
  WriteRegStr HKCR 'Mimea.Preset' '' 'Mimea preset'
  WriteRegStr HKCR 'Mimea.Preset\\\\DefaultIcon' '' '$INSTDIR\\\\Mimea.exe,0'
  WriteRegStr HKCR 'Mimea.Preset\\\\shell\\\\open\\\\command' '' '\\\"$INSTDIR\\\\Mimea.exe\\\" \\\"%1\\\"'
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
")
set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS "
  DeleteRegKey HKCR 'Mimea.Project'
  DeleteRegKey HKCR 'Mimea.Preset'
  ReadRegStr $0 HKCR '.mimea' ''
  StrCmp $0 'Mimea.Project' 0 +2
  DeleteRegKey HKCR '.mimea'
  ReadRegStr $0 HKCR '.species' ''
  StrCmp $0 'Mimea.Preset' 0 +2
  DeleteRegKey HKCR '.species'
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
")

# Linux DEB
set(CPACK_DEBIAN_PACKAGE_NAME "mimea")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Mimea contributors")
set(CPACK_DEBIAN_PACKAGE_SECTION "graphics")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
# GLFW loads X11 and OpenGL with dlopen at runtime, so shlibdeps cannot see them: declare them.
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libgl1, libx11-6, libxrandr2, libxinerama1, libxcursor1, libxi6")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "xdg-desktop-portal, python3")  # native file dialogs; MCP server
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)

if(APPLE)
  set(CPACK_GENERATOR "DragNDrop")
elseif(WIN32)
  set(CPACK_GENERATOR "ZIP")
  find_program(MAKENSIS makensis PATHS "C:/Program Files (x86)/NSIS" "C:/Program Files/NSIS")
  if(MAKENSIS)
    list(PREPEND CPACK_GENERATOR "NSIS")
  endif()
else()
  set(CPACK_GENERATOR "TGZ")
  find_program(DPKG_SHLIBDEPS dpkg-shlibdeps)
  if(DPKG_SHLIBDEPS)
    list(PREPEND CPACK_GENERATOR "DEB")
  endif()
endif()
include(CPack)
