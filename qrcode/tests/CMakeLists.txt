# Create the test executable
add_executable(decoder_tests test_decoder.cpp)

# Link your QR code library AND Google Test
target_link_libraries(decoder_tests
    PRIVATE
    qrcode_core
    gtest_main
)

# Pass the test-image folder's absolute path in as a macro, so the tests find
# their data no matter where they are run from (portable across machines).
target_compile_definitions(decoder_tests
    PRIVATE
    TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test_images/")

# Tell CMake to recognize these as unit tests
include(GoogleTest)
gtest_discover_tests(decoder_tests)