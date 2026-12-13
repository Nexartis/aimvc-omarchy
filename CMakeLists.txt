cmake_minimum_required(VERSION 3.21)
project(omarchy-rocks VERSION 2.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_definitions(QT_DISABLE_DEPRECATED_BEFORE=0x060800)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Multimedia Qml Quick QuickControls2 DBus Test)
find_package(OpenSSL REQUIRED)
find_package(ZLIB REQUIRED)

# Resolve OmarchyKit (prefer explicit OMARCHYKIT_SOURCE_DIR or sibling workspace checkout,
# falling back to installed find_package(OmarchyKit 0.1 REQUIRED CONFIG)).
if(NOT DEFINED OMARCHYKIT_SOURCE_DIR)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../omarchy-kit/CMakeLists.txt")
    get_filename_component(OMARCHYKIT_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../omarchy-kit" ABSOLUTE)
  elseif(EXISTS "/home/tony/Work/omarchy-kit/CMakeLists.txt")
    set(OMARCHYKIT_SOURCE_DIR "/home/tony/Work/omarchy-kit")
  endif()
endif()

if(OMARCHYKIT_SOURCE_DIR AND EXISTS "${OMARCHYKIT_SOURCE_DIR}/CMakeLists.txt")
  set(OMARCHYKIT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(OMARCHYKIT_BUILD_MESHD OFF CACHE BOOL "" FORCE)
  string(TOLOWER "${CMAKE_CXX_FLAGS}" _cxx_flags_lower)
  if(_cxx_flags_lower MATCHES "fsanitize")
    set(OMARCHYKIT_SANITIZERS ON CACHE BOOL "" FORCE)
  else()
    set(OMARCHYKIT_SANITIZERS OFF CACHE BOOL "" FORCE)
  endif()
  add_subdirectory("${OMARCHYKIT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/omarchy-kit-build" EXCLUDE_FROM_ALL)
else()
  find_package(OmarchyKit 0.1 REQUIRED CONFIG)
endif()

set(OMARCHY_WARN_FLAGS -Wall -Wextra -Wnon-virtual-dtor)

# Layer 1 — Reusable Omarchy OS Platform Library (backed by OmarchyKit).
add_library(omarchy_platform STATIC
  src/platform/app_identity.h
  src/platform/device_identity.h
  src/platform/fs_util.h
  src/platform/fs_util.cpp
  src/platform/theme.h
  src/platform/fractal_backdrop.h
  src/platform/waving_flag.h
  src/platform/translator.h
  src/platform/mpris_service.h
  src/platform/mpris_service.cpp
  src/platform/idle_inhibitor.h
  src/platform/single_instance.h
  src/platform/desktop_window_controller.h
  src/platform/skin_manager.h
  src/platform/skin_manager.cpp
)
target_include_directories(omarchy_platform PUBLIC src)
target_link_libraries(omarchy_platform PUBLIC
  OmarchyKit::Core
  OmarchyKit::Dbus
  OmarchyKit::Crypto
  OmarchyKit::PlatformGui
  OmarchyKit::UI
  Qt6::Core
  Qt6::Gui
  Qt6::Quick
  Qt6::Network
  Qt6::DBus
  OpenSSL::Crypto
)
target_compile_options(omarchy_platform PUBLIC ${OMARCHY_WARN_FLAGS})

# Layer 2 — Reusable Omarchy Agent OS SDK (backed by OmarchyKit::AgentMesh).
add_library(omarchy_agent_os STATIC
  src/agent/omarchy_host_probe.h
  src/agent/omarchy_host_probe.cpp
  src/agent/consent_store.h
  src/agent/acp_client.h
  src/agent/cli_agent_client.h
  src/agent/mcp_loopback.h
  src/agent/mcp_loopback.cpp
)
target_include_directories(omarchy_agent_os PUBLIC src)
target_link_libraries(omarchy_agent_os PUBLIC
  omarchy_platform
  OmarchyKit::AgentMesh
  Qt6::Network
)
target_compile_options(omarchy_agent_os PUBLIC ${OMARCHY_WARN_FLAGS})

# Layer 3 — Omarchy Rocks Domain Core (Channels, Connectors, Cast, Bezz, Single-Owner Daemon).
add_library(omarchy_rocks_core STATIC
  src/channel_model.h
  src/channel_model.cpp
  src/playlist_codec.h
  src/playlist_codec.cpp
  src/playlist_hub_client.h
  src/playlist_hub_client.cpp
  src/playlist_items_model.h
  src/playlist_items_model.cpp
  src/preroll_catalog.h
  src/preroll_catalog.cpp
  src/hls_live_edge_proxy.h
  src/hls_live_edge_proxy.cpp
  src/ocme_directory_client.h
  src/ocme_directory_client.cpp
  src/ocme_guide_poller.h
  src/ocme_guide_poller.cpp
  src/platform/audio_meter.h
  src/platform/audio_meter.cpp
  src/backend.h
  src/backend.cpp
  src/connectors/content_connector.h
  src/connectors/content_connector.cpp
  src/cast/qr_matrix.h
  src/cast/qr_matrix.cpp
  src/cast/cast_protocols.h
  src/cast/cast_protocols.cpp
  src/cast/cast_relay_server.h
  src/cast/cast_relay_server.cpp
  src/cast/cast_manager.h
  src/cast/cast_manager.cpp
  src/agent/bezz_controller.h
  src/agent/bezz_controller.cpp
  src/daemon/rocks_daemon.h
  src/daemon/rocks_daemon.cpp
  src/daemon/rocks_cli.h
  src/daemon/rocks_cli.cpp
  src/upload/creator_upload_manager.h
  src/upload/creator_upload_manager.cpp
)
target_include_directories(omarchy_rocks_core PUBLIC src)
target_link_libraries(omarchy_rocks_core PUBLIC
  omarchy_platform
  omarchy_agent_os
  OmarchyKit::Core
  OmarchyKit::Dbus
  OmarchyKit::Crypto
  OmarchyKit::AgentMesh
  OmarchyKit::PlatformGui
  OmarchyKit::UI
  ZLIB::ZLIB
  Qt6::Multimedia
  Qt6::Qml
  Qt6::Quick
  Qt6::QuickControls2
)
target_compile_options(omarchy_rocks_core PUBLIC ${OMARCHY_WARN_FLAGS})

add_executable(omarchy-rocks src/main.cpp src/resources.qrc)
target_link_libraries(omarchy-rocks PRIVATE omarchy_rocks_core)

enable_testing()
add_executable(omarchy_rocks_tests tests/aimvc_tests.cpp src/resources.qrc)
target_compile_definitions(omarchy_rocks_tests PRIVATE OMARCHY_ROCKS_TEST_BIN="$<TARGET_FILE:omarchy-rocks>")
target_link_libraries(omarchy_rocks_tests PRIVATE omarchy_rocks_core Qt6::Test)
add_test(NAME omarchy_rocks_tests COMMAND omarchy_rocks_tests)
set_tests_properties(omarchy_rocks_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_IM_MODULE=none")

include(GNUInstallDirs)
install(TARGETS omarchy-rocks RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(CODE "
  set(_bin_dir \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}\")
  foreach(_alias aimvc aimvc-omarchy)
    execute_process(COMMAND \"${CMAKE_COMMAND}\" -E rm -f \"\${_bin_dir}/\${_alias}\" RESULT_VARIABLE _rm_res)
    if(NOT _rm_res EQUAL 0)
      message(FATAL_ERROR \"Failed to remove pre-existing \${_bin_dir}/\${_alias} (exit \${_rm_res})\")
    endif()
    execute_process(COMMAND \"${CMAKE_COMMAND}\" -E create_symlink omarchy-rocks \"\${_bin_dir}/\${_alias}\" RESULT_VARIABLE _ln_res)
    if(NOT _ln_res EQUAL 0)
      message(FATAL_ERROR \"Failed to create compat symlink \${_bin_dir}/\${_alias} -> omarchy-rocks (exit \${_ln_res})\")
    endif()
  endforeach()
")
install(FILES share/omarchy-rocks.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/omarchy-rocks.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES share/omarchy-rocks.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE NOTICE THIRD_PARTY_LICENSES.md DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/omarchy-rocks)
install(DIRECTORY assets/preroll DESTINATION ${CMAKE_INSTALL_DATADIR}/omarchy-rocks)
install(DIRECTORY assets/skins DESTINATION ${CMAKE_INSTALL_DATADIR}/omarchy-rocks)

set(OMARCHY_ROCKS_EXEC "${CMAKE_INSTALL_FULL_BINDIR}/omarchy-rocks")
configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/systemd/omarchy-rocks.service.in
  ${CMAKE_CURRENT_BINARY_DIR}/systemd/omarchy-rocks.service
  @ONLY
)
install(FILES
  ${CMAKE_CURRENT_BINARY_DIR}/systemd/omarchy-rocks.service
  ${CMAKE_CURRENT_SOURCE_DIR}/systemd/omarchy-rocks-acp.socket
  ${CMAKE_CURRENT_SOURCE_DIR}/systemd/omarchy-rocks-mcp.socket
  ${CMAKE_CURRENT_SOURCE_DIR}/systemd/omarchy-rocks-control.socket
  DESTINATION lib/systemd/user
)
