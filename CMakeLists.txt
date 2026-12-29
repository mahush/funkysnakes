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

# Emscripten disables C++ exceptions by default; everything linked together has to enable them in the same way
if(EMSCRIPTEN)
  add_compile_options(-fwasm-exceptions)
  add_link_options(-fwasm-exceptions)
endif()

include(FetchContent)

# What only the native programs need: the actor framework of the classic snake, with standalone Asio, and the
# terminal UI. A WebAssembly build is for the browser's phone.
if(NOT EMSCRIPTEN)
  # Fetch funkyactors via FetchContent
  message(STATUS "Downloading funkyactors via FetchContent")
  FetchContent_Declare(
    funkyactors
    GIT_REPOSITORY https://github.com/mahush/funkyactors.git
    GIT_TAG main
  )
  FetchContent_MakeAvailable(funkyactors)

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
endif()

# Fetch funkypipes via FetchContent
message(STATUS "Downloading funkypipes via FetchContent")
FetchContent_Declare(
  funkypipes
  GIT_REPOSITORY https://github.com/mahush/funkypipes.git
  GIT_TAG main
)
FetchContent_MakeAvailable(funkypipes)

# Fetch nlohmann/json via FetchContent: JSON messages of the WebSocket realization
message(STATUS "Downloading nlohmann/json via FetchContent")
set(JSON_SystemInclude ON CACHE BOOL "" FORCE)
FetchContent_Declare(
  nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
)
FetchContent_MakeAvailable(nlohmann_json)

# Create an interface library for funkypipes
add_library(funkypipes INTERFACE)
target_include_directories(funkypipes INTERFACE ${funkypipes_SOURCE_DIR}/include)

# What every target of this project compiles with
add_library(snake_compile_options INTERFACE)
target_compile_options(snake_compile_options INTERFACE
  -Wall -Wextra -Wpedantic -Werror
  $<$<CONFIG:Debug>:-g -O0>
  $<$<CONFIG:Release>:-O3>
)

# Include directories of the project's headers
add_library(snake_headers INTERFACE)
target_include_directories(snake_headers INTERFACE
  ${PROJECT_SOURCE_DIR}/include
  ${PROJECT_SOURCE_DIR}/semantic_artifacts/include
)
target_link_libraries(snake_headers INTERFACE funkypipes)

# Every source file belongs to one library, so a target lists the libraries it uses instead of their files

# Domain artifacts and rules both games share
add_library(domain_common STATIC
  semantic_artifacts/src/domain/common/game_logic.cpp
  semantic_artifacts/src/domain/common/snake_authority.cpp
  semantic_artifacts/src/domain/common/snake_predicates.cpp
)
target_link_libraries(domain_common PUBLIC snake_headers PRIVATE snake_compile_options)

# Domain artifacts of the classic snake
add_library(domain_classic STATIC
  semantic_artifacts/src/domain/classic/classic_arena_authority.cpp
  semantic_artifacts/src/domain/classic/classic_game_domain_application.cpp
  semantic_artifacts/src/domain/classic/classic_game_lifecycle_authority.cpp
  semantic_artifacts/src/domain/classic/scoring_policy.cpp
  semantic_artifacts/src/domain/classic/steering_authority.cpp
)
target_link_libraries(domain_classic PUBLIC domain_common PRIVATE snake_compile_options)

# Domain artifacts of Orbital Orders
add_library(domain_orbital STATIC
  semantic_artifacts/src/domain/orbital/arena_authority.cpp
  semantic_artifacts/src/domain/orbital/food_identity_authority.cpp
  semantic_artifacts/src/domain/orbital/handover_authority.cpp
  semantic_artifacts/src/domain/orbital/orbital_game_domain_application.cpp
  semantic_artifacts/src/domain/orbital/order_selection_authority.cpp
  semantic_artifacts/src/domain/orbital/round_authority.cpp
  semantic_artifacts/src/domain/orbital/routing_policy.cpp
  semantic_artifacts/src/domain/orbital/scoring_policy.cpp
)
target_link_libraries(domain_orbital PUBLIC domain_common PRIVATE snake_compile_options)

# Platform artifacts of Orbital Orders
add_library(platform_orbital STATIC
  semantic_artifacts/src/platform/orbital/link_delivery_guarantee.cpp
  semantic_artifacts/src/platform/orbital/phone_fact_reception_authority.cpp
  semantic_artifacts/src/platform/orbital/seat_authority.cpp
  semantic_artifacts/src/platform/orbital/timing_assumption.cpp
  semantic_artifacts/src/platform/orbital/transmission_participation_policy.cpp
)
target_link_libraries(platform_orbital PUBLIC domain_orbital PRIVATE snake_compile_options)

# Host and phone of a distributed Orbital realization, shared by the realizations
add_library(orbital_placements STATIC
  realizations/orbital_placements/host_composition.cpp
  realizations/orbital_placements/phone_composition.cpp
)
target_include_directories(orbital_placements PUBLIC ${PROJECT_SOURCE_DIR}/realizations)
target_link_libraries(orbital_placements PUBLIC platform_orbital PRIVATE snake_compile_options)

# What states, observes and compares Orbital runs, shared by the realizations
add_library(orbital_conformance STATIC
  realizations/orbital_conformance/comparison.cpp
  realizations/orbital_conformance/domain_execution_simulation.cpp
  realizations/orbital_conformance/observations.cpp
  realizations/orbital_conformance/run_inputs.cpp
  realizations/orbital_conformance/uniform_int.cpp
)
target_link_libraries(orbital_conformance PUBLIC orbital_placements PRIVATE snake_compile_options)

# The loopback realization and its simulated platform
add_library(orbital_loopback STATIC
  realizations/orbital_loopback/conformance_runs.cpp
  realizations/orbital_loopback/event_queue.cpp
  realizations/orbital_loopback/loopback_platform_simulation.cpp
  realizations/orbital_loopback/platform_application.cpp
)
target_link_libraries(orbital_loopback PUBLIC orbital_conformance PRIVATE snake_compile_options)

# JSON codecs of the WebSocket realization, of its links and of the host's clock probe; a library of its own, so that
# their tests need no WebSocket library
add_library(orbital_link_codec STATIC
  realizations/orbital_websocket/clock_probe.cpp
  realizations/orbital_websocket/link_message_codec.cpp
)
target_link_libraries(orbital_link_codec
  PUBLIC orbital_placements
  PRIVATE nlohmann_json::nlohmann_json snake_compile_options
)

# Phone composition that speaks JSON text, for phones not written in C++
add_library(orbital_json_phone STATIC realizations/orbital_websocket/json_phone.cpp)
target_link_libraries(orbital_json_phone PUBLIC orbital_link_codec PRIVATE snake_compile_options)

# The same phone as a WebAssembly module for the browser, when configured with emcmake
if(EMSCRIPTEN)
  add_executable(orbital_phone realizations/orbital_websocket/json_phone_bindings.cpp)
  target_link_libraries(orbital_phone PRIVATE orbital_json_phone nlohmann_json::nlohmann_json snake_compile_options)
  target_link_options(orbital_phone PRIVATE
    -lembind
    -sMODULARIZE -sEXPORT_ES6 -sEXPORT_NAME=createOrbitalPhone
    -sENVIRONMENT=web,node
  )
  set_target_properties(orbital_phone PROPERTIES SUFFIX .mjs)
endif()

if(NOT EMSCRIPTEN)
  # Real clock and step timer of the WebSocket realization and the diagnosis of its runs; a library of its own, so that
  # its tests need no WebSocket library
  add_library(orbital_real_time STATIC
    realizations/orbital_websocket/game_clock.cpp
    realizations/orbital_websocket/run_diagnosis.cpp
    realizations/orbital_websocket/step_timer.cpp
  )
  target_include_directories(orbital_real_time PUBLIC ${PROJECT_SOURCE_DIR}/realizations)
  target_link_libraries(orbital_real_time PUBLIC platform_orbital asio PRIVATE snake_compile_options)
endif()

# Optional: the WebSocket realization, which needs three more libraries, and its test in real time
option(SNAKE_BUILD_WEBSOCKET "Build the WebSocket realization of Orbital Orders with its tests" OFF)
if(SNAKE_BUILD_WEBSOCKET)
  # Only the headers of Crow are used, as its own CMake project looks for an installed Asio. The empty SOURCE_SUBDIR
  # keeps CMake from adding that project.
  FetchContent_Declare(
    crow
    GIT_REPOSITORY https://github.com/CrowCpp/Crow.git
    GIT_TAG v1.3.5
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR headers-only
  )
  FetchContent_MakeAvailable(crow)
  add_library(crow_headers INTERFACE)
  target_include_directories(crow_headers SYSTEM INTERFACE ${crow_SOURCE_DIR}/include)
  target_link_libraries(crow_headers INTERFACE asio)

  # QR code of the page's address. The library's C++ sources come without a CMake project.
  FetchContent_Declare(
    qrcodegen
    GIT_REPOSITORY https://github.com/nayuki/QR-Code-generator.git
    GIT_TAG v1.8.0
    GIT_SHALLOW TRUE
  )
  FetchContent_MakeAvailable(qrcodegen)
  add_library(qrcodegen STATIC ${qrcodegen_SOURCE_DIR}/cpp/qrcodegen.cpp)
  target_include_directories(qrcodegen SYSTEM PUBLIC ${qrcodegen_SOURCE_DIR}/cpp)

  # Host of the WebSocket realization
  add_library(orbital_websocket_host STATIC
    realizations/orbital_websocket/link_server.cpp
    realizations/orbital_websocket/websocket_host.cpp
  )
  target_link_libraries(orbital_websocket_host
    PUBLIC orbital_link_codec orbital_real_time
    PRIVATE crow_headers snake_compile_options
  )
endif()

# The native programs
if(NOT EMSCRIPTEN)
  # Actors of the classic snake
  add_library(classic_actors STATIC
    src/game_engine_actor.cpp
    src/game_manager_actor.cpp
    src/input_actor.cpp
    src/logger.cpp
    src/renderer_actor.cpp
    src/stdin_reader.cpp
    src/utility.cpp
  )
  target_link_libraries(classic_actors PUBLIC domain_classic funkyactors PRIVATE snake_compile_options)

  # Controls and frame of the Orbital Orders terminal game, free of the terminal library
  add_library(orbital_terminal STATIC
    src/orbital_controls.cpp
    src/orbital_frame.cpp
    src/orbital_handover_flashes.cpp
  )
  target_link_libraries(orbital_terminal PUBLIC domain_orbital PRIVATE snake_compile_options)

  # View of the Orbital Orders terminal game, drawn with the terminal library; shared by every program that shows a game
  add_library(orbital_terminal_view STATIC
    src/nul_dropping_cout.cpp
    src/orbital_view.cpp
  )
  target_link_libraries(orbital_terminal_view
    PUBLIC orbital_terminal ftxui::component ftxui::dom ftxui::screen
    PRIVATE snake_compile_options
  )

  # Main executable
  add_executable(snake_actors src/main.cpp)
  target_link_libraries(snake_actors PRIVATE classic_actors snake_compile_options)

  # Orbital Orders domain runner: prints traces of the Domain Application, no platform needed
  add_executable(orbital_domain_runner src/orbital_domain_runner.cpp)
  target_link_libraries(orbital_domain_runner PRIVATE domain_orbital snake_compile_options)

  # Orbital Orders loopback runner: one game over the loopback realization in simulated time, compared with the Domain
  # Application
  add_executable(orbital_loopback_runner src/orbital_loopback_runner.cpp)
  target_link_libraries(orbital_loopback_runner PRIVATE orbital_loopback snake_compile_options)

  # Orbital Orders in the terminal: thin shell around the Orbital Game Domain Application
  add_executable(orbital_snake src/orbital_snake.cpp)
  target_link_libraries(orbital_snake PRIVATE orbital_terminal_view snake_compile_options)

  # Orbital Orders host for phones over the LAN
  if(SNAKE_BUILD_WEBSOCKET)
    add_executable(orbital_host src/orbital_host.cpp)
    target_link_libraries(orbital_host PRIVATE orbital_websocket_host orbital_terminal_view qrcodegen snake_compile_options)
  endif()
endif()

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
endif()

if(SNAKE_BUILD_TESTS AND EMSCRIPTEN)
  # The phone's tests as WebAssembly, run in Node like the browser's phone: the same tests as in test_snake, and the
  # module's JavaScript bindings
  add_executable(test_orbital_json_phone tests/test_orbital_json_phone.cpp)
  target_link_libraries(test_orbital_json_phone PRIVATE orbital_json_phone gtest_main snake_compile_options)
  # A CommonJS script whatever package.json lies above the build directory
  set_target_properties(test_orbital_json_phone PROPERTIES SUFFIX .cjs)
  add_test(NAME OrbitalJsonPhoneWasm COMMAND test_orbital_json_phone)
  add_test(NAME OrbitalPhoneBindings COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} --test
    ${PROJECT_SOURCE_DIR}/tests/orbital_phone_bindings.test.mjs)
  set_tests_properties(OrbitalPhoneBindings PROPERTIES
    ENVIRONMENT ORBITAL_PHONE_MODULE=$<TARGET_FILE:orbital_phone>)
elseif(SNAKE_BUILD_TESTS)
  add_executable(test_snake
    tests/test_actors.cpp
    tests/test_classic_arena_authority.cpp
    tests/test_classic_game_domain_application.cpp
    tests/test_classic_game_lifecycle_authority.cpp
    tests/test_container_utils.cpp
    tests/test_difficulty_policy.cpp
    tests/test_generic_lens.cpp
    tests/test_orbital_admission_policy.cpp
    tests/test_orbital_arena_authority.cpp
    tests/test_orbital_clock_probe.cpp
    tests/test_orbital_conformance_comparison.cpp
    tests/test_orbital_conformance_observations.cpp
    tests/test_orbital_conformance_uniform_int.cpp
    tests/test_orbital_controls.cpp
    tests/test_orbital_delivery_order.cpp
    tests/test_orbital_food_identity_authority.cpp
    tests/test_orbital_frame.cpp
    tests/test_orbital_handover_flashes.cpp
    tests/test_orbital_game_clock.cpp
    tests/test_orbital_game_domain_application.cpp
    tests/test_orbital_handover_authority.cpp
    tests/test_orbital_host_composition.cpp
    tests/test_orbital_json_phone.cpp
    tests/test_orbital_link_delivery_guarantee.cpp
    tests/test_orbital_link_message_codec.cpp
    tests/test_orbital_loopback.cpp
    tests/test_orbital_loopback_event_queue.cpp
    tests/test_orbital_order_selection_authority.cpp
    tests/test_orbital_pacing_policy.cpp
    tests/test_orbital_phone_composition.cpp
    tests/test_orbital_phone_fact_reception_authority.cpp
    tests/test_orbital_platform_application.cpp
    tests/test_orbital_round_authority.cpp
    tests/test_orbital_routing_policy.cpp
    tests/test_orbital_run_diagnosis.cpp
    tests/test_orbital_scoring_policy.cpp
    tests/test_orbital_seat_authority.cpp
    tests/test_orbital_step_timer.cpp
    tests/test_orbital_step_timer_placements.cpp
    tests/test_orbital_timing_assumption.cpp
    tests/test_orbital_transmission_participation_policy.cpp
    tests/test_orbital_transmission_schedule_policy.cpp
    tests/test_scoring_policy.cpp
    tests/test_snake_authority.cpp
    tests/test_steering_authority.cpp
  )
  target_include_directories(test_snake PRIVATE ${PROJECT_SOURCE_DIR}/tests)
  target_link_libraries(test_snake PRIVATE
    classic_actors orbital_json_phone orbital_link_codec orbital_loopback orbital_real_time orbital_terminal
    gtest_main gmock_main
    snake_compile_options
  )

  # Conformance runs play whole games in simulated time and take far longer than the other tests
  add_executable(test_orbital_conformance tests/test_orbital_conformance_runs.cpp)
  target_link_libraries(test_orbital_conformance PRIVATE orbital_loopback gtest_main snake_compile_options)

  include(GoogleTest)
  gtest_discover_tests(test_snake)
  # Labelled, so that ctest -L simulated_conformance runs them alone and in parallel
  gtest_discover_tests(test_orbital_conformance PROPERTIES LABELS simulated_conformance)

  # The ESA model's unittests as one test, skipped without the model's virtual environment, which is set up by hand
  set(ESA_MODEL_PYTHON ${PROJECT_SOURCE_DIR}/tools/esa_model/.venv/bin/python)
  add_test(NAME EsaModel
    COMMAND sh -c "test -x '${ESA_MODEL_PYTHON}' || exit 77; exec '${ESA_MODEL_PYTHON}' -m unittest discover tools/esa_model"
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
  set_tests_properties(EsaModel PROPERTIES LABELS esa_model SKIP_RETURN_CODE 77)

  if(SNAKE_BUILD_WEBSOCKET)
    # C++ test phone of the WebSocket realization; the phones of the product are browsers
    # Neither TLS nor compression is needed on one machine
    set(USE_TLS OFF CACHE BOOL "" FORCE)
    set(USE_ZLIB OFF CACHE BOOL "" FORCE)
    set(IXWEBSOCKET_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
      ixwebsocket
      GIT_REPOSITORY https://github.com/machinezone/IXWebSocket.git
      GIT_TAG v13.0.0
      GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(ixwebsocket)
    target_compile_options(ixwebsocket PRIVATE -w)

    add_library(orbital_test_phone STATIC
      realizations/orbital_websocket/link_client.cpp
      realizations/orbital_websocket/test_phone.cpp
    )
    target_link_libraries(orbital_test_phone
      PUBLIC orbital_link_codec orbital_real_time
      PRIVATE ixwebsocket snake_compile_options
    )

    # Scripted games over the WebSocket realization in real time
    add_library(orbital_real_time_run STATIC realizations/orbital_websocket/real_time_run.cpp)
    target_link_libraries(orbital_real_time_run
      PUBLIC orbital_conformance orbital_real_time
      PRIVATE orbital_test_phone orbital_websocket_host snake_compile_options
    )

    # Tests of the parts of the WebSocket realization, over sockets of this machine; they wait up to deadlines a
    # working part never comes near, so a busy machine slows them without failing them
    add_executable(test_orbital_websocket
      tests/test_orbital_link_client.cpp
      tests/test_orbital_test_phone.cpp
      tests/test_orbital_websocket_host.cpp
    )
    target_include_directories(test_orbital_websocket PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    target_link_libraries(test_orbital_websocket PRIVATE
      orbital_test_phone orbital_websocket_host ixwebsocket
      gtest_main
      snake_compile_options
    )
    gtest_discover_tests(test_orbital_websocket)

    # Conformance runs of the WebSocket realization in real time, over sockets of this machine
    add_executable(test_orbital_real_time tests/test_orbital_real_time_runs.cpp)
    target_link_libraries(test_orbital_real_time PRIVATE orbital_real_time_run gtest_main snake_compile_options)
    # One at a time and beside no other test, as a busy machine makes them late; labelled, so that
    # ctest -LE real_time_conformance leaves them out
    gtest_discover_tests(test_orbital_real_time PROPERTIES RUN_SERIAL TRUE LABELS real_time_conformance)
  endif()
endif()

# Every build, also of a single executable, checks which directories depend on which: every executable uses domain_common
add_custom_target(check_includes ALL
  COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -P ${PROJECT_SOURCE_DIR}/cmake/check_includes.cmake
  VERBATIM
)
add_dependencies(domain_common check_includes)

# Install target (optional)
install(DIRECTORY include/ semantic_artifacts/include/ DESTINATION include)
