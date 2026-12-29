# sNote application
set(SNOTE_VERSION "0.1.0")

add_executable(snote main.cpp data/snote.qrc)
target_link_libraries(snote PRIVATE kateprivate)

# same texts as Kate and KWrite, use their translations
target_compile_definitions(snote PRIVATE TRANSLATION_DOMAIN="kate" SNOTE_VERSION="${SNOTE_VERSION}")

# application icon
file(GLOB ICON_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/icons/*-apps-snote.*)
set(ICONS_SOURCES)
ecm_add_app_icon(ICONS_SOURCES ICONS ${ICON_FILES})
target_sources(snote PRIVATE ${ICONS_SOURCES})

if (NOT BUILD_KATE)
    # one build works in /usr, an AppImage or any unpacked folder
    set_target_properties(snote PROPERTIES INSTALL_RPATH "$ORIGIN/../lib/snote" INSTALL_RPATH_USE_LINK_PATH OFF)
endif()
install(TARGETS snote ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})

ecm_install_icons(
    ICONS ${ICON_FILES}
    DESTINATION ${KDE_INSTALL_ICONDIR}
    THEME hicolor
)

install(
  FILES ${CMAKE_CURRENT_SOURCE_DIR}/data/local.snote.desktop
  DESTINATION ${KDE_INSTALL_APPDIR}
)

install(
  FILES ${CMAKE_SOURCE_DIR}/packaging/linux/copyright
  DESTINATION share/doc/snote
)

if(BUILD_TESTING)
    # Smoke test, will launch and quit shortly
    add_test(NAME snote-smoketest COMMAND "$<TARGET_FILE:snote>" --self-test ${OFFSCREEN_QPA})
    set_tests_properties(snote-smoketest PROPERTIES TIMEOUT 30)
endif()

if (NOT BUILD_KATE)
    include(${CMAKE_SOURCE_DIR}/packaging/linux/cpack.cmake)
endif()
