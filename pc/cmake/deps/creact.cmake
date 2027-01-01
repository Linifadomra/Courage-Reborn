if(NOT CR_UI_CREACT)
    return()
endif()

set(CREACT_DIR "" CACHE PATH
    "Path to a local creact checkout to build instead of the pinned release")
if(NOT CREACT_DIR AND DEFINED ENV{CREACT_DIR})
    set(CREACT_DIR "$ENV{CREACT_DIR}")
endif()
if(CREACT_DIR)
    set(CPM_creact_SOURCE "${CREACT_DIR}")
endif()

set(CREACT_STRATUS_DIR "" CACHE PATH
    "Path to a local creact-stratus checkout to build instead of the pinned commit")
if(NOT CREACT_STRATUS_DIR AND DEFINED ENV{CREACT_STRATUS_DIR})
    set(CREACT_STRATUS_DIR "$ENV{CREACT_STRATUS_DIR}")
endif()
if(CREACT_STRATUS_DIR)
    set(CPM_creact_stratus_SOURCE "${CREACT_STRATUS_DIR}")
endif()

set(CREACT_BACKEND_SDL3GPU OFF CACHE BOOL "" FORCE)
set(CREACT_BACKEND_OPENGL OFF CACHE BOOL "" FORCE)
set(CREACT_BUILD_TESTS     OFF CACHE BOOL "" FORCE)

CPMAddPackage(
    NAME creact
    GITHUB_REPOSITORY getcreact/Creact
    GIT_TAG 8fcfaa480c0f996fe664a44ee238ddcd1d36702a
    EXCLUDE_FROM_ALL YES
)

CPMAddPackage(
    NAME creact_stratus
    GITHUB_REPOSITORY Linifadomra/creact-stratus
    GIT_TAG 22058c9fb2ac851558794e32decc2b288206b515
    EXCLUDE_FROM_ALL YES
)

if(RAINFALL_USE_GLES3)
    target_compile_definitions(creact_render PRIVATE RAINFALL_USE_GLES3=1)
    target_compile_definitions(creact_texture_resolver PRIVATE RAINFALL_USE_GLES3=1)
endif()

message(STATUS "courage: creact = ${creact_SOURCE_DIR}")

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/modules/creact_ui.cmake)
