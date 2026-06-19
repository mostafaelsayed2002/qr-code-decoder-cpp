include(FetchContent)

FetchContent_Declare(
  ZXing
  GIT_REPOSITORY https://github.com/zxing-cpp/zxing-cpp.git
  GIT_TAG v3.0.2)

FetchContent_MakeAvailable(ZXing)

zxing_add_package_stb()

# --- GoogleTest ---
FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG v1.15.2)

# Keep the GoogleTest CRT settings from clashing with the parent project on MSVC.
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# --- Decoder library (shared by the app and the tests) ---
add_library(qrcode_core src/QRDecoder.cpp)
target_include_directories(qrcode_core PUBLIC include)
target_compile_features(qrcode_core PUBLIC "cxx_std_${PROJECT_CXX_STANDARD}")
# gtest is linked because QRDecoder.hpp includes <gtest/gtest_prod.h> for FRIEND_TEST.
target_link_libraries(qrcode_core PUBLIC ZXing::ZXing stb::stb gtest)

# --- Application executable ---
add_executable(qrcode main.cpp)
target_link_libraries(qrcode PRIVATE qrcode_core)

# --- Tests ---
add_subdirectory(tests)
