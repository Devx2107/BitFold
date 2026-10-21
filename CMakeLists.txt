cmake_minimum_required(VERSION 3.22)
project(BitFold VERSION 1.0.1 LANGUAGES CXX)
option(HUFFMAN_BUILD_GUI "Build the Qt Quick desktop application" ON)
option(HUFFMAN_SANITIZE "Enable AddressSanitizer" OFF)
include(CTest)
if(NOT WIN32)
  message(FATAL_ERROR "BitFold v1 file services currently support Windows only")
endif()
add_library(huffman_core STATIC
  core/huffman.cpp core/bitio.cpp core/format.cpp core/engine.cpp
  platform/windows_files.cpp)
target_include_directories(huffman_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(huffman_core PUBLIC cxx_std_17)
set_target_properties(huffman_core PROPERTIES CXX_EXTENSIONS OFF)
function(bitfold_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    if(HUFFMAN_SANITIZE)
      target_compile_options(${target} PRIVATE /fsanitize=address /Zi)
      target_link_options(${target} PRIVATE /INCREMENTAL:NO)
    endif()
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endfunction()
bitfold_warnings(huffman_core)
add_executable(bitfold_cli cli/main.cpp)
target_link_libraries(bitfold_cli PRIVATE huffman_core)
if(MINGW)
  target_link_options(bitfold_cli PRIVATE -municode)
endif()
bitfold_warnings(bitfold_cli)
if(BUILD_TESTING)
  add_executable(huffman_tests tests/test_main.cpp)
  target_link_libraries(huffman_tests PRIVATE huffman_core)
  bitfold_warnings(huffman_tests)
  add_test(NAME huffman_tests COMMAND huffman_tests)
  set_tests_properties(huffman_tests PROPERTIES TIMEOUT 120)
endif()
if(HUFFMAN_BUILD_GUI)
  find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 QuickDialogs2)
  qt_standard_project_setup(REQUIRES 6.8)
  qt_add_executable(HuffmanTool WIN32 gui/main.cpp gui/BatchController.cpp
    gui/BatchController.h gui/Preparation.cpp gui/Preparation.h gui/Worker.cpp gui/Worker.h resources/resources.qrc resources/windows.rc)
  qt_add_qml_module(HuffmanTool
    URI BitFold
    VERSION 1.0
    QML_FILES gui/qml/Main.qml gui/qml/Inspector.qml gui/qml/QueueDelegate.qml gui/qml/AmbientBackground.qml
      gui/qml/MotionButton.qml gui/qml/FileBadge.qml gui/qml/StatusPill.qml gui/qml/ProgressTrack.qml
      gui/qml/FullWidthProgressBar.qml
    RESOURCES resources/bitfold.png)
  target_link_libraries(HuffmanTool PRIVATE huffman_core Qt6::Quick Qt6::QuickControls2 Qt6::QuickDialogs2)
  target_include_directories(HuffmanTool PRIVATE resources)
  bitfold_warnings(HuffmanTool)
  install(TARGETS HuffmanTool RUNTIME DESTINATION .)
  if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test QuickTest)
    qt_add_executable(gui_tests tests/gui_tests.cpp gui/BatchController.cpp gui/BatchController.h
      gui/Preparation.cpp gui/Preparation.h gui/Worker.cpp gui/Worker.h resources/resources.qrc)
    target_include_directories(gui_tests PRIVATE gui)
    target_link_libraries(gui_tests PRIVATE huffman_core Qt6::Quick Qt6::Test Psapi)
    bitfold_warnings(gui_tests)
    add_test(NAME gui_tests COMMAND gui_tests -o gui-test-results.txt,txt)
    set_tests_properties(gui_tests PROPERTIES TIMEOUT 180)
    qt_add_executable(qml_ui_tests tests/qml_ui_tests.cpp)
    # Tests load QML from the source tree and resolve the shared kit's imports at runtime.
    # Avoid scanning the entire checkout, including any locally installed Qt SDK.
    set_target_properties(qml_ui_tests PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN TRUE)
    target_link_libraries(qml_ui_tests PRIVATE Qt6::QuickTest Qt6::QuickControls2)
    target_compile_definitions(qml_ui_tests PRIVATE
      QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/qml")
    bitfold_warnings(qml_ui_tests)
    add_test(NAME qml_ui_tests COMMAND qml_ui_tests -o qml-ui-test-results.txt,txt)
    set_tests_properties(qml_ui_tests PROPERTIES TIMEOUT 60 ENVIRONMENT
      "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
    # The kit's DLLs must be available to test binaries without editing the global PATH.
    get_target_property(qt_qmake Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(qt_bin "${qt_qmake}" DIRECTORY)
    # Keep offscreen tests working even when windeployqt has staged native plugins
    # beside the executable in the same build directory.
    get_filename_component(qt_plugins "${qt_bin}/../plugins" ABSOLUTE)
    set_tests_properties(gui_tests qml_ui_tests PROPERTIES ENVIRONMENT_MODIFICATION
      "PATH=path_list_prepend:${qt_bin};QT_PLUGIN_PATH=path_list_prepend:${qt_plugins}")
    qt_add_executable(quick_tests tests/quick_tests.cpp gui/BatchController.cpp gui/BatchController.h
      gui/Preparation.cpp gui/Preparation.h gui/Worker.cpp gui/Worker.h)
    qt_add_qml_module(quick_tests URI BitFoldTest VERSION 1.0
      OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml-tests/BitFoldTest"
      QML_FILES gui/qml/Main.qml gui/qml/Inspector.qml gui/qml/QueueDelegate.qml gui/qml/AmbientBackground.qml
        gui/qml/MotionButton.qml gui/qml/FileBadge.qml gui/qml/StatusPill.qml gui/qml/ProgressTrack.qml
        gui/qml/FullWidthProgressBar.qml
      RESOURCES resources/bitfold.png)
    target_include_directories(quick_tests PRIVATE gui)
    target_link_libraries(quick_tests PRIVATE huffman_core Qt6::Quick Qt6::QuickControls2 Qt6::QuickDialogs2 Qt6::Test)
    bitfold_warnings(quick_tests)
    add_test(NAME quick_tests COMMAND quick_tests -platform offscreen -o quick-test-results.txt,txt)
    set_tests_properties(quick_tests PROPERTIES TIMEOUT 60
      ENVIRONMENT "QT_QUICK_BACKEND=software"
      ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${qt_bin};QT_PLUGIN_PATH=path_list_prepend:${qt_plugins}")
  endif()
endif()
