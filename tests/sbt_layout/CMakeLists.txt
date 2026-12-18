add_executable(hatsune_test_sbt_layout main.cpp)
target_link_libraries(hatsune_test_sbt_layout PRIVATE hatsune::core)
target_include_directories(hatsune_test_sbt_layout PRIVATE "${PROJECT_SOURCE_DIR}/src")
add_test(NAME sbt_layout COMMAND hatsune_test_sbt_layout)
