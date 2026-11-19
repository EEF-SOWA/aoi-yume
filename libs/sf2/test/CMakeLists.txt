add_executable(x10_sf2_tests
    test_sf2_reader.cpp
    test_sf2_flattener.cpp)

target_link_libraries(x10_sf2_tests PRIVATE
    x10::sf2
    x10::strict
    Catch2::Catch2WithMain)

target_include_directories(x10_sf2_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

catch_discover_tests(x10_sf2_tests)

if(X10_SF2_RUST)
    add_executable(x10_sf2_rust_parity_tests test_sf2_rust_parity.cpp)
    target_link_libraries(x10_sf2_rust_parity_tests PRIVATE
        x10::sf2
        x10_sf2_rust
        x10::strict
        Catch2::Catch2WithMain)
    target_include_directories(x10_sf2_rust_parity_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    catch_discover_tests(x10_sf2_rust_parity_tests)
endif()
