# Writes every ```cpp block in README.md to its own source file, so the build
# checks that the README's examples still compile.
#
# A block that includes a library header (#include <rnd/...>) must compile on
# its own: it gets only <cstdint>, <cstddef> and a sample player_phrase.
# Other blocks continue from earlier ones, so they also get <rnd/random.hpp>,
# every engine and seeding header, and a generator named rng.
#
# Each block's #include lines go at the top of its file; the rest goes inside a
# function, so blocks can declare variables and types freely.
function(cpp_prngs_write_readme_snippets readme out_dir out_sources)
	file(READ "${readme}" text)
	string(REPLACE "\r\n" "\n" text "${text}")
	# CMake lists split on ';' and treat unbalanced brackets specially, so
	# protect those characters until each block is written out.
	string(REPLACE ";" "@SEMI@" text "${text}")
	string(REPLACE "[" "@LBR@" text "${text}")
	string(REPLACE "]" "@RBR@" text "${text}")
	string(REGEX MATCHALL "```cpp\n[^`]*```" blocks "${text}")

	file(GLOB engine_headers RELATIVE "${PROJECT_SOURCE_DIR}/include"
		"${PROJECT_SOURCE_DIR}/include/rnd/engines/*.hpp")
	set(continuation_includes "#include <rnd/random.hpp>\n#include <rnd/seeding.hpp>\n")
	foreach(header IN LISTS engine_headers)
		string(APPEND continuation_includes "#include <${header}>\n")
	endforeach()

	file(REMOVE_RECURSE "${out_dir}")
	set(sources "")
	set(index 0)
	foreach(block IN LISTS blocks)
		math(EXPR index "${index} + 1")
		string(REGEX REPLACE "^```cpp\n" "" block "${block}")
		string(REGEX REPLACE "```$" "" block "${block}")

		# Split into lines while ';' is still protected, then restore it per line.
		set(includes "")
		set(body "")
		string(REPLACE "\n" ";" lines "${block}")
		foreach(line IN LISTS lines)
			string(REPLACE "@SEMI@" ";" line "${line}")
			string(REPLACE "@LBR@" "[" line "${line}")
			string(REPLACE "@RBR@" "]" line "${line}")
			if(line MATCHES "^#include")
				string(APPEND includes "${line}\n")
			else()
				string(APPEND body "\t${line}\n")
			endif()
		endforeach()

		set(source "// Generated from README.md, C++ block ${index}. Do not edit.\n")
		string(APPEND source "#include <cstddef>\n#include <cstdint>\n#include <string_view>\n")
		if(includes MATCHES "#include <rnd/")
			string(APPEND source "${includes}\nstatic const std::string_view player_phrase = \"seed phrase\";\n")
		else()
			string(APPEND source "${continuation_includes}${includes}\n")
			string(APPEND source "static const std::string_view player_phrase = \"seed phrase\";\n")
			string(APPEND source "static rnd::Random<rnd::RomuDuoJr> rng{1234};\n")
		endif()
		string(APPEND source "\nvoid readme_snippet_${index}(){\n${body}}\n")

		set(path "${out_dir}/readme_snippet_${index}.cpp")
		file(WRITE "${path}" "${source}")
		list(APPEND sources "${path}")
	endforeach()

	if(index EQUAL 0)
		message(FATAL_ERROR "No ```cpp blocks found in ${readme}")
	endif()
	set_property(DIRECTORY "${PROJECT_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${readme}")
	set(${out_sources} "${sources}" PARENT_SCOPE)
endfunction()
