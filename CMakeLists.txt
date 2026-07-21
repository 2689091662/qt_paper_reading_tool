cmake_minimum_required(VERSION 3.19)
project(paper_learing LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Quick QuickControls2 Sql Network)

qt_standard_project_setup()

qt_add_executable(paper_learing
    WIN32 MACOSX_BUNDLE
    main.cpp
    AppController.cpp
    AppController.h
)

qt_add_qml_module(paper_learing
    URI PaperLearning
    VERSION 1.0
    QML_FILES
        qml/Main.qml
)

target_link_libraries(paper_learing
    PRIVATE
        Qt::Core
        Qt::Quick
        Qt::QuickControls2
        Qt::Sql
        Qt::Network
)

include(GNUInstallDirs)

install(TARGETS paper_learing
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET paper_learing
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
