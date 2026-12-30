cmake_minimum_required(VERSION 4.3.0)

project(StarrySkies VERSION 1.1.0.0 LANGUAGES CXX)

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
include(CTest)

set(STARRYSKIES_BUILD_TESTING "${BUILD_TESTING}")
set(BUILD_TESTING OFF)
FetchContent_Declare(
    TheStars
    GIT_REPOSITORY https://github.com/DGerry83/TheStars.git
    GIT_TAG 1993eafb5f930ba3b36c513d7a7cae8932992e40
    GIT_SHALLOW OFF
    EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(TheStars)
set(BUILD_TESTING "${STARRYSKIES_BUILD_TESTING}")
unset(STARRYSKIES_BUILD_TESTING)
set(THESTARS_STRC_SOURCES
    "${thestars_SOURCE_DIR}/src/Infrastructure/Catalog/StrcReader.cpp"
    "${thestars_SOURCE_DIR}/src/Infrastructure/Catalog/StrcWriter.cpp"
)

find_package(nlohmann_json CONFIG REQUIRED)
set(STARRYSKIES_DMUI_INCLUDE_DIR
    "C:/Users/Matt/source/repos/fallout4-community-shaders/extern/CommonLibF4/lib/dearmoddingui-api/include"
    CACHE PATH "Dear Modding UI raw C ABI headers")

find_program(STARRYSKIES_FXC_EXECUTABLE NAMES fxc.exe fxc)
if(NOT STARRYSKIES_FXC_EXECUTABLE)
    get_filename_component(starry_skies_kits_root
        "[HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows Kits\\Installed Roots;KitsRoot10]" ABSOLUTE)
    if(starry_skies_kits_root)
        file(GLOB starry_skies_fxc_candidates LIST_DIRECTORIES FALSE
            "${starry_skies_kits_root}/bin/*/x64/fxc.exe")
        if(starry_skies_fxc_candidates)
            list(SORT starry_skies_fxc_candidates COMPARE NATURAL ORDER DESCENDING)
            list(GET starry_skies_fxc_candidates 0 STARRYSKIES_FXC_EXECUTABLE)
        endif()
    endif()
endif()
if(NOT STARRYSKIES_FXC_EXECUTABLE)
    message(FATAL_ERROR "fxc.exe is required to compile Starry Skies shaders")
endif()

include(cmake/StarrySkiesShaders.cmake)
starry_skies_compile_shader(STARRYSKIES_VS_SHADER StarSplat.vert.hlsl StarSplatVert vs_5_0 kStarSplatVertexShader)
starry_skies_compile_shader(STARRYSKIES_PS_SHADER StarSplat.pixel.hlsl StarSplatPixel ps_5_0 kStarSplatPixelShader)
starry_skies_compile_shader(STARRYSKIES_SMOOTH_VS_SHADER SmoothDownsample.hlsl SmoothFullscreenVert vs_5_0 kSmoothFullscreenVertexShader vs_main)
starry_skies_compile_shader(STARRYSKIES_SMOOTH_DOWN_SHADER SmoothDownsample.hlsl SmoothDownsample ps_5_0 kSmoothDownsamplePixelShader)
starry_skies_compile_shader(STARRYSKIES_SMOOTH_UP_SHADER SmoothUpsample.hlsl SmoothUpsample ps_5_0 kSmoothUpsamplePixelShader)
add_custom_target(StarrySkiesShaders DEPENDS
    ${STARRYSKIES_VS_SHADER}
    ${STARRYSKIES_PS_SHADER}
    ${STARRYSKIES_SMOOTH_VS_SHADER}
    ${STARRYSKIES_SMOOTH_DOWN_SHADER}
    ${STARRYSKIES_SMOOTH_UP_SHADER}
)

add_library(StarrySkies SHARED
    src/main.cpp
    src/Composition.cpp
    src/Composition.h
    src/AppConfig.h
    src/Infrastructure/F4SE/RuntimeSupport.cpp
    src/Infrastructure/F4SE/AlignmentRuntime.cpp
    src/Infrastructure/F4SE/SiderealSkyAdapter.cpp
    src/Infrastructure/F4SE/StarRenderHook.cpp
    src/Infrastructure/F4SE/CelestialCompositionBridge.cpp
    src/Infrastructure/F4SE/PostUpscaleRenderHook.cpp
    src/Infrastructure/F4SE/PostUpscaleFramePolicy.cpp
    src/Infrastructure/F4SE/PostUpscaleFrameReader.cpp
    src/Infrastructure/F4SE/PostUpscaleRenderCoordinator.cpp
    src/Infrastructure/F4SE/EngineFrameReader.cpp
    src/Infrastructure/Rendering/AlignmentImageCapture.cpp
    src/Infrastructure/Rendering/CatalogPreviewHandoff.cpp
    src/Infrastructure/Rendering/D3D11StateScope.cpp
    src/Infrastructure/Rendering/D3D11StarRenderer.cpp
    src/Infrastructure/Rendering/D3D11SmoothBloomPipeline.cpp
    src/Core/Catalog/CatalogRotation.cpp
    src/Core/Catalog/CatalogValidator.cpp
    src/Core/Generation/RecipeValidator.cpp
    src/Core/Rendering/RenderSettingsValidator.cpp
    src/Core/Rendering/SiderealSky.cpp
    src/Application/Rendering/RenderSession.cpp
    src/Application/Diagnostics/DiagnosticsService.cpp
    src/Application/Generation/GenerationJobQueue.cpp
    src/Application/Presentation/RenderingPresenter.cpp
    src/Application/Presentation/GeneratorPresenter.cpp
    src/Application/Presentation/CatalogBrowserPresenter.cpp
    src/Application/Settings/SettingsService.cpp
    src/Application/Catalog/CatalogLoader.cpp
    src/Application/Catalog/CatalogSaver.cpp
    src/Infrastructure/Persistence/JsonSettingsRepository.cpp
    src/Infrastructure/Persistence/JsonRecipeRepository.cpp
    src/Infrastructure/Diagnostics/FileLogger.cpp
    src/Infrastructure/Diagnostics/AlignmentCapture.cpp
    src/Infrastructure/Catalog/CatalogConverter.cpp
    src/Infrastructure/Catalog/StrcCatalogRepository.cpp
    src/Infrastructure/Generation/StandardGenerationExecutor.cpp
    src/Infrastructure/Persistence/WindowsFileSystem.cpp
    src/Infrastructure/Persistence/AtomicFileWriter.cpp
    src/Infrastructure/Persistence/MonotonicClock.cpp
    src/Infrastructure/Persistence/SettingsSaveWorker.cpp
    src/Infrastructure/UI/DmuiHostBridge.cpp
    src/Infrastructure/UI/DmuiCatalogView.cpp
    src/Infrastructure/UI/DmuiGeneratorView.cpp
    src/Infrastructure/UI/DmuiRenderingView.cpp
    src/Infrastructure/UI/DmuiStrings.cpp
    ${THESTARS_STRC_SOURCES}
)

target_compile_features(StarrySkies PRIVATE cxx_std_23)
target_include_directories(StarrySkies PRIVATE "${CMAKE_SOURCE_DIR}/src" "${CMAKE_BINARY_DIR}/generated/shaders" "${thestars_SOURCE_DIR}/src/Infrastructure/Catalog")
target_include_directories(StarrySkies SYSTEM PRIVATE "${STARRYSKIES_DMUI_INCLUDE_DIR}")
target_link_libraries(StarrySkies PRIVATE CommonLibF4::CommonLibF4 TheStars::Core d3d11 nlohmann_json::nlohmann_json)
add_dependencies(StarrySkies StarrySkiesShaders)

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

if(BUILD_TESTING)
    set(STARRYSKIES_FILESYSTEM_SOURCES
        src/Infrastructure/Persistence/WindowsFileSystem.cpp
        src/Infrastructure/Persistence/AtomicFileWriter.cpp
    )
    function(add_starry_test name)
        add_executable(${name}
            ${ARGN}
        )
        target_compile_features(${name} PRIVATE cxx_std_23)
        target_compile_definitions(${name} PRIVATE STARRYSKIES_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
        target_include_directories(${name} PRIVATE "${CMAKE_SOURCE_DIR}/src")
        target_include_directories(${name} SYSTEM PRIVATE "${STARRYSKIES_DMUI_INCLUDE_DIR}")
        if(MSVC)
            target_compile_options(${name} PRIVATE /W4 /permissive- /EHsc /WX /external:anglebrackets /external:W0)
        endif()
        add_test(NAME ${name} COMMAND ${name})
    endfunction()

    function(use_starry_strc_codec name)
        target_sources(${name} PRIVATE ${THESTARS_STRC_SOURCES})
        target_link_libraries(${name} PRIVATE TheStars::Core)
        target_include_directories(${name} PRIVATE "${thestars_SOURCE_DIR}/src/Infrastructure/Catalog")
    endfunction()

    add_starry_test(Core.Catalog
        src/Core/Catalog/CatalogValidator.cpp
        tests/Core.Tests/CatalogTests.cpp
    )
    add_starry_test(Core.CatalogRotation
        src/Core/Catalog/CatalogRotation.cpp
        tests/Core.Tests/CatalogRotationTests.cpp
    )
    add_starry_test(Core.RenderSettings
        src/Core/Rendering/RenderSettingsValidator.cpp
        tests/Core.Tests/RenderSettingsTests.cpp
    )
    add_starry_test(Core.Projection
        src/Core/Rendering/StarProjection.cpp
        src/Core/Rendering/MotionVectorProjection.cpp
        tests/Core.Tests/ProjectionTests.cpp
    )
    add_starry_test(Core.Recipe
        src/Core/Generation/RecipeValidator.cpp
        tests/Core.Tests/RecipeTests.cpp
    )
    add_starry_test(Core.State
        tests/Core.Tests/StateTests.cpp
    )
    add_starry_test(Core.SiderealSky
        src/Core/Rendering/SiderealSky.cpp
        tests/Core.Tests/SiderealSkyTests.cpp
    )
    add_starry_test(Infrastructure.SiderealSkyAdapter
        src/Core/Rendering/SiderealSky.cpp
        src/Infrastructure/F4SE/SiderealSkyAdapter.cpp
        tests/Infrastructure.Tests/SiderealSkyAdapterTests.cpp
    )
    add_starry_test(Infrastructure.Persistence
        ${STARRYSKIES_FILESYSTEM_SOURCES}
        src/Infrastructure/Persistence/MonotonicClock.cpp
        tests/Infrastructure.Tests/PersistenceTests.cpp
    )
    add_starry_test(Infrastructure.StrcRepository
        ${STARRYSKIES_FILESYSTEM_SOURCES}
        src/Core/Catalog/CatalogValidator.cpp
        src/Infrastructure/Catalog/CatalogConverter.cpp
        src/Infrastructure/Catalog/StrcCatalogRepository.cpp
        tests/Infrastructure.Tests/StrcRepositoryTests.cpp
    )
    use_starry_strc_codec(Infrastructure.StrcRepository)
    add_starry_test(Infrastructure.JsonSettingsRepository
        ${STARRYSKIES_FILESYSTEM_SOURCES}
        src/Core/Generation/RecipeValidator.cpp
        src/Core/Rendering/RenderSettingsValidator.cpp
        src/Infrastructure/Persistence/JsonSettingsRepository.cpp
        tests/Infrastructure.Tests/JsonSettingsRepositoryTests.cpp
    )
    target_link_libraries(Infrastructure.JsonSettingsRepository PRIVATE nlohmann_json::nlohmann_json)
    add_starry_test(Infrastructure.JsonRecipeRepository
        ${STARRYSKIES_FILESYSTEM_SOURCES}
        src/Core/Generation/RecipeValidator.cpp
        src/Infrastructure/Persistence/JsonRecipeRepository.cpp
        tests/Infrastructure.Tests/JsonRecipeRepositoryTests.cpp
    )
    target_link_libraries(Infrastructure.JsonRecipeRepository PRIVATE nlohmann_json::nlohmann_json)
    add_starry_test(Application.CatalogUseCase
        ${STARRYSKIES_FILESYSTEM_SOURCES}
        src/Core/Catalog/CatalogValidator.cpp
        src/Application/Catalog/CatalogLoader.cpp
        src/Application/Catalog/CatalogSaver.cpp
        src/Infrastructure/Catalog/CatalogConverter.cpp
        src/Infrastructure/Catalog/StrcCatalogRepository.cpp
        tests/Application.Tests/CatalogUseCaseTests.cpp
    )
    use_starry_strc_codec(Application.CatalogUseCase)
    add_starry_test(Infrastructure.RuntimeSupport
        src/Infrastructure/F4SE/RuntimeSupport.cpp
        tests/Infrastructure.Tests/RuntimeSupportTests.cpp
    )
    target_link_libraries(Infrastructure.RuntimeSupport PRIVATE CommonLibF4::CommonLibF4)
    if(MSVC)
        target_compile_options(Infrastructure.RuntimeSupport PRIVATE /external:anglebrackets /external:W0)
    endif()
    add_starry_test(Infrastructure.StarRenderHook
        src/Infrastructure/F4SE/RuntimeSupport.cpp
        src/Infrastructure/F4SE/StarRenderHook.cpp
        src/Infrastructure/F4SE/EngineFrameReader.cpp
        tests/Infrastructure.Tests/StarRenderHookTests.cpp
    )
    target_link_libraries(Infrastructure.StarRenderHook PRIVATE CommonLibF4::CommonLibF4)
    add_starry_test(Infrastructure.CelestialCompositionBridge
        src/Infrastructure/F4SE/CelestialCompositionBridge.cpp
        tests/Infrastructure.Tests/CelestialCompositionBridgeTests.cpp
    )
    add_starry_test(Infrastructure.PostUpscaleRenderHook
        src/Infrastructure/F4SE/RuntimeSupport.cpp
        src/Infrastructure/F4SE/PostUpscaleRenderHook.cpp
        tests/Infrastructure.Tests/PostUpscaleRenderHookTests.cpp
    )
    target_link_libraries(Infrastructure.PostUpscaleRenderHook PRIVATE CommonLibF4::CommonLibF4)
    target_compile_definitions(Infrastructure.PostUpscaleRenderHook PRIVATE STARRYSKIES_POST_UPSCALE_TESTING)
    add_starry_test(Infrastructure.PostUpscaleFrame
        src/Infrastructure/F4SE/RuntimeSupport.cpp
        src/Infrastructure/F4SE/StarRenderHook.cpp
        src/Infrastructure/F4SE/EngineFrameReader.cpp
        src/Infrastructure/F4SE/PostUpscaleFramePolicy.cpp
        src/Infrastructure/F4SE/PostUpscaleFrameReader.cpp
        tests/Infrastructure.Tests/PostUpscaleFrameTests.cpp
    )
    target_link_libraries(Infrastructure.PostUpscaleFrame PRIVATE CommonLibF4::CommonLibF4 d3d11 dxgi)
    add_starry_test(Infrastructure.PostUpscaleRenderCoordinator
        src/Infrastructure/F4SE/PostUpscaleFramePolicy.cpp
        src/Infrastructure/F4SE/PostUpscaleRenderCoordinator.cpp
        tests/Infrastructure.Tests/PostUpscaleRenderCoordinatorTests.cpp
    )
    target_link_libraries(Infrastructure.PostUpscaleRenderCoordinator PRIVATE CommonLibF4::CommonLibF4)
    add_starry_test(Infrastructure.EngineFrameReader
        src/Infrastructure/F4SE/RuntimeSupport.cpp
        src/Infrastructure/F4SE/StarRenderHook.cpp
        src/Infrastructure/F4SE/EngineFrameReader.cpp
        tests/Infrastructure.Tests/EngineFrameReaderTests.cpp
    )
    target_link_libraries(Infrastructure.EngineFrameReader PRIVATE CommonLibF4::CommonLibF4)
    if(MSVC)
        target_compile_options(Infrastructure.StarRenderHook PRIVATE /external:anglebrackets /external:W0)
        target_compile_options(Infrastructure.EngineFrameReader PRIVATE /external:anglebrackets /external:W0)
    endif()
    add_starry_test(Infrastructure.D3D11StateScope
        src/Infrastructure/F4SE/RuntimeSupport.cpp
        src/Infrastructure/F4SE/StarRenderHook.cpp
        src/Infrastructure/F4SE/EngineFrameReader.cpp
        src/Infrastructure/Rendering/D3D11StateScope.cpp
        tests/Infrastructure.Tests/D3D11StateScopeTests.cpp
    )
    target_link_libraries(Infrastructure.D3D11StateScope PRIVATE CommonLibF4::CommonLibF4 d3d11 d3dcompiler dxgi)
    if(MSVC)
        target_compile_options(Infrastructure.D3D11StateScope PRIVATE /external:anglebrackets /external:W0)
    endif()
    add_starry_test(Infrastructure.D3D11StarRenderer
        src/Core/Catalog/CatalogRotation.cpp
        src/Core/Catalog/CatalogValidator.cpp
        src/Core/Rendering/MotionVectorProjection.cpp
        src/Core/Rendering/RenderSettingsValidator.cpp
        src/Core/Rendering/StarProjection.cpp
        src/Infrastructure/Rendering/AlignmentImageCapture.cpp
        src/Infrastructure/Rendering/D3D11StateScope.cpp
        src/Infrastructure/Rendering/D3D11StarRenderer.cpp
        tests/Infrastructure.Tests/D3D11StarRendererTests.cpp
    )
    target_link_libraries(Infrastructure.D3D11StarRenderer PRIVATE d3d11 d3dcompiler dxgi)
    target_include_directories(Infrastructure.D3D11StarRenderer PRIVATE "${CMAKE_BINARY_DIR}/generated/shaders")
    add_dependencies(Infrastructure.D3D11StarRenderer StarrySkiesShaders)
    add_starry_test(Application.RenderSession
        src/Application/Rendering/RenderSession.cpp
        src/Core/Rendering/RenderSettingsValidator.cpp
        tests/Application.Tests/RenderSessionTests.cpp
    )
    add_starry_test(Application.Diagnostics
        src/Application/Diagnostics/DiagnosticsService.cpp
        src/Infrastructure/Diagnostics/FileLogger.cpp
        tests/Application.Tests/DiagnosticsServiceTests.cpp
    )
    add_starry_test(Application.SettingsService
        ${STARRYSKIES_FILESYSTEM_SOURCES}
        src/Core/Generation/RecipeValidator.cpp
        src/Core/Rendering/RenderSettingsValidator.cpp
        src/Infrastructure/Persistence/JsonSettingsRepository.cpp
        src/Application/Settings/SettingsService.cpp
        tests/Application.Tests/SettingsServiceTests.cpp
    )
    target_link_libraries(Application.SettingsService PRIVATE nlohmann_json::nlohmann_json)
    add_starry_test(Application.RenderingPresenter
        src/Core/Generation/RecipeValidator.cpp
        src/Core/Rendering/RenderSettingsValidator.cpp
        src/Application/Settings/SettingsService.cpp
        src/Application/Presentation/RenderingPresenter.cpp
        tests/Application.Tests/RenderingPresenterTests.cpp
    )
    add_starry_test(Infrastructure.DmuiHostBridge
        src/Infrastructure/UI/DmuiHostBridge.cpp
        src/Infrastructure/UI/DmuiStrings.cpp
        tests/Infrastructure.Tests/DmuiHostBridgeTests.cpp
    )
    add_starry_test(Infrastructure.DmuiRenderingView
        src/Core/Generation/RecipeValidator.cpp
        src/Core/Rendering/RenderSettingsValidator.cpp
        src/Application/Settings/SettingsService.cpp
        src/Application/Presentation/RenderingPresenter.cpp
        src/Infrastructure/UI/DmuiHostBridge.cpp
        src/Infrastructure/UI/DmuiStrings.cpp
        src/Infrastructure/UI/DmuiRenderingView.cpp
        tests/Infrastructure.Tests/DmuiRenderingViewTests.cpp
    )
    add_starry_test(Infrastructure.SettingsSaveWorker
        src/Core/Generation/RecipeValidator.cpp
        src/Core/Rendering/RenderSettingsValidator.cpp
        src/Application/Settings/SettingsService.cpp
        src/Infrastructure/Persistence/SettingsSaveWorker.cpp
        tests/Infrastructure.Tests/SettingsSaveWorkerTests.cpp
    )
    add_starry_test(Application.GenerationJobQueue
        src/Core/Generation/RecipeValidator.cpp
        src/Application/Generation/GenerationJobQueue.cpp
        tests/Application.Tests/GenerationJobQueueTests.cpp
    )
    add_starry_test(Infrastructure.StandardGenerationExecutor
        src/Infrastructure/Catalog/CatalogConverter.cpp
        src/Infrastructure/Generation/StandardGenerationExecutor.cpp
        tests/Infrastructure.Tests/StandardGenerationExecutorTests.cpp
    )
    target_link_libraries(Infrastructure.StandardGenerationExecutor PRIVATE TheStars::Core)
    set(STARRYSKIES_GENERATOR_PRESENTER_TEST_SOURCES
        src/Core/Catalog/CatalogValidator.cpp
        src/Core/Generation/RecipeValidator.cpp
        src/Core/Rendering/RenderSettingsValidator.cpp
        src/Application/Catalog/CatalogLoader.cpp
        src/Application/Catalog/CatalogSaver.cpp
        src/Application/Generation/GenerationJobQueue.cpp
        src/Application/Presentation/GeneratorPresenter.cpp
        src/Application/Settings/SettingsService.cpp
        src/Infrastructure/Catalog/CatalogConverter.cpp
        src/Infrastructure/Catalog/StrcCatalogRepository.cpp
        src/Infrastructure/Persistence/AtomicFileWriter.cpp
        src/Infrastructure/Persistence/JsonRecipeRepository.cpp
        src/Infrastructure/Persistence/JsonSettingsRepository.cpp
        src/Infrastructure/Persistence/WindowsFileSystem.cpp
    )
    add_starry_test(Application.GeneratorPresenter
        ${STARRYSKIES_GENERATOR_PRESENTER_TEST_SOURCES}
        tests/Application.Tests/GeneratorPresenterTests.cpp
    )
    use_starry_strc_codec(Application.GeneratorPresenter)
    target_link_libraries(Application.GeneratorPresenter PRIVATE nlohmann_json::nlohmann_json)
    add_starry_test(Application.CatalogBrowserPresenter
        ${STARRYSKIES_GENERATOR_PRESENTER_TEST_SOURCES}
        src/Application/Presentation/CatalogBrowserPresenter.cpp
        tests/Application.Tests/CatalogBrowserPresenterTests.cpp
    )
    use_starry_strc_codec(Application.CatalogBrowserPresenter)
    target_link_libraries(Application.CatalogBrowserPresenter PRIVATE nlohmann_json::nlohmann_json)
    add_starry_test(Infrastructure.CatalogPreviewHandoff
        src/Infrastructure/Rendering/CatalogPreviewHandoff.cpp
        tests/Infrastructure.Tests/CatalogPreviewHandoffTests.cpp
    )
    add_starry_test(Infrastructure.AlignmentCapture
        src/Core/Catalog/CatalogRotation.cpp
        src/Infrastructure/Diagnostics/AlignmentCapture.cpp
        tests/Infrastructure.Tests/AlignmentCaptureTests.cpp
    )
    target_link_libraries(Infrastructure.AlignmentCapture PRIVATE nlohmann_json::nlohmann_json)
    add_starry_test(Infrastructure.DmuiCatalogView
        ${STARRYSKIES_GENERATOR_PRESENTER_TEST_SOURCES}
        src/Application/Presentation/CatalogBrowserPresenter.cpp
        src/Infrastructure/UI/DmuiCatalogView.cpp
        src/Infrastructure/UI/DmuiHostBridge.cpp
        src/Infrastructure/UI/DmuiStrings.cpp
        tests/Infrastructure.Tests/DmuiCatalogViewTests.cpp
    )
    use_starry_strc_codec(Infrastructure.DmuiCatalogView)
    target_link_libraries(Infrastructure.DmuiCatalogView PRIVATE nlohmann_json::nlohmann_json)
    add_starry_test(Infrastructure.DmuiGeneratorView
        ${STARRYSKIES_GENERATOR_PRESENTER_TEST_SOURCES}
        src/Application/Presentation/CatalogBrowserPresenter.cpp
        src/Infrastructure/UI/DmuiGeneratorView.cpp
        src/Infrastructure/UI/DmuiHostBridge.cpp
        src/Infrastructure/UI/DmuiStrings.cpp
        tests/Infrastructure.Tests/DmuiGeneratorViewTests.cpp
    )
    use_starry_strc_codec(Infrastructure.DmuiGeneratorView)
    target_link_libraries(Infrastructure.DmuiGeneratorView PRIVATE nlohmann_json::nlohmann_json)
    add_starry_test(Infrastructure.D3D11SmoothBloomPipeline
        src/Infrastructure/Rendering/D3D11StateScope.cpp
        src/Infrastructure/Rendering/D3D11SmoothBloomPipeline.cpp
        tests/Infrastructure.Tests/D3D11SmoothBloomPipelineTests.cpp
    )
    target_link_libraries(Infrastructure.D3D11SmoothBloomPipeline PRIVATE d3d11 d3dcompiler dxgi)
    target_include_directories(Infrastructure.D3D11SmoothBloomPipeline PRIVATE "${CMAKE_BINARY_DIR}/generated/shaders")
    add_dependencies(Infrastructure.D3D11SmoothBloomPipeline StarrySkiesShaders)
endif()
