cmake_minimum_required(VERSION 3.21)
project(itsl3 VERSION 1.1.0 LANGUAGES C CXX)

option(ITSL3_BUILD_APP "Build the Qt/QML desktop application" ON)
set(ITSL3_PLUGIN_RUNTIME_SOURCES
    src/app/plugins/PluginPackage.h src/app/plugins/PluginPackage.cpp
    src/app/plugins/PluginHostApi.h src/app/plugins/PluginHostApi.cpp
    src/app/plugins/PluginSecrets.h src/app/plugins/PluginSecrets.cpp
    src/app/plugins/PluginHubs.h src/app/plugins/PluginHubs.cpp
    src/app/plugins/PluginCoreScopes.h src/app/plugins/PluginCoreScopes.cpp
    src/app/plugins/PluginCommands.h src/app/plugins/PluginCommands.cpp
    src/app/plugins/PluginContext.h src/app/plugins/PluginContext.cpp
    src/app/plugins/PluginRuntime.h src/app/plugins/PluginRuntime.cpp
    src/app/plugins/PluginNetScope.h src/app/plugins/PluginNetScope.cpp
    src/app/plugins/PluginProcessScope.h src/app/plugins/PluginProcessScope.cpp
    src/app/plugins/PluginFileScope.h src/app/plugins/PluginFileScope.cpp
    src/app/plugins/PluginAiScope.h src/app/plugins/PluginAiScope.cpp
    src/app/plugins/PluginAiHub.h src/app/plugins/PluginAiHub.cpp
    src/app/plugins/PluginAiTools.h src/app/plugins/PluginAiTools.cpp
    src/app/plugins/PluginSecretsScope.h
    src/app/plugins/PluginCrashScope.h
    src/app/plugins/PluginCordisBridge.h src/app/plugins/PluginCordisBridge.cpp
    src/app/plugins/PluginBootstrap.h
    src/app/plugins/PluginHttpServer.h src/app/plugins/PluginHttpServer.cpp
    src/app/plugins/PluginServerScope.h src/app/plugins/PluginServerScope.cpp
    src/app/plugins/PluginUiBridge.h src/app/plugins/PluginUiBridge.cpp
    src/app/plugins/PluginMarketplace.h src/app/plugins/PluginMarketplace.cpp
    src/app/plugins/PluginManager.h src/app/plugins/PluginManager.cpp
)

option(ITSL3_BUILD_TESTS "Build core tests" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(itsl3_miniz STATIC third_party/miniz/miniz.c)
target_include_directories(itsl3_miniz PUBLIC third_party/miniz)
if(MSVC)
    target_compile_definitions(itsl3_miniz PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
set_target_properties(itsl3_miniz PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(itsl3_tweetnacl STATIC third_party/tweetnacl/tweetnacl.c)
target_include_directories(itsl3_tweetnacl PUBLIC third_party/tweetnacl)
set_target_properties(itsl3_tweetnacl PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(itsl3_core STATIC
    src/core/AppVersion.cpp
    src/core/ZipArchive.cpp
    src/core/TarGzArchive.cpp
    src/core/OfflineProfile.cpp
    src/core/DownloadSource.cpp
    src/core/DownloadScheduler.cpp
    src/core/JavaRecommendation.cpp
    src/core/JavaRequirement.cpp
    src/core/LevelDat.cpp
    src/core/JavaRuntime.cpp
    src/core/LaunchPlan.cpp
    src/core/CrashDoctor.cpp
    src/core/NeoForgeCatalog.cpp
    src/core/UpdateSignature.cpp
)
target_include_directories(itsl3_core PUBLIC include)
target_link_libraries(itsl3_core PRIVATE itsl3_miniz itsl3_tweetnacl)
if(MSVC)
    target_compile_options(itsl3_core PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(itsl3_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(ITSL3_BUILD_TESTS)
    enable_testing()
    add_executable(itsl3_core_tests tests/CoreTests.cpp)
    target_link_libraries(itsl3_core_tests PRIVATE itsl3_core)
    add_test(NAME itsl3_core_tests COMMAND itsl3_core_tests)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Network Qml)
    add_executable(itsl3_icon_tests tests/IconTests.cpp src/app/InstanceIcon.cpp)
    target_include_directories(itsl3_icon_tests PRIVATE src/app)
    target_link_libraries(itsl3_icon_tests PRIVATE Qt6::Core Qt6::Gui)
    add_test(NAME itsl3_icon_tests COMMAND itsl3_icon_tests)

    add_executable(itsl3_content_tests
        tests/ContentProviderTests.cpp
        src/app/content/ContentProviderRegistry.cpp
        src/app/content/CurseForgeSupport.cpp
        src/app/content/CurseForgeContentProvider.cpp
        src/app/content/ModrinthContentProvider.cpp
        src/app/content/ModZhIndex.cpp
    )
    qt_add_resources(itsl3_content_tests "mod_zh_test_assets" PREFIX "/" FILES assets/mod_zh_index.json)
    target_include_directories(itsl3_content_tests PRIVATE src/app)
    target_link_libraries(itsl3_content_tests PRIVATE Qt6::Core Qt6::Gui)
    add_test(NAME itsl3_content_tests COMMAND itsl3_content_tests)

    add_executable(itsl3_launch_hook_tests tests/LaunchHookTests.cpp src/app/launch/LaunchHookRegistry.cpp)
    target_include_directories(itsl3_launch_hook_tests PRIVATE src/app)
    target_link_libraries(itsl3_launch_hook_tests PRIVATE Qt6::Core)
    add_test(NAME itsl3_launch_hook_tests COMMAND itsl3_launch_hook_tests)

    add_executable(itsl3_plugin_tests
        tests/PluginTests.cpp
        tests/PluginV1Tests.h tests/PluginV1Tests.cpp
        ${ITSL3_PLUGIN_RUNTIME_SOURCES}
        src/app/launch/LaunchHookRegistry.h src/app/launch/LaunchHookRegistry.cpp
    )
    set_target_properties(itsl3_plugin_tests PROPERTIES AUTOMOC ON)
    target_include_directories(itsl3_plugin_tests PRIVATE src/app)
    target_link_libraries(itsl3_plugin_tests PRIVATE itsl3_core itsl3_miniz Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml)
    add_test(NAME itsl3_plugin_tests COMMAND itsl3_plugin_tests)
    add_executable(itsl3_launch_mod_tests
        tests/LaunchModTests.cpp
        src/app/launch/LaunchCommandBuilder.h src/app/launch/LaunchCommandBuilder.cpp
        src/app/launch/NativesExtractor.h src/app/launch/NativesExtractor.cpp
        src/app/mods/ModMetadata.h src/app/mods/ModMetadata.cpp
        src/app/VersionJson.cpp src/app/LaunchRules.cpp
        src/app/JavaCatalog.h src/app/JavaCatalog.cpp
        src/app/JavaManager.h src/app/JavaManager.cpp
        src/app/AppPaths.h src/app/AppPaths.cpp
    )
    set_target_properties(itsl3_launch_mod_tests PROPERTIES AUTOMOC ON)
    target_include_directories(itsl3_launch_mod_tests PRIVATE src/app third_party/miniz)
    target_link_libraries(itsl3_launch_mod_tests PRIVATE itsl3_core itsl3_miniz Qt6::Core Qt6::Gui Qt6::Network)
    add_test(NAME itsl3_launch_mod_tests COMMAND itsl3_launch_mod_tests)
endif()

if(ITSL3_BUILD_APP)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Quick QuickControls2 Network)
    qt_standard_project_setup(REQUIRES 6.2)
    if(Qt6_VERSION VERSION_GREATER_EQUAL 6.5)
        qt_policy(SET QTP0001 NEW)
    endif()

    qt_add_executable(itsl3
        src/app/main.cpp
        src/app/AppPaths.h src/app/AppPaths.cpp
        src/app/AccountStore.h src/app/AccountStore.cpp
        src/app/VersionJson.h src/app/VersionJson.cpp
        src/app/LaunchRules.h src/app/LaunchRules.cpp
        src/app/VersionRepository.h src/app/VersionRepository.cpp
        src/app/GameLauncher.h src/app/GameLauncher.cpp
        src/app/InstanceIcon.h src/app/InstanceIcon.cpp
        src/app/content/ContentProviderRegistry.h src/app/content/ContentProviderRegistry.cpp
        src/app/content/CurseForgeSupport.h src/app/content/CurseForgeSupport.cpp
        src/app/content/CurseForgeContentProvider.h src/app/content/CurseForgeContentProvider.cpp
        src/app/content/ModrinthContentProvider.h src/app/content/ModrinthContentProvider.cpp
        src/app/content/ModZhIndex.h src/app/content/ModZhIndex.cpp
        src/app/launch/ILaunchHook.h
        src/app/launch/LaunchHookRegistry.h src/app/launch/LaunchHookRegistry.cpp
        src/app/launch/LaunchCommandBuilder.h src/app/launch/LaunchCommandBuilder.cpp
        src/app/launch/NativesExtractor.h src/app/launch/NativesExtractor.cpp
        src/app/mods/ModMetadata.h src/app/mods/ModMetadata.cpp
        ${ITSL3_PLUGIN_RUNTIME_SOURCES}
        src/app/plugins/PluginView.h src/app/plugins/PluginView.cpp
        src/app/GlassShatter.h src/app/GlassShatter.cpp
        src/app/GameRepair.h src/app/GameRepair.cpp
        src/app/InstanceFiles.h src/app/InstanceFiles.cpp
        src/app/JavaCatalog.h src/app/JavaCatalog.cpp
        src/app/JavaManager.h src/app/JavaManager.cpp
        src/app/TerracottaManager.h src/app/TerracottaManager.cpp
        src/app/Backend.h src/app/Backend.cpp
        src/app/UpdateFeed.h src/app/UpdateFeed.cpp
    )
    target_include_directories(itsl3 PRIVATE src/app third_party/miniz ${CMAKE_CURRENT_SOURCE_DIR}/resources)
    if(WIN32)
        target_sources(itsl3 PRIVATE resources/itsl3.rc)
        set_source_files_properties(resources/itsl3.rc PROPERTIES
            OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.ico")
    endif()
    qt_add_resources(itsl3 "app_icon"
        PREFIX "/appicon"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/resources"
        FILES
            resources/app-icon-16.png
            resources/app-icon-24.png
            resources/app-icon-32.png
            resources/app-icon-48.png
            resources/app-icon-64.png
            resources/app-icon-128.png
    )
    # 版本号从 project() 注入，避免 main.cpp 硬编码后忘记随版本更新
    target_compile_definitions(itsl3 PRIVATE ITSL3_VERSION="${PROJECT_VERSION}")
    target_link_libraries(itsl3 PRIVATE
        itsl3_core
        itsl3_miniz
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Network
    )
    if(WIN32)
        target_link_libraries(itsl3 PRIVATE crypt32 dwmapi)
    endif()
    if(MSVC)
        target_compile_options(itsl3 PRIVATE /utf-8)
    endif()
    qt_add_resources(itsl3 "itsl3_assets"
        PREFIX "/"
        FILES
            assets/blocks/grass.png
            assets/blocks/command.png
            assets/blocks/cobble.png
            assets/blocks/anvil.png
            assets/blocks/fabric.png
            assets/blocks/neoforge.png
            assets/blocks/grasspath.png
            assets/blocks/egg.png
            assets/blocks/goldblock.png
            assets/blocks/redstoneblock.png
            assets/blocks/lampon.png
            assets/blocks/lampoff.png
            assets/mod_zh_index.json
    )
    qt_add_qml_module(itsl3
        URI itsl3
        VERSION 1.0
        QML_FILES
            qml/Main.qml
            qml/components/AccountAvatar.qml
            qml/components/AppCard.qml
            qml/components/AppButton.qml
            qml/components/AppComboBox.qml
            qml/components/AppProgress.qml
            qml/components/AppSpinBox.qml
            qml/components/AppSwitch.qml
            qml/components/Badge.qml
            qml/components/BrandMark.qml
            qml/components/CommandPaletteDialog.qml
            qml/components/GameIcon.qml
            qml/components/GlassShatter.qml
            qml/components/WindowButton.qml
            qml/components/Callout.qml
            qml/components/Icon.qml
            qml/components/NavButton.qml
            qml/components/Field.qml
            qml/pages/HomePage.qml
            qml/pages/InstancesPage.qml
            qml/pages/DownloadsPage.qml
            qml/pages/ContentPage.qml
            qml/pages/VersionDetailView.qml
            qml/pages/ContentDetailView.qml
            qml/pages/AccountsPage.qml
            qml/pages/DiagnosePage.qml
            qml/pages/TasksPage.qml
            qml/pages/MultiplayerPage.qml
            qml/pages/FeedbackPage.qml
            qml/pages/SettingsPage.qml
            qml/pages/PluginsPage.qml
            qml/pages/PluginPageHost.qml
            qml/components/pluginui/PluginUiNode.qml
            qml/components/pluginui/PluginUiView.qml
            qml/pages/PluginUiPage.qml
            qml/pages/PluginUiDialog.qml
            qml/pages/PluginMarketPage.qml
            qml/pages/PluginInstallDialog.qml
            qml/components/AiConfirmDialog.qml
    )
    if(ITSL3_BUILD_TESTS)
        add_executable(itsl3_app_tests tests/AppTests.cpp src/app/VersionJson.cpp src/app/LaunchRules.cpp src/app/JavaCatalog.cpp src/app/InstanceFiles.cpp src/app/UpdateFeed.cpp src/core/AppVersion.cpp src/core/NeoForgeCatalog.cpp)
        target_include_directories(itsl3_app_tests PRIVATE include)
        target_include_directories(itsl3_app_tests PRIVATE src/app)
        target_link_libraries(itsl3_app_tests PRIVATE Qt6::Core Qt6::Network)
        add_test(NAME itsl3_app_tests COMMAND itsl3_app_tests)
    endif()
    if(ITSL3_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
        add_executable(itsl3_backend_tests
            tests/BackendSmokeTests.cpp
            src/app/AppPaths.cpp
            src/app/AccountStore.cpp
            src/app/VersionJson.cpp
            src/app/LaunchRules.cpp
            src/app/VersionRepository.cpp
            src/app/GameLauncher.cpp
            src/app/InstanceIcon.cpp
            src/app/content/ContentProviderRegistry.cpp
            src/app/content/CurseForgeSupport.cpp
            src/app/content/CurseForgeContentProvider.cpp
            src/app/content/ModrinthContentProvider.cpp
            src/app/content/ModZhIndex.cpp
            src/app/launch/LaunchHookRegistry.cpp
            src/app/launch/LaunchCommandBuilder.cpp
            src/app/launch/NativesExtractor.cpp
            src/app/mods/ModMetadata.cpp
            ${ITSL3_PLUGIN_RUNTIME_SOURCES}
            src/app/plugins/PluginView.cpp
            src/app/GameRepair.cpp
            src/app/InstanceFiles.cpp
            src/app/JavaCatalog.cpp
            src/app/JavaManager.cpp
            src/app/TerracottaManager.cpp
            src/app/Backend.cpp
            src/app/UpdateFeed.cpp
        )
        qt_add_resources(itsl3_backend_tests "backend_smoke_assets" PREFIX "/" FILES assets/mod_zh_index.json)
        set_target_properties(itsl3_backend_tests PROPERTIES AUTOMOC ON)
        target_include_directories(itsl3_backend_tests PRIVATE src/app third_party/miniz)
        target_compile_definitions(itsl3_backend_tests PRIVATE ITSL3_VERSION="${PROJECT_VERSION}")
        target_link_libraries(itsl3_backend_tests PRIVATE
            itsl3_core itsl3_miniz Qt6::Core Qt6::Gui Qt6::Network Qt6::Quick Qt6::QuickControls2)
        add_test(NAME itsl3_backend_tests COMMAND itsl3_backend_tests)
    endif()

    set_target_properties(itsl3 PROPERTIES
        WIN32_EXECUTABLE TRUE
        MACOSX_BUNDLE FALSE
    )
    if(NOT WIN32)
        set_target_properties(itsl3 PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    endif()
endif()
