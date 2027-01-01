# The statistical tests. Separate from the library's own build on purpose: this downloads
# and builds three test suites. run.py calls it for you, see README.md.
cmake_minimum_required(VERSION 3.21)
project(cpp_prngs_statistical LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON) # TestU01 ends up inside a plugin
find_package(Threads REQUIRED)

# Every program and plugin goes straight into bin/, whatever the build system.
set(bin "${CMAKE_BINARY_DIR}/bin")
function(put_in_bin target)
	set_target_properties(${target} PROPERTIES PREFIX ""
		RUNTIME_OUTPUT_DIRECTORY "${bin}/$<0:>" LIBRARY_OUTPUT_DIRECTORY "${bin}/$<0:>")
endfunction()
# Other people's code: their warnings are not mine to fix.
function(quiet)
	foreach(target IN LISTS ARGN)
		target_compile_options(${target} PRIVATE $<IF:$<BOOL:${MSVC}>,/w,-w>)
		target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
	endforeach()
endfunction()
if(UNIX)
	set(math m)
endif()

# --- Downloads, in the exact versions the published results used ---------------------------

include(FetchContent)
# SOURCE_SUBDIR points at a folder that doesn't exist, so CMake only downloads, and builds nothing yet.
FetchContent_Declare(practrand
	URL https://downloads.sourceforge.net/project/pracrand/PractRand_0.96.zip
	URL_HASH SHA256=e4caf7fda98b2c597bbda3b576753cf5a0f6047aab837c82be370ab798a672e1
	DOWNLOAD_EXTRACT_TIMESTAMP TRUE
	SOURCE_SUBDIR none)
FetchContent_Declare(smokerand
	GIT_REPOSITORY https://github.com/alvoskov/SmokeRand.git
	GIT_TAG 25397ac7e070104b39f070e8fcc3122d88d0b8f1
	SOURCE_SUBDIR none)
FetchContent_Declare(testu01
	GIT_REPOSITORY https://github.com/umontreal-simul/TestU01-2009.git
	GIT_TAG 57e98bf33880daedc930739c81e39b89a8d24dba
	SOURCE_SUBDIR none)
FetchContent_Declare(testu01threads
	GIT_REPOSITORY https://github.com/alvoskov/TestU01-threads.git
	GIT_TAG ede40f6516c121af30c193613ae2dbc606c82f28
	SOURCE_SUBDIR none)
FetchContent_MakeAvailable(practrand smokerand testu01 testu01threads)

# --- PractRand: RNG_test --------------------------------------------------------------------

file(GLOB_RECURSE practrand_header "${practrand_SOURCE_DIR}/PractRand.h")
list(GET practrand_header 0 practrand_header)
cmake_path(GET practrand_header PARENT_PATH practrand_include)
cmake_path(GET practrand_include PARENT_PATH practrand_root)
file(GLOB practrand_sources
	"${practrand_root}/src/*.cpp" "${practrand_root}/src/RNGs/*.cpp" "${practrand_root}/src/RNGs/other/*.cpp")
add_executable(RNG_test "${practrand_root}/tools/RNG_test.cpp" ${practrand_sources})
target_include_directories(RNG_test PRIVATE "${practrand_include}")
target_link_libraries(RNG_test PRIVATE Threads::Threads)
if(WIN32)
	target_compile_definitions(RNG_test PRIVATE WIN32) # it looks for this older name
endif()
quiet(RNG_test)
put_in_bin(RNG_test)

# --- SmokeRand ------------------------------------------------------------------------------

set(sr "${smokerand_SOURCE_DIR}")
set(smokerand_names base64 core coretests cpuinfo blake2s entropy extratests fileio hwtests lfsr_period
	lfsr_period_factors lineardep specfuncs threads_intf
	bat_express bat_default bat_brief bat_file bat_full bat_special)
list(TRANSFORM smokerand_names REPLACE "(.+)" "${sr}/src/\\1.c" OUTPUT_VARIABLE smokerand_sources)
add_executable(smokerand "${sr}/apps/smokerand.c" ${smokerand_sources})
target_include_directories(smokerand PRIVATE "${sr}/include")
target_link_libraries(smokerand PRIVATE Threads::Threads ${math} ${CMAKE_DL_LIBS})
quiet(smokerand)
put_in_bin(smokerand)

# --- TestU01, as a SmokeRand plugin ---------------------------------------------------------

# TestU01 keeps its C headers inside its LaTeX manuals. Its own tool, tcode, takes them out.
set(u "${testu01_SOURCE_DIR}")
set(gen "${CMAKE_BINARY_DIR}/testu01")
file(MAKE_DIRECTORY "${gen}")
add_executable(tcode "${u}/mylib/tcode.c")
quiet(tcode)
set(testu01_headers)
set(testu01_sources)
foreach(part IN ITEMS mylib probdist testu01)
	file(GLOB sources "${u}/${part}/*.c")
	foreach(source IN LISTS sources)
		cmake_path(GET source STEM name)
		if(name STREQUAL "tcode")
			continue()
		endif()
		if(EXISTS "${u}/${part}/${name}.tex")
			add_custom_command(OUTPUT "${gen}/${name}.h"
				COMMAND tcode "${u}/${part}/${name}.tex" "${gen}/${name}.h"
				DEPENDS "${u}/${part}/${name}.tex" VERBATIM)
			list(APPEND testu01_headers "${gen}/${name}.h")
		endif()
		if(NOT name MATCHES "^(ucryptoIS|fftc|num2)$") # the first two are #included by other files
			list(APPEND testu01_sources "${source}")
		endif()
	endforeach()
endforeach()
configure_file("${u}/mylib/num.h" "${gen}/num.h" COPYONLY)
configure_file("${u}/testu01/uxorshift.h" "${gen}/uxorshift.h" COPYONLY)
# What TestU01's configure script would have found.
set(defines LONG_LONG ERF LGAMMA STDINT_H UINT32_T UINT8_T)
list(TRANSFORM defines REPLACE "(.+)" "#define HAVE_\\1 1\n")
string(CONCAT defines ${defines})
file(CONFIGURE OUTPUT "${gen}/gdefconf.h" CONTENT "#pragma once\n${defines}" @ONLY)
if(WIN32)
	set(system_headers "#define HAVE_WINDOWS_H 1\n")
else()
	set(system_headers "#define HAVE_UNISTD_H 1\n#define HAVE_SYS_UTSNAME_H 1\n")
endif()
file(CONFIGURE OUTPUT "${gen}/config.h" CONTENT
	"#define HAVE_LOG1P 1\n#define HAVE_STDLIB_H 1\n#define HAVE_STRING_H 1\n#define PACKAGE_STRING \"TestU01 1.2.3\"\n${system_headers}" @ONLY)
# Visual Studio refuses the constant 1.0 / 0.0, used once for infinity.
file(READ "${u}/mylib/num2.c" num2)
string(REPLACE "return 1.0 / 0.0;" "return HUGE_VAL;" num2 "${num2}")
file(CONFIGURE OUTPUT "${gen}/num2.c" CONTENT "${num2}" @ONLY)

add_library(testu01_core STATIC ${testu01_sources} "${gen}/num2.c" ${testu01_headers})
target_include_directories(testu01_core PUBLIC "${gen}")
target_compile_definitions(testu01_core PRIVATE HAVE_CONFIG_H)
target_link_libraries(testu01_core PUBLIC ${math})
if(WIN32)
	target_link_libraries(testu01_core PUBLIC ws2_32)
endif()
quiet(testu01_core)

set(tt "${testu01threads_SOURCE_DIR}")
set(testu01_names bigcrush crush fileio generators smallcrush pdiehard testu01_callbacks testu01_mt testu01_plugin testu01_sr_ext)
list(TRANSFORM testu01_names REPLACE "(.+)" "${tt}/src/\\1.cpp" OUTPUT_VARIABLE testu01threads_sources)
add_library(testu01_plugin MODULE ${testu01threads_sources})
target_include_directories(testu01_plugin PRIVATE "${tt}/include")
target_compile_definitions(testu01_plugin PRIVATE NOMINMAX)
target_link_libraries(testu01_plugin PRIVATE testu01_core Threads::Threads)
quiet(testu01_plugin)
put_in_bin(testu01_plugin)

# --- This library ---------------------------------------------------------------------------

cmake_path(SET library NORMALIZE "${CMAKE_CURRENT_SOURCE_DIR}/../../include")
# Visual Studio doesn't notice changed headers in some folders, such as Temp, and a test of yesterday's code
# is worse than no test. So the compiler gets a hash of every header as a definition: when one changes, so does
# the command, and the code that uses them is compiled again. run.py configures every time, which keeps the hash up to date.
file(GLOB_RECURSE headers "${library}/*.hpp")
file(GLOB own_headers "${CMAKE_CURRENT_SOURCE_DIR}/*.hpp")
set(hashes)
foreach(header IN LISTS headers own_headers)
	file(SHA256 "${header}" hash)
	string(APPEND hashes "${hash}")
endforeach()
string(SHA256 headers_hash "${hashes}")

add_executable(feed feed.cpp)
target_include_directories(feed PRIVATE "${library}")
target_compile_definitions(feed PRIVATE HEADERS_HASH=${headers_hash})
put_in_bin(feed)

set(ENGINES Konadare192 Mwc8 Mx3 PCG32 QuarkBurst64 RomuDuoJr Sirius64 SmallFast16 SmallFast32 SmallFast64 Xoshiro256SS)
foreach(engine IN LISTS ENGINES ITEMS SmallFast8 WeakSeeding)
	add_library(${engine} MODULE smokerand_plugin.cpp)
	target_include_directories(${engine} PRIVATE "${library}" "${sr}/include")
	target_compile_definitions(${engine} PRIVATE ENGINE=${engine} HEADERS_HASH=${headers_hash})
	put_in_bin(${engine})
endforeach()
