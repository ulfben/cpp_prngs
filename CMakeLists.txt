cmake_minimum_required(VERSION 3.21)

project(cpp_prngs VERSION 0.9.0 LANGUAGES CXX)

add_library(cpp_prngs INTERFACE)
add_library(cpp_prngs::cpp_prngs ALIAS cpp_prngs)

include(GNUInstallDirs)

target_include_directories(cpp_prngs INTERFACE
	$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
	$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_compile_features(cpp_prngs INTERFACE cxx_std_17)

option(CPP_PRNGS_INSTALL "Generate install rules for cpp_prngs" ${PROJECT_IS_TOP_LEVEL})

if(CPP_PRNGS_INSTALL)
	include(CMakePackageConfigHelpers)

	# Header-only, so the package is the same on every platform.
	set(cpp_prngs_config_dir "${CMAKE_INSTALL_DATADIR}/cmake/cpp_prngs")

	install(DIRECTORY include/rnd DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
	install(TARGETS cpp_prngs EXPORT cpp_prngsTargets)
	install(EXPORT cpp_prngsTargets
		NAMESPACE cpp_prngs::
		DESTINATION "${cpp_prngs_config_dir}")

	configure_package_config_file(cmake/cpp_prngsConfig.cmake.in
		"${CMAKE_CURRENT_BINARY_DIR}/cpp_prngsConfig.cmake"
		INSTALL_DESTINATION "${cpp_prngs_config_dir}")

	# Before 1.0, a minor version bump may break compatibility, so
	# find_package(cpp_prngs 0.9) only accepts 0.9.x. Switch to
	# SameMajorVersion at 1.0.
	write_basic_package_version_file(
		"${CMAKE_CURRENT_BINARY_DIR}/cpp_prngsConfigVersion.cmake"
		COMPATIBILITY SameMinorVersion
		ARCH_INDEPENDENT)

	install(FILES
		"${CMAKE_CURRENT_BINARY_DIR}/cpp_prngsConfig.cmake"
		"${CMAKE_CURRENT_BINARY_DIR}/cpp_prngsConfigVersion.cmake"
		DESTINATION "${cpp_prngs_config_dir}")
endif()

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

	# Every public header must compile on its own in strict C++17. Each generated
	# source includes exactly one header, so a missing include or a newer language
	# feature fails the build.
	file(GLOB_RECURSE cpp_prngs_public_headers CONFIGURE_DEPENDS
		RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/include"
		"${CMAKE_CURRENT_SOURCE_DIR}/include/rnd/*.hpp")
	set(cpp_prngs_header_check_sources)
	foreach(header IN LISTS cpp_prngs_public_headers)
		string(MAKE_C_IDENTIFIER "${header}" header_id)
		set(source "${CMAKE_CURRENT_BINARY_DIR}/header_check/${header_id}.cpp")
		file(CONFIGURE OUTPUT "${source}" CONTENT "#include <${header}>\n")
		list(APPEND cpp_prngs_header_check_sources "${source}")
	endforeach()
	add_library(cpp_prngs_header_check OBJECT ${cpp_prngs_header_check_sources})
	target_link_libraries(cpp_prngs_header_check PRIVATE cpp_prngs::cpp_prngs)
	set_target_properties(cpp_prngs_header_check PROPERTIES
		CXX_STANDARD 17
		CXX_STANDARD_REQUIRED ON
		CXX_EXTENSIONS OFF)

	# Every C++ example in README.md must compile as C++17.
	include(cmake/ReadmeSnippets.cmake)
	cpp_prngs_write_readme_snippets("${CMAKE_CURRENT_SOURCE_DIR}/README.md"
		"${CMAKE_CURRENT_BINARY_DIR}/readme_snippets" cpp_prngs_readme_snippet_sources)
	add_library(cpp_prngs_readme_snippets OBJECT ${cpp_prngs_readme_snippet_sources})
	target_link_libraries(cpp_prngs_readme_snippets PRIVATE cpp_prngs::cpp_prngs)
	set_target_properties(cpp_prngs_readme_snippets PROPERTIES
		CXX_STANDARD 17
		CXX_STANDARD_REQUIRED ON
		CXX_EXTENSIONS OFF)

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

	# Broken preconditions must abort() even when assert() is compiled out.
	add_executable(cpp_prngs_contract_release_tests tests/contract_release_tests.cpp)
	target_link_libraries(cpp_prngs_contract_release_tests PRIVATE cpp_prngs::cpp_prngs GTest::gtest)
	target_compile_features(cpp_prngs_contract_release_tests PRIVATE cxx_std_17)
	target_compile_definitions(cpp_prngs_contract_release_tests PRIVATE NDEBUG)
	gtest_discover_tests(cpp_prngs_contract_release_tests)

	# Install to a staging folder, then build a separate project against it with
	# find_package(). This checks the installed package, not the source tree.
	if(CPP_PRNGS_INSTALL)
		set(cpp_prngs_stage "${CMAKE_CURRENT_BINARY_DIR}/install_stage")
		add_test(NAME InstallPackage
			COMMAND "${CMAKE_COMMAND}" --install "${CMAKE_CURRENT_BINARY_DIR}"
				--prefix "${cpp_prngs_stage}" --config $<CONFIG>)
		set_tests_properties(InstallPackage PROPERTIES FIXTURES_SETUP cpp_prngs_installed)

		add_test(NAME InstalledPackageConsumer
			COMMAND "${CMAKE_CTEST_COMMAND}" --build-and-test
				"${CMAKE_CURRENT_SOURCE_DIR}/tests/install_consumer"
				"${CMAKE_CURRENT_BINARY_DIR}/install_consumer"
				--build-generator "${CMAKE_GENERATOR}"
				--build-generator-platform "${CMAKE_GENERATOR_PLATFORM}"
				--build-generator-toolset "${CMAKE_GENERATOR_TOOLSET}"
				--build-config $<CONFIG>
				--build-options "-DCMAKE_PREFIX_PATH=${cpp_prngs_stage}"
					"-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
					"-DCMAKE_BUILD_TYPE=$<CONFIG>"
				--test-command install_consumer)
		set_tests_properties(InstalledPackageConsumer PROPERTIES FIXTURES_REQUIRED cpp_prngs_installed)
	endif()

	# A broken precondition in constant evaluation must fail to compile. The
	# control target builds the same file without the violating line.
	add_executable(cpp_prngs_constexpr_contract_control tests/compile_fail/constexpr_contract_violation.cpp)
	target_link_libraries(cpp_prngs_constexpr_contract_control PRIVATE cpp_prngs::cpp_prngs)
	target_compile_features(cpp_prngs_constexpr_contract_control PRIVATE cxx_std_17)

	add_executable(cpp_prngs_constexpr_contract_violation EXCLUDE_FROM_ALL tests/compile_fail/constexpr_contract_violation.cpp)
	target_link_libraries(cpp_prngs_constexpr_contract_violation PRIVATE cpp_prngs::cpp_prngs)
	target_compile_features(cpp_prngs_constexpr_contract_violation PRIVATE cxx_std_17)
	target_compile_definitions(cpp_prngs_constexpr_contract_violation PRIVATE RND_EXPECT_COMPILE_ERROR)
	add_test(NAME ConstexprContractViolationFailsToCompile
		COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target cpp_prngs_constexpr_contract_violation --config $<CONFIG>)
	set_tests_properties(ConstexprContractViolationFailsToCompile PROPERTIES WILL_FAIL TRUE)
endif()
