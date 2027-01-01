if(CR_UI_STAMP)
    file(GLOB _narration_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/accessibility/ui/*.ts")
    add_custom_command(OUTPUT "${CR_UI_STAMP}" APPEND DEPENDS ${_narration_sources})
endif()

if(BUILD_SWITCH OR ANDROID OR IOS OR (WIN32 AND NOT CMAKE_SIZEOF_VOID_P EQUAL 8))
    return()
endif()

include(FetchContent)
if(WIN32)
    FetchContent_Declare(
        prism
        URL      https://github.com/ethindp/prism/releases/download/v1.0.0-rc1/prism-windows-x64.zip
        URL_HASH SHA256=79d407b5f479926d0343d32e5050d7573bb0ecab80a8104bb9f2fb971dc32b59
    )
else()
    FetchContent_Declare(
        prism
        GIT_REPOSITORY https://github.com/ethindp/prism.git
        GIT_TAG        4f5d359a887c7e67ac730685585450b37baf95c9
    )
endif()
FetchContent_MakeAvailable(prism)

if(WIN32)
    include("${prism_SOURCE_DIR}/dynamic/release/share/prism/prism-config.cmake")
    file(COPY "${prism_SOURCE_DIR}/dynamic/release/bin/prism.dll" DESTINATION "${prism_SOURCE_DIR}")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_options(courage PRIVATE "LINKER:--push-state,--no-as-needed,-lgcc_s,--pop-state")
endif()
target_link_libraries(courage PRIVATE prism::prism)
target_compile_definitions(courage PRIVATE CR_VOICE)
