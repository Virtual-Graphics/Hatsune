function(hatsune_gpu_tests)
    # A validation failure may be printed without changing the executable's exit status.
    set_tests_properties(${ARGV} PROPERTIES LABELS gpu SKIP_RETURN_CODE 77 TIMEOUT 60
        FAIL_REGULAR_EXPRESSION "Validation Error;SYNC-HAZARD;VUID-")
endfunction()
