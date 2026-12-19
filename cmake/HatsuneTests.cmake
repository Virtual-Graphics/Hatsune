function(hatsune_gpu_tests)
    # A validation failure may be printed without changing the executable's exit status.
    set_tests_properties(${ARGV} PROPERTIES LABELS gpu SKIP_RETURN_CODE 77 TIMEOUT 60
        FAIL_REGULAR_EXPRESSION "Validation Error;SYNC-HAZARD;VUID-")
endfunction()

function(hatsune_wsi_test name)
    hatsune_gpu_tests(${name})
    set_property(TEST ${name} APPEND PROPERTY LABELS wsi ${ARGN})
    # Concurrent resize tests can interfere through a shared Wayland/Xwayland desktop.
    set_property(TEST ${name} PROPERTY RESOURCE_LOCK hatsune_display)
endfunction()
