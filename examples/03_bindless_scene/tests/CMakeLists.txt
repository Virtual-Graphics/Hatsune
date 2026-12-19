find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
add_test(NAME bindless_scene COMMAND Python3::Interpreter -I "${CMAKE_CURRENT_SOURCE_DIR}/check.py" $<TARGET_FILE:hatsune_bindless_scene>)
hatsune_gpu_tests(bindless_scene)
set_property(TEST bindless_scene APPEND PROPERTY LABELS example offline)
