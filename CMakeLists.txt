cmake_minimum_required(VERSION 3.20)
project(xqalpha LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(xqcore STATIC
  src/core/notation.cpp
  src/core/position.cpp
  src/core/referee.cpp
)
target_include_directories(xqcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(xqcore PRIVATE -Wall -Wextra -Wpedantic)

add_executable(xq-perft src/tools/perft_main.cpp)
target_link_libraries(xq-perft PRIVATE xqcore)
target_compile_options(xq-perft PRIVATE -Wall -Wextra -Wpedantic)

add_executable(xq-moves src/tools/moves_main.cpp)
target_link_libraries(xq-moves PRIVATE xqcore)
target_compile_options(xq-moves PRIVATE -Wall -Wextra -Wpedantic)

add_executable(xq-apply src/tools/apply_main.cpp)
target_link_libraries(xq-apply PRIVATE xqcore)
target_compile_options(xq-apply PRIVATE -Wall -Wextra -Wpedantic)

add_executable(xq-referee src/tools/referee_main.cpp)
target_link_libraries(xq-referee PRIVATE xqcore)
target_compile_options(xq-referee PRIVATE -Wall -Wextra -Wpedantic)

enable_testing()
add_subdirectory(tests)
