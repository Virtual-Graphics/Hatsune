# Compile one Slang entry point and expose <hatsune_shaders/NAME.hpp> (layout)
# and <hatsune_shaders/NAME.spv.hpp> (embedded SPIR-V) to TARGET only.
function(hatsune_compile_shader target)
    cmake_parse_arguments(PARSE_ARGV 1 shader "" "NAME;SOURCE;ENTRY" "DEFINES;INCLUDE_DIRECTORIES")
    if(shader_UNPARSED_ARGUMENTS OR shader_KEYWORDS_MISSING_VALUES OR NOT shader_ENTRY OR NOT DEFINED shader_NAME)
        message(FATAL_ERROR "Expected hatsune_compile_shader(target NAME identifier SOURCE file.slang ENTRY entry [DEFINES ...] [INCLUDE_DIRECTORIES ...])")
    endif()
    _hatsune_shader_outputs("${target}" ENTRY)
endfunction()

# Export explicitly named buffer records, independent of any shader entry point.
function(hatsune_generate_shader_types target)
    cmake_parse_arguments(PARSE_ARGV 1 shader "" "NAME;SOURCE" "TYPES;DEFINES;INCLUDE_DIRECTORIES")
    if(shader_UNPARSED_ARGUMENTS OR shader_KEYWORDS_MISSING_VALUES OR NOT shader_TYPES)
        message(FATAL_ERROR "Expected hatsune_generate_shader_types(target [NAME identifier] SOURCE file.slang TYPES Type... [DEFINES ...] [INCLUDE_DIRECTORIES ...])")
    endif()
    if(NOT DEFINED shader_NAME)
        cmake_path(GET shader_SOURCE STEM LAST_ONLY shader_NAME)
    endif()
    _hatsune_shader_outputs("${target}" TYPES)
endfunction()

# Both front ends use exactly the same compiler flags and include dependencies.
function(_hatsune_shader_outputs target mode)
    if(NOT TARGET "${target}" OR NOT shader_NAME MATCHES "^[A-Za-z_][A-Za-z_0-9]*$" OR NOT shader_SOURCE MATCHES "\\.slang$")
        message(FATAL_ERROR "Expected an existing target, a C++ identifier for NAME and a .slang SOURCE")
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

    set(headers "${base}.hpp")
    if(mode STREQUAL "TYPES")
        # A build-only probe keeps each record alive as a storage-buffer element.
        # Its set/binding pair identifies the corresponding SPIR-V runtime array
        # without debug names. No descriptor or pipeline is created at runtime.
        set(probe "#include \"${source}\"\n")
        set(body "")
        set(index 0)
        set(seen "")
        foreach(type IN LISTS shader_TYPES)
            if(NOT type MATCHES "^[A-Za-z_][A-Za-z_0-9]*$" OR type IN_LIST seen)
                message(FATAL_ERROR "Expected unique, unqualified Slang struct names in TYPES, got '${type}'")
            endif()
            list(APPEND seen "${type}")
            string(APPEND probe "[[vk::binding(${index}, 15)]] RWStructuredBuffer<${type}> hatsuneExport${index};\n")
            string(APPEND body "    hatsuneExport${index}[1] = hatsuneExport${index}[0];\n")
            math(EXPR index "${index} + 1")
        endforeach()
        set(shader_ENTRY hatsuneExportTypes)
        string(APPEND probe "[shader(\"compute\")] [numthreads(1,1,1)] void ${shader_ENTRY}() {\n${body}}\n")
        set(source "${base}.probe.slang")
        file(CONFIGURE OUTPUT "${source}" CONTENT "@probe@" @ONLY)
        set(codegen_args --types ${shader_TYPES})
    else()
        list(APPEND headers "${base}.spv.hpp")
        set(codegen_args "${shader_ENTRY}")
    endif()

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
    add_custom_command(OUTPUT ${headers}
        COMMAND "${Python3_EXECUTABLE}" "${generator}" "${base}" ${codegen_args}
        DEPENDS "${generator}" "${base}.json" "${base}.spv"
        VERBATIM)
    target_sources("${target}" PRIVATE ${headers})
    target_include_directories("${target}" PRIVATE "${generated}")
endfunction()
