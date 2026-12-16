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

add_executable(uci_fake fake_engines/uci_fake.cpp)
target_compile_options(uci_fake PRIVATE -Wall -Wextra -Wpedantic)

add_executable(test_pgn test_pgn.cpp)
target_link_libraries(test_pgn PRIVATE xqgame xqcore)
target_include_directories(test_pgn PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(test_pgn PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME test_pgn COMMAND test_pgn)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME arena_scripted
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/arena_tests.py
                   --build ${CMAKE_BINARY_DIR})
  set_tests_properties(arena_scripted PROPERTIES TIMEOUT 180)

  set(XQ_PIKAFISH_ENGINE
      "${CMAKE_SOURCE_DIR}/third_party/pikafish/Pikafish-Linux-x86-64-universal"
      CACHE FILEPATH "Pikafish engine used by the arena smoke test")
  add_test(NAME arena_pikafish_smoke
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/oracle/arena_pikafish_smoke.py
                   --build ${CMAKE_BINARY_DIR} --engine ${XQ_PIKAFISH_ENGINE})
  set_tests_properties(arena_pikafish_smoke PROPERTIES
                       SKIP_RETURN_CODE 77 TIMEOUT 240)
endif()
