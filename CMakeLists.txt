cmake_minimum_required(VERSION 3.21)

project(cpp_prngs LANGUAGES CXX)

add_library(cpp_prngs INTERFACE)
add_library(cpp_prngs::cpp_prngs ALIAS cpp_prngs)

target_include_directories(cpp_prngs INTERFACE
	$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_features(cpp_prngs INTERFACE cxx_std_17)

option(CPP_PRNGS_BUILD_TESTS "Build the cpp_prngs test suite" ${PROJECT_IS_TOP_LEVEL})

if(CPP_PRNGS_BUILD_TESTS)
	include(FetchContent)

	set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
	set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
	set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

	FetchContent_Declare(
		googletest
		URL https://github.com/google/googletest/archive/52eb8108c5bdec04579160ae17225d66034bd723.zip
		DOWNLOAD_EXTRACT_TIMESTAMP TRUE
	)
	FetchContent_MakeAvailable(googletest)

	enable_testing()

	add_executable(cpp_prngs_engine_cxx17_tests tests/engine_cxx17_tests.cpp)
	target_include_directories(cpp_prngs_engine_cxx17_tests PRIVATE include)
	target_compile_features(cpp_prngs_engine_cxx17_tests PRIVATE cxx_std_17)
	add_test(NAME EngineCxx17Compatibility COMMAND cpp_prngs_engine_cxx17_tests)

	add_executable(cpp_prngs_random_cxx17_tests tests/random_cxx17_tests.cpp)
	target_include_directories(cpp_prngs_random_cxx17_tests PRIVATE include)
	target_compile_features(cpp_prngs_random_cxx17_tests PRIVATE cxx_std_17)
	add_test(NAME RandomCxx17Compatibility COMMAND cpp_prngs_random_cxx17_tests)

	add_executable(cpp_prngs_random_cxx17_fast_float_tests tests/random_cxx17_tests.cpp)
	target_include_directories(cpp_prngs_random_cxx17_fast_float_tests PRIVATE include)
	target_compile_features(cpp_prngs_random_cxx17_fast_float_tests PRIVATE cxx_std_17)
	target_compile_definitions(cpp_prngs_random_cxx17_fast_float_tests PRIVATE RND_FAST_FLOAT)
	add_test(NAME RandomCxx17FastFloatCompatibility COMMAND cpp_prngs_random_cxx17_fast_float_tests)

	add_executable(cpp_prngs_consumer_cxx17_test tests/consumer_cxx17_test.cpp)
	target_link_libraries(cpp_prngs_consumer_cxx17_test PRIVATE cpp_prngs::cpp_prngs)
	target_compile_features(cpp_prngs_consumer_cxx17_test PRIVATE cxx_std_17)
	add_test(NAME ConsumerCxx17InstalledStyle COMMAND cpp_prngs_consumer_cxx17_test)

	add_executable(cpp_prngs_tests tests/random_tests.cpp)
	target_link_libraries(cpp_prngs_tests PRIVATE cpp_prngs::cpp_prngs GTest::gtest)
	target_compile_features(cpp_prngs_tests PRIVATE cxx_std_23)
	if(MSVC)
		# The typed-test matrix exceeds the default COFF section limit.
		target_compile_options(cpp_prngs_tests PRIVATE /bigobj)
	endif()

	include(GoogleTest)
	gtest_discover_tests(cpp_prngs_tests)
endif()
