# kateprivate shared library used by Kate & KWrite (and addons)
add_subdirectory(lib)

if (BUILD_KATE)
    # the Kate application
    ecm_optional_add_subdirectory(kate)

    # the KWrite application
    ecm_optional_add_subdirectory(kwrite)
endif()

# the sNote application
add_subdirectory(snote)
