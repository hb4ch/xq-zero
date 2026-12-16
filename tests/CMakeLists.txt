function(xq_add_test name source)
  add_executable(${name} ${source})
  target_link_libraries(${name} PRIVATE xqcore)
  target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

xq_add_test(test_fen_notation test_fen_notation.cpp)
xq_add_test(test_movegen test_movegen.cpp)
xq_add_test(test_state test_state.cpp)

add_executable(test_referee test_referee.cpp)
target_link_libraries(test_referee PRIVATE xqcore)
target_include_directories(test_referee PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(test_referee PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME test_referee
         COMMAND test_referee ${CMAKE_CURRENT_SOURCE_DIR}/rules_vectors/pikafish_2023_11_22.txt)
