# Sibling qising library (QISING_ABI = 1): standalone or via the root
# CMakeLists.txt (add_subdirectory). No dependency on any hyq target.
cmake_minimum_required(VERSION 3.16)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(qising VERSION 1.0.0 LANGUAGES C CXX)
    set(CMAKE_C_STANDARD 99)
    set(CMAKE_C_STANDARD_REQUIRED ON)
    set(CMAKE_C_EXTENSIONS OFF)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    option(QISING_ENABLE_SANITIZERS "Enable ASan and UBSan" OFF)
    if(QISING_ENABLE_SANITIZERS)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
        add_link_options(-fsanitize=address,undefined)
    endif()
    enable_testing()
endif()

set(QISING_PUBLIC_INCLUDE ${CMAKE_CURRENT_SOURCE_DIR}/../include)

add_library(qising SHARED
    src/bqm_hubo.cpp
    src/presolve_qpbo.cpp
    src/samplers_cpu.cpp
    src/krylov_ref.cpp
    src/linsolver.cpp
    src/discrete_ls.cpp
    src/lns.cpp
    src/minorminer_embed.cpp
    src/gpu_stub.c
)
target_include_directories(qising
    PUBLIC  ${QISING_PUBLIC_INCLUDE}
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
set_target_properties(qising PROPERTIES
    C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF
    CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF
    C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    POSITION_INDEPENDENT_CODE ON)
target_compile_options(qising PRIVATE -Wall -Wextra -Werror -pedantic)
# Export the qising_* C ABI only (libstdc++ instantiations keep default visibility).
if(APPLE)
    target_link_options(qising PRIVATE "LINKER:-exported_symbol,_qising_*")
elseif(UNIX)
    target_link_options(qising PRIVATE "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/src/qising.map")
    set_property(TARGET qising APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/qising.map)
endif()
find_package(OpenMP COMPONENTS CXX)
if(OpenMP_CXX_FOUND)
    target_link_libraries(qising PRIVATE OpenMP::OpenMP_CXX)
endif()
target_link_libraries(qising PRIVATE m)

add_executable(test_ising_core tests/test_ising_core.c)
set_target_properties(test_ising_core PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_compile_options(test_ising_core PRIVATE -Wall -Wextra -Werror -pedantic)
target_link_libraries(test_ising_core PRIVATE qising m)

add_executable(test_ising_solvers tests/test_ising_solvers.c)
set_target_properties(test_ising_solvers PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_compile_options(test_ising_solvers PRIVATE -Wall -Wextra -Werror -pedantic)
target_link_libraries(test_ising_solvers PRIVATE qising m)

find_package(Threads REQUIRED)
add_executable(test_ising_embed tests/test_ising_embed.c)
set_target_properties(test_ising_embed PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_compile_options(test_ising_embed PRIVATE -Wall -Wextra -Werror -pedantic)
target_link_libraries(test_ising_embed PRIVATE qising Threads::Threads m)

if(COMMAND add_test)
    add_test(NAME qising_core COMMAND test_ising_core)
    add_test(NAME qising_solvers COMMAND test_ising_solvers)
    add_test(NAME qising_embed COMMAND test_ising_embed)
endif()
