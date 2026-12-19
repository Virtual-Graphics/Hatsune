add_library(hatsune_examples_ppm INTERFACE)
target_include_directories(hatsune_examples_ppm INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
add_library(hatsune_examples::ppm ALIAS hatsune_examples_ppm)
