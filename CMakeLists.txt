cmake_minimum_required(VERSION 3.21)

project(snip VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Quick Gui Qml Concurrent)
qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(snip
    src/main.cpp
    src/Annotation.h
    src/AnnotationModel.cpp
    src/AnnotationModel.h
    src/ImageDocument.cpp
    src/ImageDocument.h
    src/OcrEngine.cpp
    src/OcrEngine.h
    src/OcrController.cpp
    src/OcrController.h
    src/Settings.cpp
    src/Settings.h
)

# Keep the QML files at the root of the module so loadFromModule("Snip", "Main")
# finds them while the sources stay in qml/.
set_source_files_properties(qml/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
set_source_files_properties(qml/Canvas.qml PROPERTIES QT_RESOURCE_ALIAS Canvas.qml)
set_source_files_properties(qml/SettingsDialog.qml PROPERTIES QT_RESOURCE_ALIAS SettingsDialog.qml)
set_source_files_properties(qml/ToolBar.qml PROPERTIES QT_RESOURCE_ALIAS ToolBar.qml)
set_source_files_properties(qml/ToolOptions.qml PROPERTIES QT_RESOURCE_ALIAS ToolOptions.qml)
set_source_files_properties(qml/ToolStrip.qml PROPERTIES QT_RESOURCE_ALIAS ToolStrip.qml)
set_source_files_properties(qml/OcrPanel.qml PROPERTIES QT_RESOURCE_ALIAS OcrPanel.qml)

qt_add_qml_module(snip
    URI Snip
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/Canvas.qml
        qml/SettingsDialog.qml
        qml/ToolBar.qml
        qml/ToolOptions.qml
        qml/ToolStrip.qml
        qml/OcrPanel.qml
)

target_link_libraries(snip PRIVATE Qt6::Quick Qt6::Concurrent)

target_compile_options(snip PRIVATE -Wall -Wextra)

# Regenerates testdata/ocr/. Off by default: the PNGs are committed.
option(SNIP_BUILD_FIXTURES "Build the OCR fixture generator under tools/" OFF)
if(SNIP_BUILD_FIXTURES)
    qt_add_executable(make_ocr_fixtures tools/make_ocr_fixtures.cpp)
    target_link_libraries(make_ocr_fixtures PRIVATE Qt6::Gui)
endif()

# In-process Qt Quick input checks: no compositor, no ydotool.
option(SNIP_BUILD_UI_TESTS "Build the in-process QML input tests under tests/ui/" OFF)
if(SNIP_BUILD_UI_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(snip_ui_test
        tests/ui/snip_ui_test.cpp
        src/AnnotationModel.cpp
        src/AnnotationModel.h
        src/ImageDocument.cpp
        src/ImageDocument.h
        src/OcrController.cpp
        src/OcrController.h
        src/OcrEngine.cpp
        src/OcrEngine.h
        src/Settings.cpp
        src/Settings.h
    )
    target_include_directories(snip_ui_test PRIVATE src)
    target_compile_definitions(snip_ui_test PRIVATE
        SNIP_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(snip_ui_test PRIVATE
        Qt6::Quick Qt6::Qml Qt6::Concurrent Qt6::Test)
endif()

install(TARGETS snip RUNTIME DESTINATION bin)
install(PROGRAMS bin/snip-capture DESTINATION bin)
install(FILES share/applications/snip.desktop DESTINATION share/applications)
install(FILES share/icons/hicolor/scalable/apps/snip.svg
        DESTINATION share/icons/hicolor/scalable/apps)
