cmake_minimum_required(VERSION 3.25)

project(Autoclicker VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
include(CTest)
find_package(Threads REQUIRED)

FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
)
FetchContent_MakeAvailable(nlohmann_json)

add_library(autoclicker_core STATIC
    src/core/action_engine.cpp
    src/core/autosave.cpp
    src/core/automation_runtime.cpp
    src/core/expression.cpp
    src/core/diagnostics.cpp
    src/core/event_log.cpp
    src/core/feature_registry.cpp
    src/core/graph_history.cpp
    src/core/graph_engine.cpp
    src/core/graph_tools.cpp
    src/core/profile_resolver.cpp
    src/core/run_journal.cpp
    src/core/run_statistics.cpp
    src/core/schedule_service.cpp
    src/core/target_services.cpp
    src/core/trigger_bus.cpp
    src/core/validation.cpp
    src/core/variable_store.cpp
    src/core/v2_validation.cpp
)
target_include_directories(autoclicker_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(autoclicker_core PUBLIC Threads::Threads nlohmann_json::nlohmann_json)

add_library(autoclicker_persistence STATIC
    src/persistence/config_store.cpp
    src/persistence/json_codec.cpp
    src/persistence/portable_package.cpp
    src/persistence/v2_codec.cpp
    src/persistence/v2_config_store.cpp
)
target_include_directories(autoclicker_persistence PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(autoclicker_persistence PUBLIC autoclicker_core nlohmann_json::nlohmann_json)

if(WIN32)
    add_library(autoclicker_platform STATIC
        src/platform/hotkey_manager.cpp
        src/platform/startup_manager.cpp
        src/platform/win32_graph_environment.cpp
        src/platform/win32_input.cpp
        src/platform/win32_target.cpp
        src/platform/win32_vision.cpp
    )
    target_include_directories(autoclicker_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(autoclicker_platform PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(autoclicker_platform PUBLIC autoclicker_core user32 advapi32 gdi32)

    add_executable(autoclicker WIN32
        src/app/application.cpp
        src/app/command_line.cpp
        src/app/main.cpp
        src/ui/main_window.cpp
        resources/app.rc
    )
    target_include_directories(autoclicker PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_definitions(autoclicker PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(autoclicker PRIVATE
        autoclicker_core
        autoclicker_persistence
        autoclicker_platform
        user32
        shell32
        comctl32
        comdlg32
        advapi32
    )
    if(MSVC)
        target_compile_options(autoclicker PRIVATE /W4 /permissive-)
        target_compile_options(autoclicker_core PRIVATE /W4 /permissive-)
        target_compile_options(autoclicker_persistence PRIVATE /W4 /permissive-)
        target_compile_options(autoclicker_platform PRIVATE /W4 /permissive-)
    endif()
endif()

if(BUILD_TESTING)
    add_executable(autoclicker_tests
        tests/test_main.cpp
        tests/core_tests.cpp
        tests/persistence_tests.cpp
        tests/v2_tests.cpp
    )
    target_include_directories(autoclicker_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(autoclicker_tests PRIVATE autoclicker_core autoclicker_persistence)
    add_test(NAME autoclicker_tests COMMAND autoclicker_tests)
endif()
