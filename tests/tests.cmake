add_library(formlight_geometry_test_support STATIC)
target_link_libraries(formlight_geometry_test_support PUBLIC formlight_geometry_core)
target_sources(formlight_geometry_test_support PUBLIC
    FILE_SET CXX_MODULES FILES
        tests/support/near.cppm
        tests/support/project_test_directory.cppm
)

# Each named entry point has its own CTest process and shares a runner with related cases.
function(add_geometry_suite target folder)
    set(sources)
    set(case_declarations "")
    set(case_entries "")
    foreach(case IN LISTS ARGN)
        list(APPEND sources "tests/${folder}/${case}.cpp")
        string(APPEND case_declarations "void ${case}();\n")
        string(APPEND case_entries "        {\"${case}\", ${case}},\n")
    endforeach()
    set(driver "${CMAKE_CURRENT_BINARY_DIR}/${target}_main.cpp")
    configure_file(tests/support/runner.cpp.in "${driver}" @ONLY)
    add_executable(${target} "${driver}" ${sources})
    target_link_libraries(${target} PRIVATE formlight_geometry_model formlight_geometry_test_support)
endfunction()

set(brep_cases box cylinder plate_with_hole step_solid imported_solid solid_edit mesh_degeneracy orbit_camera)
add_geometry_suite(brep_tests brep ${brep_cases})
target_link_libraries(brep_tests PRIVATE TKPrim TKTopAlgo TKGeomBase TKDESTEP TKXSBase)
foreach(case IN LISTS brep_cases)
    add_test(NAME occt_${case}_check COMMAND brep_tests "${case}")
endforeach()

add_geometry_suite(curve_tests curves bspline_curve)
add_test(NAME bspline_curve_check COMMAND curve_tests bspline_curve)
target_link_libraries(curve_tests PRIVATE TKMath)
target_sources(curve_tests PRIVATE
    tests/curves/creation_checks.cpp
    tests/curves/curve_project_checks.cpp
    tests/curves/editing_checks.cpp
    tests/curves/fitting_checks.cpp
    tests/curves/refinement_checks.cpp
    tests/curves/viewport_picking_checks.cpp
)

add_geometry_suite(surface_tests surfaces bezier_patch bspline_surface)
add_test(NAME bezier_patch_check COMMAND surface_tests bezier_patch)
add_test(NAME bspline_surface_check COMMAND surface_tests bspline_surface)
target_link_libraries(surface_tests PRIVATE TKMath)
target_sources(surface_tests PRIVATE
    tests/surfaces/control_net_creation_checks.cpp
    tests/surfaces/custom_knot_checks.cpp
    tests/surfaces/degree_elevation_checks.cpp
    tests/surfaces/evaluation_checks.cpp
    tests/surfaces/gpu_input_checks.cpp
    tests/surfaces/grid_checks.cpp
    tests/surfaces/knot_insertion_checks.cpp
    tests/surfaces/pole_edit_checks.cpp
    tests/surfaces/point_grid_approximation_checks.cpp
    tests/surfaces/point_grid_interpolation_checks.cpp
    tests/surfaces/preset_checks.cpp
    tests/surfaces/project_checks.cpp
    tests/surfaces/sampling_checks.cpp
    PRIVATE FILE_SET CXX_MODULES FILES tests/surfaces/analytic_surface.cppm
)
