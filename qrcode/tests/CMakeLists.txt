# Create the test executable
add_executable(decoder_tests test_decoder.cpp)

# Link your QR code library AND Google Test
target_link_libraries(decoder_tests
    PRIVATE
    qrcode_core
    gtest_main
)

# Tell CMake to recognize these as unit tests
include(GoogleTest)
gtest_discover_tests(decoder_tests)