add_executable(hatsune_test_memory_arena main.cpp)
target_link_libraries(hatsune_test_memory_arena PRIVATE hatsune::core hatsune_backend)
target_include_directories(hatsune_test_memory_arena PRIVATE "${PROJECT_SOURCE_DIR}/src")
add_test(NAME memory_arena COMMAND hatsune_test_memory_arena)
