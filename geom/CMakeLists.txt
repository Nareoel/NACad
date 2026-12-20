# -----------------------------------------------------------
# nacad_geom: GL-free geometry library (C++23 + Eigen)
# -----------------------------------------------------------
add_library(nacad_geom STATIC
    geom/core/BoundingBox.cpp
    geom/core/DisjointSets.cpp
    geom/core/Version.cpp
    geom/indexed/CornerFans.cpp
    geom/indexed/EdgeTable.cpp
    geom/indexed/IndexedMesh.cpp
    geom/indexed/Normals.cpp
    geom/indexed/SeamCut.cpp
    geom/mesh/Mesh.cpp
    geom/mesh/MeshBuild.cpp
    geom/mesh/MeshIds.cpp
    geom/mesh/MeshProperties.cpp
    geom/mesh/MeshTopology.cpp
    geom/mesh/MeshValidate.cpp
    geom/repair/CorruptFaces.cpp
    geom/repair/FaceCleanup.cpp
    geom/repair/Manifold.cpp
    geom/repair/Orientation.cpp
    geom/repair/Repair.cpp
    geom/repair/Weld.cpp
)
add_library(nacad::geom ALIAS nacad_geom)

# headers sit next to their sources and are included with the prefix, e.g. "geom/core/Version.h"
target_include_directories(nacad_geom PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(nacad_geom PUBLIC cxx_std_23)
target_link_libraries(nacad_geom
    PUBLIC Eigen3::Eigen
    PRIVATE nacad_options nacad_dev_options
)
# no fused multiply-add contraction, so results are bit-identical natively and in wasm (MSVC doesn't contract
# by default)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(nacad_geom PRIVATE -ffp-contract=off)
endif()

# -----------------------------------------------------------
# Tests
# -----------------------------------------------------------
if(NACAD_BUILD_TESTS)
    add_executable(nacad_geom_tests
        tests/test_main.cpp
        tests/core/test_bounding_box.cpp
        tests/core/test_disjoint_sets.cpp
        tests/core/test_smoke.cpp
        tests/indexed/test_corner_fans.cpp
        tests/indexed/test_edge_table.cpp
        tests/indexed/test_indexed_mesh.cpp
        tests/indexed/test_normals.cpp
        tests/indexed/test_seam_cut.cpp
        tests/mesh/test_mesh_build.cpp
        tests/mesh/test_mesh_delete.cpp
        tests/mesh/test_mesh_garbage.cpp
        tests/mesh/test_mesh_ids.cpp
        tests/mesh/test_mesh_properties.cpp
        tests/mesh/test_mesh_ranges.cpp
        tests/mesh/test_mesh_topology.cpp
        tests/mesh/test_mesh_validate.cpp
        tests/repair/test_corrupt_faces.cpp
        tests/repair/test_face_cleanup.cpp
        tests/repair/test_manifold.cpp
        tests/repair/test_orientation.cpp
        tests/repair/test_repair.cpp
        tests/repair/test_weld.cpp
    )
    # shared test meshes: "TestMeshes.h", "repair/BrokenMeshes.h"; "mesh/MeshTestAccess.h" corrupts a Mesh
    target_include_directories(nacad_geom_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_link_libraries(nacad_geom_tests PRIVATE
        nacad_geom
        doctest::doctest
        nacad_options
        nacad_dev_options
        nacad_test_options
    )
    doctest_discover_tests(nacad_geom_tests)

    if(TARGET coverage)
        add_dependencies(coverage nacad_geom_tests)
    endif()
endif()
