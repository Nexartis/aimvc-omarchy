cmake_minimum_required(VERSION 3.21)
project(omarchytv LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Multimedia Qml Quick QuickControls2 DBus Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB omarchytv_sources CONFIGURE_DEPENDS
  src/*.cpp src/*.h
  src/agent/*.cpp src/agent/*.h
  src/connectors/*.cpp src/connectors/*.h)
list(REMOVE_ITEM omarchytv_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(omarchytv_core STATIC ${omarchytv_sources})
target_include_directories(omarchytv_core PUBLIC src)
target_link_libraries(omarchytv_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Multimedia Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(omarchytv_core PUBLIC -Wall -Wextra)

add_executable(omarchytv src/main.cpp src/resources.qrc)
target_link_libraries(omarchytv PRIVATE omarchytv_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(omarchytv_tests tests/omarchytv_tests.cpp src/resources.qrc)
target_link_libraries(omarchytv_tests PRIVATE omarchytv_core Qt6::Test)
add_test(NAME omarchytv_tests COMMAND omarchytv_tests)
set_tests_properties(omarchytv_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS omarchytv RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/omarchytv.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/omarchytv.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/omarchytv)
