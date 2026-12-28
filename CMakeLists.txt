# Root CMakeLists.txt for laptops, Leiden ALICE, and TU Delft DelftBlue
# Trap #9 defense: CMake 4 compatibility with older third-party dependencies
cmake_minimum_required(VERSION 3.16)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "CMake 4 third-party compatibility")

project(hyq VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(HYQ_ENABLE_SANITIZERS "Enable ASan and UBSan" OFF)
add_compile_options(-Wall -Wextra -Werror -pedantic)
if(HYQ_ENABLE_SANITIZERS)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

add_library(hyq_core
    core/src/hyq_run.c
    core/src/ref_sim.c
    core/src/wrappers.c
)
target_include_directories(hyq_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(hyq_core PUBLIC m)

add_library(hyq_core_shared SHARED
    core/src/hyq_run.c
    core/src/ref_sim.c
    core/src/wrappers.c
)
set_target_properties(hyq_core_shared PROPERTIES OUTPUT_NAME "hyq_core")
target_include_directories(hyq_core_shared PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(hyq_core_shared PUBLIC m)

foreach(_hyq_sub compile sim opt alg cal)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_hyq_sub}/CMakeLists.txt")
        add_subdirectory(${_hyq_sub})
    endif()
endforeach()

add_library(hyq_shared SHARED
    core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c
    opt/src/hyq_opt.c opt/src/cmaes_cobyla.c opt/src/grad_opt.c opt/src/dfree_opt.c
    compile/src/hyq_compile.c
    sim/src/hyq_sim.cpp
    alg/src/vqls.c alg/src/vqe.c alg/src/skqd.c alg/src/rtqkls.c alg/src/hhl.c alg/src/qkernel.c alg/src/qaoa.c
    alg/src/shadows.c alg/src/primitives.c alg/src/ansatz.c alg/src/qkernel_ext.c
    alg/src/qse.c alg/src/vqd.c alg/src/qng_varqite.c alg/src/shadow_adapt.c
    alg/src/psr_grad.c alg/src/qnspsa_rotosolve.c alg/src/dqe.c alg/src/cut.c alg/src/forge.c
    cal/src/cal_math.c cal/src/cal_parse.c cal/src/cal_cache.c
)
set_target_properties(hyq_shared PROPERTIES OUTPUT_NAME "hyq" LINKER_LANGUAGE CXX)
target_include_directories(hyq_shared PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(hyq_shared PUBLIC m)
find_package(OpenMP COMPONENTS CXX)
if(OpenMP_CXX_FOUND)
    target_link_libraries(hyq_shared PUBLIC OpenMP::OpenMP_CXX)
endif()
if(DEFINED ENV{QISKIT_C_ROOT} AND EXISTS "$ENV{QISKIT_C_ROOT}/include/qiskit.h")
    target_compile_definitions(hyq_shared PRIVATE HYQ_HAVE_QISKIT_C=1)
    target_include_directories(hyq_shared PRIVATE "$ENV{QISKIT_C_ROOT}/include")
    target_link_directories(hyq_shared PUBLIC "$ENV{QISKIT_C_ROOT}/lib")
    target_link_libraries(hyq_shared PUBLIC qiskit)
endif()

enable_testing()
add_executable(test_core core/tests/test_core.c)
target_link_libraries(test_core PRIVATE hyq_core m)
add_test(NAME core_c99_suite COMMAND test_core)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(
        NAME core_ctypes_parity
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/core/tests/test_ctypes_parity.py $<TARGET_FILE:hyq_core_shared>
    )
    add_test(
        NAME boundary_firewall
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/_tools/check_boundaries.py
    )
    add_test(
        NAME icm_links_check
        COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/_tools/links.py
    )
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/py/tests/test_py_bindings.py")
        add_test(
            NAME py_bindings_kill_gate
            COMMAND ${CMAKE_COMMAND} -E env "PYTHONPATH=${CMAKE_CURRENT_SOURCE_DIR}/py" "HYQ_LIB=$<TARGET_FILE:hyq_shared>"
                    ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/py/tests/test_py_bindings.py
        )
    endif()
endif()

# Sibling qising library (r024a, QISING_ABI = 1): no link to any hyq target.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ising/CMakeLists.txt")
    add_subdirectory(ising)
endif()
