find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
add_test(NAME hello_slang COMMAND Python3::Interpreter -I "${CMAKE_CURRENT_SOURCE_DIR}/check.py" $<TARGET_FILE:hatsune_hello_slang>)
hatsune_gpu_tests(hello_slang)
set_property(TEST hello_slang APPEND PROPERTY LABELS example offline)
