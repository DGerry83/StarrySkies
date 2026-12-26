cmake_minimum_required(VERSION 4.3.0)

project(StarrySkies VERSION 0.1.0.0 LANGUAGES CXX)

include(FetchContent)

set(COMMONLIB_RUNTIME_VR OFF CACHE BOOL "" FORCE)
set(COMMONLIB_RUNTIME_OG ON CACHE BOOL "" FORCE)
set(COMMONLIB_RUNTIME_NG OFF CACHE BOOL "" FORCE)
set(COMMONLIB_RUNTIME_AE ON CACHE BOOL "" FORCE)
set(COMMONLIB_OPTION_XBYAK OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    CommonLibF4
    GIT_REPOSITORY https://github.com/LucaDotGit/CommonLibF4.git
    GIT_TAG e337150ac993daaa9d089fcddf7a6ce9a6bad42f
    GIT_SHALLOW OFF
)

FetchContent_MakeAvailable(CommonLibF4)
find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)

add_library(StarrySkies SHARED
    src/main.cpp
    src/Composition.cpp
    src/Composition.h
    src/AppConfig.h
)

target_compile_features(StarrySkies PRIVATE cxx_std_23)
target_link_libraries(StarrySkies PRIVATE CommonLibF4::CommonLibF4)

if(MSVC)
    target_compile_options(StarrySkies PRIVATE /W4 /permissive- /EHsc /wd4267 /wd4244)
endif()

set_target_properties(StarrySkies PROPERTIES
    OUTPUT_NAME StarrySkies
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_custom_command(TARGET StarrySkies POST_BUILD
    COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/tools/verify_plugin.py"
        --dll "$<TARGET_FILE:StarrySkies>"
        --readobj "C:/Program Files/LLVM/bin/llvm-readobj.exe"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    COMMENT "Verifying StarrySkies exports and OG/AE PluginVersionData"
    VERBATIM
)

include(CTest)

if(BUILD_TESTING)
    function(add_starry_core_test name)
        add_executable(${name}
            ${ARGN}
        )
        target_compile_features(${name} PRIVATE cxx_std_23)
        target_include_directories(${name} PRIVATE "${CMAKE_SOURCE_DIR}/src")
        if(MSVC)
            target_compile_options(${name} PRIVATE /W4 /permissive- /EHsc /WX)
        endif()
        add_test(NAME ${name} COMMAND ${name})
    endfunction()

    add_starry_core_test(Core.Catalog
        src/Core/Catalog/CatalogValidator.cpp
        tests/Core.Tests/CatalogTests.cpp
    )
    add_starry_core_test(Core.CatalogRotation
        src/Core/Catalog/CatalogRotation.cpp
        tests/Core.Tests/CatalogRotationTests.cpp
    )
    add_starry_core_test(Core.RenderSettings
        src/Core/Rendering/RenderSettingsValidator.cpp
        tests/Core.Tests/RenderSettingsTests.cpp
    )
    add_starry_core_test(Core.Projection
        src/Core/Rendering/StarProjection.cpp
        src/Core/Rendering/MotionVectorProjection.cpp
        tests/Core.Tests/ProjectionTests.cpp
    )
    add_starry_core_test(Core.Recipe
        src/Core/Generation/RecipeValidator.cpp
        tests/Core.Tests/RecipeTests.cpp
    )
    add_starry_core_test(Core.State
        tests/Core.Tests/StateTests.cpp
    )
endif()
