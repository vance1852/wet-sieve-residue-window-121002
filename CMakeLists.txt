cmake_minimum_required(VERSION 3.16)
project(FixtureIntegrity LANGUAGES CXX)
enable_testing()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# AddressSanitizer / UndefinedBehaviorSanitizer build:
#   cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Sanitized
# The static sanitizer runtime is selected because the dynamic runtime's
# libc symbol interception is unavailable under the WSL2 seccomp sandbox;
# static ASAN keeps exception-based 待核 exits working there.
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_SANITIZED
    "-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -static-libsan"
    CACHE STRING "Sanitized build flags" FORCE)

set(AUDIT_LIB_SRC
    src/common.cpp
    src/fixtures.cpp
    src/solver1d.cpp
    src/solver2d.cpp
    src/audit_engine.cpp
    src/verify.cpp)

add_library(audit_core STATIC ${AUDIT_LIB_SRC})
target_include_directories(audit_core PUBLIC src)

add_executable(fixture_probe fixture_probe.cpp)
target_compile_features(fixture_probe PRIVATE cxx_std_17)

add_executable(batch_audit src/batch_audit.cpp)
target_link_libraries(batch_audit PRIVATE audit_core)

# Resource-limited run for one complete work order: two logical cores and a
# 384 MiB RSS ceiling. `timeout` enforces the 35 s wall-clock budget.
find_program(TIMEOUT_BIN timeout)
find_program(PRLIMIT_BIN prlimit)
add_test(NAME specimen_1 COMMAND fixture_probe "${CMAKE_CURRENT_SOURCE_DIR}/screen/rear_tail.csv")
add_test(NAME specimen_2 COMMAND fixture_probe "${CMAKE_CURRENT_SOURCE_DIR}/screen/entry_tail.csv")
add_test(NAME continuing_1 COMMAND fixture_probe "${CMAKE_CURRENT_SOURCE_DIR}/response_pair/early_return.csv")
add_test(NAME continuing_2 COMMAND fixture_probe "${CMAKE_CURRENT_SOURCE_DIR}/response_pair/late_return.csv")
add_test(NAME entrained_near COMMAND fixture_probe "${CMAKE_CURRENT_SOURCE_DIR}/lateral/entrained_near.csv")
add_test(NAME entrained_far COMMAND fixture_probe "${CMAKE_CURRENT_SOURCE_DIR}/lateral/entrained_far.csv")

add_test(NAME verification
         COMMAND batch_audit verify "${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME batch_report
         COMMAND batch_audit batch "${CMAKE_CURRENT_SOURCE_DIR}")

if(TIMEOUT_BIN)
    # Two logical cores (taskset), 35 s wall clock (timeout), 384 MiB peak RSS
    # (prlimit, in bytes). The solver is single-threaded by construction.
    # The address-space cap is incompatible with ASAN's shadow mapping, so
    # this resource test is only registered for non-sanitized builds.
    find_program(TASKSET_BIN taskset)
    if(NOT CMAKE_BUILD_TYPE STREQUAL "Sanitized")
        set(RL_PREFIX)
        if(TASKSET_BIN)
            list(APPEND RL_PREFIX ${TASKSET_BIN} -c 0-1)
        endif()
        list(APPEND RL_PREFIX ${TIMEOUT_BIN} -s KILL 35)
        if(PRLIMIT_BIN)
            list(APPEND RL_PREFIX ${PRLIMIT_BIN} --as=402653184)
        endif()
        add_test(NAME resource_limited_batch
                 COMMAND ${RL_PREFIX}
                         $<TARGET_FILE:batch_audit> batch "${CMAKE_CURRENT_SOURCE_DIR}")
        set_tests_properties(resource_limited_batch PROPERTIES
            RUN_SERIAL TRUE
            ENVIRONMENT "OMP_NUM_THREADS=2")
    endif()
endif()

add_test(NAME missing_entry_record
         COMMAND batch_audit batch "${CMAKE_CURRENT_SOURCE_DIR}/nonexistent_root")
set_tests_properties(missing_entry_record PROPERTIES WILL_FAIL TRUE)
