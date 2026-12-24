# PC-s (Linux/Windows/macOS) fordítás: unit tesztek, ISOBUS-szimulátor, object pool ellenőrzés.
# Az ESP32 firmware-t NEM ez fordítja, hanem a PlatformIO (platformio.ini).
#
#   cmake -S host -B build-host -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-host -j
#   ctest --test-dir build-host --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(seeder_host CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  add_compile_options(/utf-8 /MP3)
  # egyetlen .exe, amely frissen telepített Windowson is elindul
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)

option(SEEDER_WITH_ISOBUS "AgIsoStack++ alapú ISOBUS réteg és szimulátor fordítása" ON)
set(AGISOSTACK_DIR "" CACHE PATH "Helyi AgIsoStack-plus-plus forrás (üres = letöltés)")

file(GLOB CORE_SRC ${ROOT}/src/core/*.cpp)
add_library(seeder_core STATIC ${CORE_SRC})
target_include_directories(seeder_core PUBLIC ${ROOT}/include)
if(MSVC)
  target_compile_options(seeder_core PRIVATE /W4)
else()
  target_compile_options(seeder_core PRIVATE -Wall -Wextra -Wpedantic -Werror=return-type)
endif()

enable_testing()
add_executable(test_core ${ROOT}/tests/host/test_core.cpp)
target_link_libraries(test_core seeder_core)
add_test(NAME core COMMAND test_core)

if(SEEDER_WITH_ISOBUS)
  include(FetchContent)
  if(AGISOSTACK_DIR)
    FetchContent_Declare(isobus SOURCE_DIR ${AGISOSTACK_DIR})
  else()
    # ugyanaz a rögzített verzió, mint a platformio.ini-ben
    FetchContent_Declare(isobus
      GIT_REPOSITORY https://github.com/Open-Agriculture/AgIsoStack-plus-plus.git
      GIT_TAG 3e37ba629b53b565fa80c63feaed027a9156d3b9)
  endif()
  set(CAN_DRIVER "VirtualCAN" CACHE STRING "" FORCE)
  set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  # AgIsoStack++ javítás (ugyanaz, mint a tools/agisostack_patch.py a PlatformIO-buildben): a
  # LockFreeQueue::push több író szálra biztonságos (std::mutex a push köré). Idempotens; ha a minta nem
  # található (más AgIsoStack verzió), a konfigurálás hibával leáll. Verzióváltáskor felül kell vizsgálni.
  if(POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)   # FetchContent_Populate(name): a forrást a hozzáadás előtt javítjuk
  endif()
  FetchContent_GetProperties(isobus)
  if(NOT isobus_POPULATED)
    FetchContent_Populate(isobus)
  endif()
  set(_lfq_file "${isobus_SOURCE_DIR}/utility/include/isobus/utility/thread_synchronization.hpp")
  file(READ "${_lfq_file}" _lfq)
  set(_lfq_marker "SEEDER_PATCH_LFQ_MULTI_WRITER")
  set(_lfq_push_old "\tbool push(const T &item)\n\t{\n\t\tconst auto currentWriteIndex = writeIndex.load(std::memory_order_relaxed);\n")
  set(_lfq_push_new "\tbool push(const T &item)\n\t{\n\t\t// ${_lfq_marker}: több író szál (CAN frissítő, VT kliens, send_can_message hívók)\n\t\tconst std::lock_guard<std::mutex> pushLock(pushMutex);\n\t\tconst auto currentWriteIndex = writeIndex.load(std::memory_order_relaxed);\n")
  set(_lfq_member_old "\tconst std::size_t capacity; ///< The capacity of the circular buffer.\n")
  set(_lfq_member_new "${_lfq_member_old}\tstd::mutex pushMutex; ///< ${_lfq_marker}: a push zárja (több író szál)\n")
  string(FIND "${_lfq}" "${_lfq_marker}" _lfq_has_marker)
  if(_lfq_has_marker EQUAL -1)
    string(FIND "${_lfq}" "${_lfq_push_old}" _lfq_p)
    string(FIND "${_lfq}" "${_lfq_member_old}" _lfq_m)
    if(_lfq_p EQUAL -1 OR _lfq_m EQUAL -1)
      message(FATAL_ERROR "AgIsoStack++ LockFreeQueue javítás: a minta nem található (más verzió?) – felül kell vizsgálni")
    endif()
    string(REPLACE "${_lfq_push_old}" "${_lfq_push_new}" _lfq "${_lfq}")
    string(REPLACE "${_lfq_member_old}" "${_lfq_member_new}" _lfq "${_lfq}")
    file(WRITE "${_lfq_file}" "${_lfq}")
    message(STATUS "AgIsoStack++ LockFreeQueue javítás: alkalmazva")
  else()
    string(FIND "${_lfq}" "${_lfq_push_new}" _lfq_p)
    string(FIND "${_lfq}" "${_lfq_member_new}" _lfq_m)
    if(_lfq_p EQUAL -1 OR _lfq_m EQUAL -1)
      message(FATAL_ERROR "AgIsoStack++ LockFreeQueue javítás: a jelölő megvan, de a javítás hiányos")
    endif()
    message(STATUS "AgIsoStack++ LockFreeQueue javítás: már megvolt")
  endif()
  add_subdirectory(${isobus_SOURCE_DIR} ${isobus_BINARY_DIR})

  file(GLOB APP_SRC ${ROOT}/src/app/*.cpp)
  add_library(seeder_app STATIC ${APP_SRC})
  target_include_directories(seeder_app PUBLIC ${ROOT}/include ${ROOT}/src/app ${ROOT}/generated ${ROOT}/protocol)
  target_link_libraries(seeder_app PUBLIC seeder_core isobus::Isobus isobus::HardwareIntegration isobus::Utility)

  add_executable(test_app ${ROOT}/tests/host/test_app.cpp)
  target_link_libraries(test_app seeder_app isobus::Isobus isobus::HardwareIntegration)

  # A CAN küldősor (LockFreeQueue) több író szálról: minden elem pontosan egyszer (a javítás ellenőrzése)
  find_package(Threads REQUIRED)
  add_executable(test_queue ${ROOT}/tests/host/test_queue.cpp)
  target_link_libraries(test_queue isobus::Utility Threads::Threads)
  add_test(NAME lockfree_queue_multi_writer COMMAND test_queue)
  target_compile_definitions(test_app PRIVATE SEEDER_POOL_FILE="${ROOT}/generated/object_pool.iop"
                                            SEEDER_POOL_FILE_EN="${ROOT}/generated/object_pool_en.iop")
  add_test(NAME app COMMAND test_app)

  # Object pool ellenőrzése az AgIsoStack++ saját VT-szerver parserével
  add_executable(iop_check ${ROOT}/tests/host/iop_check.cpp)
  target_link_libraries(iop_check isobus::Isobus isobus::HardwareIntegration isobus::Utility)
  add_test(NAME object_pool COMMAND iop_check ${ROOT}/generated/object_pool.iop)
  add_test(NAME object_pool_en COMMAND iop_check ${ROOT}/generated/object_pool_en.iop)

  # Teljes ISOBUS-szimuláció virtuális CAN-en: saját ECU + TC szerver + VT szerver-teszt
  add_executable(isobus_sim ${ROOT}/tests/host/isobus_sim.cpp)
  target_link_libraries(isobus_sim seeder_app)
  set(_pools ${ROOT}/generated/object_pool.iop ${ROOT}/generated/object_pool_en.iop)
  # magyar terminál (a végén nyelvváltás németre → angol pool), angol, és nyelvet nem küldő terminál
  add_test(NAME isobus_sim_basic_400 COMMAND isobus_sim ${_pools} 400 120 80 hu)
  add_test(NAME isobus_sim_480 COMMAND isobus_sim ${_pools} 480 80 80 en)
  # Müller / Dammann HD12, Touch1200: négyzetes (80×80) virtuális softkey-k; és egy széles-alacsony változat
  add_test(NAME isobus_sim_hd12_square COMMAND isobus_sim ${_pools} 480 80 80 -)
  add_test(NAME isobus_sim_wide_keys COMMAND isobus_sim ${_pools} 600 100 64 hu)
endif()

# Webes felület demószerver (opcionális, a cpp-httplib fejlécet letölti)
option(SEEDER_WEB_DEMO "Webes demószerver fordítása" OFF)
set(HTTPLIB_DIR "" CACHE PATH "Helyi cpp-httplib könyvtár (üres = letöltés)")
if(SEEDER_WITH_ISOBUS AND SEEDER_WEB_DEMO)
  if(HTTPLIB_DIR)
    set(httplib_SOURCE_DIR ${HTTPLIB_DIR})
  else()
    FetchContent_Declare(httplib GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git GIT_TAG v0.18.3)
    FetchContent_Populate(httplib)
  endif()
  add_executable(web_demo ${ROOT}/tests/host/web_demo.cpp)
  target_include_directories(web_demo PRIVATE ${httplib_SOURCE_DIR})
  target_compile_definitions(web_demo PRIVATE WEB_DIR="${ROOT}/web" POOL_FILE="${ROOT}/generated/object_pool.iop"
                                              POOL_FILE_EN="${ROOT}/generated/object_pool_en.iop")
  target_link_libraries(web_demo seeder_app isobus::Isobus isobus::HardwareIntegration)
endif()

# Virtuális munkagép valódi terminálhoz, TCP-n (Proemion CANlink protokoll), hardver nélkül – tests/host/virtual_implement.cpp
option(SEEDER_VIRTUAL_IMPLEMENT "Virtuális munkagép fordítása" OFF)
if(SEEDER_WITH_ISOBUS AND SEEDER_VIRTUAL_IMPLEMENT)
  # A rögzített AgIsoStack++ még nem tartalmazza a CANlink meghajtót: csak ezt a két fájlt vesszük egy későbbi
  # verzióból, így a stack ugyanaz marad, mint a firmware-ben. Verzióváltáskor ez a letöltés elhagyható.
  set(_canlink_url https://raw.githubusercontent.com/Open-Agriculture/AgIsoStack-plus-plus/7518c62923f8c50c0eab045ce35b8e454d04ac15/hardware_integration)
  set(_canlink_dir ${CMAKE_CURRENT_BINARY_DIR}/canlink)
  file(DOWNLOAD ${_canlink_url}/include/isobus/hardware_integration/proemion_canlink_interface.hpp
       ${_canlink_dir}/isobus/hardware_integration/proemion_canlink_interface.hpp
       EXPECTED_HASH SHA256=6680cbbbad4426f29835227ce1fcf8c657dc9bc339ced8421c7ae9ffe828b830)
  file(DOWNLOAD ${_canlink_url}/src/proemion_canlink_interface.cpp ${_canlink_dir}/proemion_canlink_interface.cpp
       EXPECTED_HASH SHA256=6aeb469d5cf24231eb73465a8aa98845c2a3b618262e214ce362c2cff81f6348)

  set(_embedded_pools)
  foreach(_pool "object_pool:POOL_HU" "object_pool_en:POOL_EN")
    string(REPLACE ":" ";" _pool ${_pool})
    list(GET _pool 0 _pool_file)
    list(GET _pool 1 _pool_name)
    set(_pool_cpp ${CMAKE_CURRENT_BINARY_DIR}/${_pool_name}.cpp)
    add_custom_command(OUTPUT ${_pool_cpp}
      COMMAND ${CMAKE_COMMAND} -DIN=${ROOT}/generated/${_pool_file}.iop -DOUT=${_pool_cpp} -DNAME=${_pool_name}
              -P ${CMAKE_CURRENT_SOURCE_DIR}/pool_to_cpp.cmake
      DEPENDS ${ROOT}/generated/${_pool_file}.iop pool_to_cpp.cmake)
    list(APPEND _embedded_pools ${_pool_cpp})
  endforeach()

  add_executable(virtual_seeder ${ROOT}/tests/host/virtual_implement.cpp ${_canlink_dir}/proemion_canlink_interface.cpp
                                ${_embedded_pools})
  target_include_directories(virtual_seeder PRIVATE ${_canlink_dir})
  target_link_libraries(virtual_seeder seeder_app Threads::Threads)
  if(WIN32)
    target_link_libraries(virtual_seeder ws2_32)
  endif()

  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  add_test(NAME virtual_implement COMMAND ${Python3_EXECUTABLE} ${ROOT}/tests/host/virtual_implement_test.py $<TARGET_FILE:virtual_seeder>)
  set_tests_properties(virtual_implement PROPERTIES TIMEOUT 60)
endif()
