cmake_minimum_required(VERSION 3.21)
project(quietpage VERSION 0.1.0 LANGUAGES CXX)
include(GNUInstallDirs)
include(CTest)
set(CMAKE_CXX_STANDARD 20)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
find_package(PolkitQt6-1 REQUIRED)
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick DBus Network)
qt_standard_project_setup(REQUIRES 6.8)
add_library(core STATIC src/engine.cpp src/engine.h src/book.cpp src/book.h src/library.cpp src/library.h src/tablet.cpp src/tablet.h src/styles.cpp src/styles.h
    src/sources.cpp src/sources.h src/player.cpp src/player.h src/devices.cpp src/devices.h
    src/notes.cpp src/notes.h src/drawings.cpp src/drawings.h src/lock.cpp src/lock.h src/share.cpp src/share.h
    src/memos.cpp src/memos.h src/clock.cpp src/clock.h src/permit.cpp src/permit.h)
target_include_directories(core PUBLIC src)
target_compile_options(core PRIVATE -Wall -Wextra -Wno-clobbered) # MuPDF's fz_try is a setjmp
target_link_libraries(core PUBLIC Qt6::Quick Qt6::DBus Qt6::Network mupdf pam z PolkitQt6-1::Agent)
qt_add_executable(quietpage src/main.cpp)
set_source_files_properties(qml/Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(quietpage URI ReaderUi NO_PLUGIN NO_IMPORT_SCAN QML_FILES qml/Main.qml qml/Look.qml qml/Icon.qml qml/Label.qml qml/Tap.qml
    qml/IconButton.qml qml/Btn.qml qml/Segments.qml qml/Slide.qml qml/Cover.qml qml/Bar.qml qml/LibraryView.qml qml/FilesView.qml
    qml/SettingsView.qml qml/ReaderView.qml qml/StylesView.qml
    qml/Switch.qml qml/MenuRow.qml qml/Pick.qml qml/PlayerView.qml qml/RemoteView.qml qml/Field.qml qml/Keyboard.qml qml/SourcesView.qml
    qml/Menus.qml qml/NotesView.qml qml/NoteView.qml qml/DrawBar.qml qml/TerminalView.qml qml/LockView.qml
    qml/Ask.qml qml/Mini.qml qml/MemosView.qml qml/WifiView.qml qml/BluetoothView.qml qml/TimeView.qml qml/Stepper.qml qml/Setting.qml qml/Rec.qml qml/SleepView.qml)
target_link_libraries(quietpage PRIVATE core)
target_compile_definitions(quietpage PRIVATE VERSION="${PROJECT_VERSION}")

# The reading fonts are fetched (or taken from FONT_DOWNLOADS, for builds without a network), checked, and cut to regular and bold.
set(FONT_DOWNLOADS ${CMAKE_BINARY_DIR}/font-downloads CACHE PATH "Where the font files are, or go")
add_custom_command(OUTPUT fonts.stamp COMMAND ${CMAKE_SOURCE_DIR}/fonts/make-fonts.sh ${CMAKE_BINARY_DIR}/fonts ${FONT_DOWNLOADS}
    COMMAND ${CMAKE_COMMAND} -E touch fonts.stamp DEPENDS fonts/make-fonts.sh fonts/fonts.txt VERBATIM)
add_custom_target(fonts ALL DEPENDS fonts.stamp)

set(SHARE ${CMAKE_INSTALL_FULL_DATADIR}/quietpage)
set(BIN ${CMAKE_INSTALL_FULL_BINDIR})
foreach(f quietpage-session app.sh quietpage-session.desktop quietpage.desktop)
    configure_file(session/${f}.in ${CMAKE_BINARY_DIR}/session/${f} @ONLY)
endforeach()
install(TARGETS quietpage)
install(PROGRAMS ${CMAKE_BINARY_DIR}/session/quietpage-session DESTINATION ${CMAKE_INSTALL_BINDIR})
install(PROGRAMS ${CMAKE_BINARY_DIR}/session/app.sh DESTINATION ${CMAKE_INSTALL_DATADIR}/quietpage/session)
install(FILES session/rc.xml session/session.conf DESTINATION ${CMAKE_INSTALL_DATADIR}/quietpage/session)
install(FILES ${CMAKE_BINARY_DIR}/session/quietpage-session.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/wayland-sessions RENAME quietpage.desktop)
install(FILES ${CMAKE_BINARY_DIR}/session/quietpage.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES session/quietpage.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(DIRECTORY ${CMAKE_BINARY_DIR}/fonts themes xournalpp DESTINATION ${CMAKE_INSTALL_DATADIR}/quietpage)
install(FILES README.md CREDITS.md DESTINATION ${CMAKE_INSTALL_DOCDIR})

if(BUILD_TESTING) # they need a long EPUB and more: run tests/run.sh
    find_package(Qt6 REQUIRED COMPONENTS Test)
    foreach(t tst_reader tst_audio tst_more)
        qt_add_executable(${t} tests/${t}.cpp)
        set_target_properties(${t} PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN ON)
        target_link_libraries(${t} PRIVATE core Qt6::Test)
    endforeach()
endif()
