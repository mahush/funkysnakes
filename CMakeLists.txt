cmake_minimum_required(VERSION 3.12)

# Enable generation of compile_commands.json
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

project(snake LANGUAGES CXX)

# Set C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

message(STATUS "C++ Compiler: ${CMAKE_CXX_COMPILER}")
message(STATUS "C++ Compiler Version: ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "C++ Standard: C++${CMAKE_CXX_STANDARD}")

# Give downloaded archives the time of extraction as timestamp, here and in fetched projects; silences CMake's CMP0135
# warning
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
set(CMAKE_POLICY_DEFAULT_CMP0135 NEW)

# Fetch funkyactors via FetchContent
include(FetchContent)
message(STATUS "Downloading funkyactors via FetchContent")
FetchContent_Declare(
  funkyactors
  GIT_REPOSITORY https://github.com/mahush/funkyactors.git
  GIT_TAG main
)
FetchContent_MakeAvailable(funkyactors)

# Fetch funkypipes via FetchContent
message(STATUS "Downloading funkypipes via FetchContent")
FetchContent_Declare(
  funkypipes
  GIT_REPOSITORY https://github.com/mahush/funkypipes.git
  GIT_TAG main
)
FetchContent_MakeAvailable(funkypipes)

# Fetch FTXUI via FetchContent: terminal UI of the Orbital Orders shell
message(STATUS "Downloading FTXUI via FetchContent")
set(FTXUI_QUIET ON CACHE BOOL "" FORCE)
set(FTXUI_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  ftxui
  GIT_REPOSITORY https://github.com/ArthurSonzogni/FTXUI.git
  GIT_TAG v7.0.3
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(ftxui)

# Create an interface library for funkypipes
add_library(funkypipes INTERFACE)
target_include_directories(funkypipes INTERFACE ${funkypipes_SOURCE_DIR}/include)

# Main executable
add_executable(snake_actors
  src/main.cpp
  semantic_artifacts/src/domain/classic/classic_arena_authority.cpp
  semantic_artifacts/src/domain/classic/classic_game_lifecycle_authority.cpp
  semantic_artifacts/src/domain/classic/scoring_policy.cpp
  semantic_artifacts/src/domain/classic/classic_game_domain_application.cpp
  semantic_artifacts/src/domain/classic/steering_authority.cpp
  semantic_artifacts/src/domain/common/game_logic.cpp
  semantic_artifacts/src/domain/common/snake_predicates.cpp
  src/game_manager_actor.cpp
  src/game_engine_actor.cpp
  src/input_actor.cpp
  src/stdin_reader.cpp
  src/renderer_actor.cpp
  semantic_artifacts/src/domain/common/snake_authority.cpp
  src/utility.cpp
  src/logger.cpp
)

target_include_directories(snake_actors PRIVATE
  ${PROJECT_SOURCE_DIR}/include
  ${PROJECT_SOURCE_DIR}/semantic_artifacts/include
)

target_link_libraries(snake_actors PRIVATE funkyactors funkypipes)

target_compile_options(snake_actors PRIVATE
  -Wall -Wextra -Wpedantic -Werror
  $<$<CONFIG:Debug>:-g -O0>
  $<$<CONFIG:Release>:-O3>
)

# Orbital Orders domain runner: prints traces of the Domain Application, no platform needed
add_executable(orbital_domain_runner
  src/orbital_domain_runner.cpp
  semantic_artifacts/src/domain/orbital/arena_authority.cpp
  semantic_artifacts/src/domain/orbital/food_identity_authority.cpp
  semantic_artifacts/src/domain/orbital/round_authority.cpp
  semantic_artifacts/src/domain/orbital/handover_authority.cpp
  semantic_artifacts/src/domain/orbital/order_selection_authority.cpp
  semantic_artifacts/src/domain/orbital/orbital_game_domain_application.cpp
  semantic_artifacts/src/domain/orbital/game_boundary.cpp
  semantic_artifacts/src/domain/orbital/routing_policy.cpp
  semantic_artifacts/src/domain/orbital/scoring_policy.cpp
  semantic_artifacts/src/domain/common/game_logic.cpp
  semantic_artifacts/src/domain/common/snake_authority.cpp
  semantic_artifacts/src/domain/common/snake_predicates.cpp
)

target_include_directories(orbital_domain_runner PRIVATE
  ${PROJECT_SOURCE_DIR}/include
  ${PROJECT_SOURCE_DIR}/semantic_artifacts/include
)

target_link_libraries(orbital_domain_runner PRIVATE funkypipes)

target_compile_options(orbital_domain_runner PRIVATE
  -Wall -Wextra -Wpedantic -Werror
  $<$<CONFIG:Debug>:-g -O0>
  $<$<CONFIG:Release>:-O3>
)

# Sources of a game over the loopback realization, shared by the loopback runner and the conformance tests
set(ORBITAL_LOOPBACK_SOURCES
  realizations/orbital_loopback/comparison.cpp
  realizations/orbital_loopback/observations.cpp
  realizations/orbital_loopback/host_composition.cpp
  realizations/orbital_loopback/phone_composition.cpp
  realizations/orbital_loopback/platform_application.cpp
  realizations/orbital_loopback/run_inputs.cpp
  realizations/orbital_loopback/loopback_platform_simulation.cpp
  realizations/orbital_loopback/domain_execution_simulation.cpp
  realizations/orbital_loopback/conformance_runs.cpp
  realizations/orbital_loopback/event_queue.cpp
  realizations/orbital_loopback/uniform_int.cpp
  semantic_artifacts/src/platform/orbital/phone_fact_reception_authority.cpp
  semantic_artifacts/src/platform/orbital/transmission_participation_policy.cpp
  semantic_artifacts/src/platform/orbital/link_delivery_guarantee.cpp
  semantic_artifacts/src/platform/orbital/timing_assumption.cpp
  semantic_artifacts/src/domain/orbital/arena_authority.cpp
  semantic_artifacts/src/domain/orbital/food_identity_authority.cpp
  semantic_artifacts/src/domain/orbital/round_authority.cpp
  semantic_artifacts/src/domain/orbital/handover_authority.cpp
  semantic_artifacts/src/domain/orbital/order_selection_authority.cpp
  semantic_artifacts/src/domain/orbital/orbital_game_domain_application.cpp
  semantic_artifacts/src/domain/orbital/game_boundary.cpp
  semantic_artifacts/src/domain/orbital/routing_policy.cpp
  semantic_artifacts/src/domain/orbital/scoring_policy.cpp
  semantic_artifacts/src/domain/common/game_logic.cpp
  semantic_artifacts/src/domain/common/snake_authority.cpp
  semantic_artifacts/src/domain/common/snake_predicates.cpp
)

# Orbital Orders loopback runner: one game over the loopback realization in simulated time, compared with the Domain
# Application
add_executable(orbital_loopback_runner
  src/orbital_loopback_runner.cpp
  ${ORBITAL_LOOPBACK_SOURCES}
)

target_include_directories(orbital_loopback_runner PRIVATE
  ${PROJECT_SOURCE_DIR}/include
  ${PROJECT_SOURCE_DIR}/semantic_artifacts/include
  ${PROJECT_SOURCE_DIR}/realizations
)

target_link_libraries(orbital_loopback_runner PRIVATE funkypipes)

target_compile_options(orbital_loopback_runner PRIVATE
  -Wall -Wextra -Wpedantic -Werror
  $<$<CONFIG:Debug>:-g -O0>
  $<$<CONFIG:Release>:-O3>
)

# Orbital Orders in the terminal: thin shell around the Orbital Game Domain Application
add_executable(orbital_snake
  src/orbital_snake.cpp
  src/orbital_frame.cpp
  src/orbital_view.cpp
  src/orbital_controls.cpp
  semantic_artifacts/src/domain/orbital/arena_authority.cpp
  semantic_artifacts/src/domain/orbital/food_identity_authority.cpp
  semantic_artifacts/src/domain/orbital/round_authority.cpp
  semantic_artifacts/src/domain/orbital/handover_authority.cpp
  semantic_artifacts/src/domain/orbital/order_selection_authority.cpp
  semantic_artifacts/src/domain/orbital/orbital_game_domain_application.cpp
  semantic_artifacts/src/domain/orbital/game_boundary.cpp
  semantic_artifacts/src/domain/orbital/routing_policy.cpp
  semantic_artifacts/src/domain/orbital/scoring_policy.cpp
  semantic_artifacts/src/domain/common/game_logic.cpp
  semantic_artifacts/src/domain/common/snake_authority.cpp
  semantic_artifacts/src/domain/common/snake_predicates.cpp
)
target_include_directories(orbital_snake PRIVATE
  ${PROJECT_SOURCE_DIR}/include
  ${PROJECT_SOURCE_DIR}/semantic_artifacts/include
)
target_link_libraries(orbital_snake PRIVATE funkypipes ftxui::component ftxui::dom ftxui::screen)
target_compile_options(orbital_snake PRIVATE
  -Wall -Wextra -Wpedantic -Werror
  $<$<CONFIG:Debug>:-g -O0>
  $<$<CONFIG:Release>:-O3>
)

# Optional: Build tests (ON by default for development)
option(SNAKE_BUILD_TESTS "Build snake unit tests" ON)
if(SNAKE_BUILD_TESTS)
  include(FetchContent)
  FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
  )
  FetchContent_MakeAvailable(googletest)

  # Suppress warnings for gtest and gmock
  if(TARGET gtest)
    target_compile_options(gtest PRIVATE -w)
  endif()
  if(TARGET gmock)
    target_compile_options(gmock PRIVATE -w)
  endif()

  enable_testing()
  add_executable(test_snake
    tests/test_actors.cpp
    tests/test_generic_lens.cpp
    tests/test_container_utils.cpp
    tests/test_classic_arena_authority.cpp
    tests/test_steering_authority.cpp
    tests/test_snake_authority.cpp
    tests/test_classic_game_lifecycle_authority.cpp
    tests/test_scoring_policy.cpp
    tests/test_difficulty_policy.cpp
    tests/test_orbital_pacing_policy.cpp
    tests/test_orbital_transmission_schedule_policy.cpp
    tests/test_orbital_transmission_participation_policy.cpp
    semantic_artifacts/src/platform/orbital/transmission_participation_policy.cpp
    tests/test_orbital_link_delivery_guarantee.cpp
    semantic_artifacts/src/platform/orbital/link_delivery_guarantee.cpp
    tests/test_orbital_timing_assumption.cpp
    semantic_artifacts/src/platform/orbital/timing_assumption.cpp
    tests/test_orbital_phone_fact_reception_authority.cpp
    semantic_artifacts/src/platform/orbital/phone_fact_reception_authority.cpp
    tests/test_orbital_phone_composition.cpp
    tests/test_orbital_platform_application.cpp
    realizations/orbital_loopback/phone_composition.cpp
    tests/test_orbital_host_composition.cpp
    tests/test_orbital_loopback.cpp
    tests/test_orbital_loopback_observations.cpp
    tests/test_orbital_loopback_comparison.cpp
    tests/test_orbital_loopback_event_queue.cpp
    tests/test_orbital_loopback_uniform_int.cpp
    realizations/orbital_loopback/host_composition.cpp
    realizations/orbital_loopback/observations.cpp
    realizations/orbital_loopback/platform_application.cpp
    realizations/orbital_loopback/run_inputs.cpp
    realizations/orbital_loopback/loopback_platform_simulation.cpp
    realizations/orbital_loopback/domain_execution_simulation.cpp
    realizations/orbital_loopback/conformance_runs.cpp
    realizations/orbital_loopback/event_queue.cpp
    realizations/orbital_loopback/uniform_int.cpp
    realizations/orbital_loopback/comparison.cpp
    tests/test_orbital_admission_policy.cpp
    tests/test_orbital_routing_policy.cpp
    tests/test_orbital_order_selection_authority.cpp
    semantic_artifacts/src/domain/orbital/order_selection_authority.cpp
    tests/test_orbital_arena_authority.cpp
    semantic_artifacts/src/domain/orbital/arena_authority.cpp
    semantic_artifacts/src/domain/orbital/food_identity_authority.cpp
    tests/test_orbital_scoring_policy.cpp
    semantic_artifacts/src/domain/orbital/scoring_policy.cpp
    tests/test_orbital_round_authority.cpp
    tests/test_orbital_handover_authority.cpp
    tests/test_orbital_food_identity_authority.cpp
    semantic_artifacts/src/domain/orbital/round_authority.cpp
    semantic_artifacts/src/domain/orbital/handover_authority.cpp
    tests/test_orbital_game_boundary.cpp
    tests/test_orbital_game_domain_application.cpp
    tests/test_orbital_delivery_order.cpp
    tests/test_orbital_frame.cpp
    src/orbital_frame.cpp
    tests/test_orbital_controls.cpp
    src/orbital_controls.cpp
    semantic_artifacts/src/domain/orbital/orbital_game_domain_application.cpp
    semantic_artifacts/src/domain/orbital/game_boundary.cpp
    semantic_artifacts/src/domain/orbital/routing_policy.cpp
    tests/test_classic_game_domain_application.cpp
    semantic_artifacts/src/domain/classic/classic_arena_authority.cpp
    semantic_artifacts/src/domain/classic/classic_game_lifecycle_authority.cpp
    semantic_artifacts/src/domain/classic/scoring_policy.cpp
    semantic_artifacts/src/domain/classic/classic_game_domain_application.cpp
    semantic_artifacts/src/domain/classic/steering_authority.cpp
    semantic_artifacts/src/domain/common/game_logic.cpp
    semantic_artifacts/src/domain/common/snake_predicates.cpp
    src/game_manager_actor.cpp
    src/game_engine_actor.cpp
    src/input_actor.cpp
    src/stdin_reader.cpp
    src/renderer_actor.cpp
    semantic_artifacts/src/domain/common/snake_authority.cpp
    src/utility.cpp
    src/logger.cpp
  )

  target_link_libraries(test_snake PRIVATE gtest_main gmock_main funkyactors funkypipes)
  target_include_directories(test_snake PRIVATE
    ${PROJECT_SOURCE_DIR}/include
    ${PROJECT_SOURCE_DIR}/semantic_artifacts/include
    ${PROJECT_SOURCE_DIR}/realizations
    ${PROJECT_SOURCE_DIR}/tests
  )
  target_compile_options(test_snake PRIVATE -Wall -Wextra -Wpedantic -Werror)

  # Conformance runs play whole games in simulated time and take far longer than the other tests
  add_executable(test_orbital_conformance
    tests/test_orbital_conformance_runs.cpp
    ${ORBITAL_LOOPBACK_SOURCES}
  )

  target_link_libraries(test_orbital_conformance PRIVATE gtest_main funkypipes)
  target_include_directories(test_orbital_conformance PRIVATE
    ${PROJECT_SOURCE_DIR}/include
    ${PROJECT_SOURCE_DIR}/semantic_artifacts/include
    ${PROJECT_SOURCE_DIR}/realizations
  )
  target_compile_options(test_orbital_conformance PRIVATE -Wall -Wextra -Wpedantic -Werror)

  include(GoogleTest)
  gtest_discover_tests(test_snake)
  gtest_discover_tests(test_orbital_conformance)
endif()

# Every build, also of a single executable, checks that no domain artifact depends on a platform artifact
add_custom_target(check_domain_includes ALL
  COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -P ${PROJECT_SOURCE_DIR}/cmake/check_domain_includes.cmake
  VERBATIM
)
add_dependencies(snake_actors check_domain_includes)
add_dependencies(orbital_domain_runner check_domain_includes)
add_dependencies(orbital_loopback_runner check_domain_includes)
add_dependencies(orbital_snake check_domain_includes)
if(SNAKE_BUILD_TESTS)
  add_dependencies(test_snake check_domain_includes)
  add_dependencies(test_orbital_conformance check_domain_includes)
endif()

# Install target (optional)
install(DIRECTORY include/ semantic_artifacts/include/ DESTINATION include)
