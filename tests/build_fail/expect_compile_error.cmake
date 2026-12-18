# SPDX-License-Identifier: Apache-2.0
# cmake -DSTAMP=<file> -DCASES=<D1,D2,...> -P expect_compile_error.cmake -- <compile command>
# The compile command must succeed as given (positive control) and fail, with a compile-time
# check's error, once per case with -D<case>. Touches STAMP when all of that holds.

set(cmd)
set(seen FALSE)
foreach(i RANGE ${CMAKE_ARGC})
	if(seen AND DEFINED CMAKE_ARGV${i})
		list(APPEND cmd "${CMAKE_ARGV${i}}")
	elseif("${CMAKE_ARGV${i}}" STREQUAL "--")
		set(seen TRUE)
	endif()
endforeach()
if(NOT cmd)
	message(FATAL_ERROR "no compile command after --")
endif()

execute_process(COMMAND ${cmd} RESULT_VARIABLE rc ERROR_VARIABLE err OUTPUT_QUIET)
if(NOT rc EQUAL 0)
	message(FATAL_ERROR "positive control does not compile (the check is broken):\n${err}")
endif()

string(REPLACE "," ";" cases "${CASES}")
foreach(c ${cases})
	execute_process(COMMAND ${cmd} -D${c} RESULT_VARIABLE rc ERROR_VARIABLE err OUTPUT_QUIET)
	if(rc EQUAL 0)
		message(FATAL_ERROR "${c}: compiled, but the module must refuse it at build time")
	endif()
	if(NOT err MATCHES "is negative|static assert|static_assert")
		message(FATAL_ERROR "${c}: failed for another reason than a compile-time check:\n${err}")
	endif()
	message(STATUS "${c}: refused at build time as expected")
endforeach()
file(TOUCH ${STAMP})
