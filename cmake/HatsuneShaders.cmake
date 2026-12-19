# Compile one Slang entry point and expose <hatsune_shaders/NAME.hpp> (layout)
# and <hatsune_shaders/NAME.spv.hpp> (embedded SPIR-V) to TARGET only.
function(hatsune_compile_shader target)
    cmake_parse_arguments(PARSE_ARGV 1 shader "" "NAME;SOURCE;ENTRY" "DEFINES;INCLUDE_DIRECTORIES")
    if(NOT TARGET "${target}" OR shader_UNPARSED_ARGUMENTS OR shader_KEYWORDS_MISSING_VALUES
       OR NOT DEFINED shader_NAME OR NOT shader_NAME MATCHES "^[A-Za-z_][A-Za-z_0-9]*$" OR NOT shader_ENTRY
       OR NOT shader_SOURCE MATCHES "\\.slang$")
        message(FATAL_ERROR "Expected hatsune_compile_shader(target NAME identifier SOURCE file.slang ENTRY entry [DEFINES ...] [INCLUDE_DIRECTORIES ...])")
    endif()

    # Lazy discovery: consuming hatsune::core does not require either tool.
    find_program(HATSUNE_SLANGC slangc HINTS "$ENV{VULKAN_SDK}/bin" REQUIRED)
    find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
    set(generator "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../tools/slang_codegen.py")
    set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated/${target}")
    set(dir "${generated}/hatsune_shaders")
    set(base "${dir}/${shader_NAME}")
    cmake_path(ABSOLUTE_PATH shader_SOURCE NORMALIZE OUTPUT_VARIABLE source)
    set(args -I "$<TARGET_PROPERTY:hatsune::core,INTERFACE_INCLUDE_DIRECTORIES>")
    foreach(path IN LISTS shader_INCLUDE_DIRECTORIES)
        cmake_path(ABSOLUTE_PATH path NORMALIZE)
        list(APPEND args -I "${path}")
    endforeach()
    foreach(define IN LISTS shader_DEFINES)
        list(APPEND args "-D${define}")
    endforeach()

    # The depfile's first target is the SPIR-V file. Keep the compiler and
    # generator separate so editing the generator does not recompile shaders.
    add_custom_command(OUTPUT "${base}.spv" "${base}.json"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${dir}"
        COMMAND "${HATSUNE_SLANGC}" "${source}" -entry "${shader_ENTRY}"
                -target spirv -profile spirv_1_6 -emit-spirv-directly
                -fvk-use-scalar-layout -matrix-layout-column-major
                -warnings-disable 39001 ${args} -depfile "${base}.d"
                -reflection-json "${base}.json" -o "${base}.spv"
        DEPENDS "${source}" "${HATSUNE_SLANGC}"
        DEPFILE "${base}.d"
        VERBATIM)
    add_custom_command(OUTPUT "${base}.hpp" "${base}.spv.hpp"
        COMMAND "${Python3_EXECUTABLE}" "${generator}" "${base}" "${shader_ENTRY}"
        DEPENDS "${generator}" "${base}.json" "${base}.spv"
        VERBATIM)
    target_sources("${target}" PRIVATE "${base}.hpp" "${base}.spv.hpp")
    target_include_directories("${target}" PRIVATE "${generated}")
endfunction()
