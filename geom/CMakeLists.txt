# -----------------------------------------------------------
# nacad_geom: GL-free geometry library (C++23 + Eigen)
# -----------------------------------------------------------
add_library(nacad_geom STATIC
    core/BoundingBox.cpp
    core/DisjointSets.cpp
    core/Version.cpp
    indexed/CornerFans.cpp
    indexed/EdgeTable.cpp
    indexed/IndexedMesh.cpp
    indexed/Normals.cpp
    indexed/SeamCut.cpp
    io/FileBytes.cpp
    io/Mtl.cpp
    io/ReadError.cpp
    io/Obj.cpp
    io/Stl.cpp
    io/TextScanner.cpp
    mesh/Mesh.cpp
    mesh/MeshBuild.cpp
    mesh/MeshIds.cpp
    mesh/MeshProperties.cpp
    mesh/MeshTopology.cpp
    mesh/MeshValidate.cpp
    repair/CorruptFaces.cpp
    repair/FaceCleanup.cpp
    repair/Manifold.cpp
    repair/Orientation.cpp
    repair/Repair.cpp
    repair/Weld.cpp
)
add_library(nacad::geom ALIAS nacad_geom)

# headers sit next to their sources; the include root is the repo root, so they are included with the
# geom/ prefix, e.g. "geom/core/Version.h"
target_include_directories(nacad_geom PUBLIC ${PROJECT_SOURCE_DIR})
target_compile_features(nacad_geom PUBLIC cxx_std_23)
target_link_libraries(nacad_geom
    PUBLIC Eigen3::Eigen
    PRIVATE nacad_options nacad_dev_options
)
# no fused multiply-add contraction, which would add differences between native and wasm results (MSVC
# doesn't contract by default)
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
        tests/io/test_file_bytes.cpp
        tests/io/test_mtl.cpp
        tests/io/test_obj.cpp
        tests/io/test_read_error.cpp
        tests/io/test_stl.cpp
        tests/io/test_text_scanner.cpp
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
    # shared test meshes: "TestMeshes.h", "repair/BrokenMeshes.h"; "mesh/MeshTestAccess.h" corrupts a Mesh;
    # "io/StlSamples.h", "io/ObjSamples.h" and "io/MtlSamples.h" build STL, OBJ and MTL test data
    # without the writers; "io/IoTestUtil.h" holds bytesOf/textOf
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
