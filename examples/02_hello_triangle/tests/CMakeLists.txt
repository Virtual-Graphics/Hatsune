add_test(NAME hello_triangle COMMAND hatsune_hello_triangle --smoke)
hatsune_wsi_test(hello_triangle example offline)
