# x10_sf2 — SoundFont 2 container reader.
#
# Kept separate from the eventual Region schema on purpose (planning document,
# issue A): SF2 is one importer, not the internal format. Swapping in an SFZ or
# a native importer must mean adding a sibling to this directory, not editing
# the engine.
#
# JUCE-free, like x10_dsp, so parser tests run in milliseconds.

add_library(x10_sf2 STATIC
    src/Sf2Reader.cpp
    src/Sf2Flattener.cpp)
add_library(x10::sf2 ALIAS x10_sf2)

target_include_directories(x10_sf2 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(x10_sf2 PUBLIC cxx_std_20)

# The Region schema is public: callers of flatten() receive them.
target_link_libraries(x10_sf2 PUBLIC x10::instrument)
target_link_libraries(x10_sf2 PRIVATE x10::strict)

# Rust port of this library (rust/), proven by test/test_sf2_rust_parity.cpp.
# OFF by default: the plugin keeps using the C++ parser and needs no cargo.
# shortcut: single-arch Corrosion build only, add the lipo path from
# eon-platform if this is ever linked into a universal plugin build.
option(X10_SF2_RUST "Build the Rust SF2 port and its parity test (needs cargo)" OFF)
if(X10_SF2_RUST)
    include(FetchContent)
    FetchContent_Declare(Corrosion
        GIT_REPOSITORY https://github.com/corrosion-rs/corrosion.git
        GIT_TAG        v0.6.1
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(Corrosion)
    corrosion_import_crate(MANIFEST_PATH ${CMAKE_CURRENT_SOURCE_DIR}/rust/Cargo.toml
                           CRATES x10-sf2
                           CRATE_TYPES staticlib)
    add_library(x10_sf2_rust INTERFACE)
    target_include_directories(x10_sf2_rust INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/rust/include)
    target_link_libraries(x10_sf2_rust INTERFACE x10_sf2_rs)
endif()
