
if (MSVC)
    add_definitions(-D_CRT_NONSTDC_NO_DEPRECATE)
    add_definitions(-D_CRT_SECURE_NO_DEPRECATE)
    target_compile_options(${SINXOS_NAME} PRIVATE
        "/std:c++17"
        "/std:c17"
        "/utf-8"
        "/fp:except"
        "/wd4819"
        "/wd4267"
        "/wd4244"
        "/wd4013"
        "/wd4047"
        "/wd4996"
        "/wd4018"
        "/wd4334"
        "/wd4146"
        "/wd4090"
        "/wd4033"
        "/wd4715"
        "/wd4716"
        "/wd4700"
        "/wd4102"
    )
endif()

target_include_directories(${SINXOS_NAME} SYSTEM PUBLIC
                            ${CMAKE_SOURCE_DIR}
)


set_target_properties(
    ${SINXOS_NAME}
    PROPERTIES OUTPUT_NAME ${SINXOS_NAME}
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    VERSION ${LIB_VERSION}
    SOVERSION ${LIB_SOVERSION}
)