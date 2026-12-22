# Release package, run as: cmake -DDLL=... -DPDB=... -DDIST_DIR=... -DINTERFACE_DIR=... -DDEFAULT_INI=...
#                                -DOUT_DIR=... -DVERSION=... -P Package.cmake
# (the DovaStash_package target passes them). One installable zip per release:
#
#   <OUT_DIR>/Dova Stash/                 the mod folder as a mod manager installs it (maps onto Data/)
#     SKSE/Plugins/DovaStash.dll, .pdb
#     SKSE/Plugins/DovaStash.ini.default  the shipped defaults; the plugin copies it to DovaStash.ini when that file
#                                         is missing (Settings::Load), so an update never overwrites the player's INI
#     SKSE/Plugins/DovaStash/             dist/Data/SKSE/Plugins/DovaStash (categories, templates)
#     Interface/                          dist/Data/Interface (the master's icon, logo-icon.dds)
#     PrismaUI/views/DovaStash/           dist/Data/PrismaUI (the Prisma UI page)
#   <OUT_DIR>/DovaStash-<VERSION>.zip     that folder's contents, zipped: SKSE/ and Interface/ at the top, with
#                                         no wrapping folder, so the zip maps onto Data/ (extracted by hand too)
#
# The Dova Stash Editor is not part of a release: nothing of them is staged.
# The stage is made fresh each time: nothing a test session wrote (layouts, backups, root/ files) gets in.

foreach(_var DLL OUT_DIR VERSION DIST_DIR DEFAULT_INI)
	if(NOT DEFINED ${_var} OR "${${_var}}" STREQUAL "")
		message(FATAL_ERROR "Package.cmake: ${_var} not set")
	endif()
endforeach()

set(_stage "${OUT_DIR}/Dova Stash")
file(REMOVE_RECURSE "${_stage}")
file(MAKE_DIRECTORY "${_stage}/SKSE/Plugins/DovaStash")

file(COPY_FILE "${DLL}" "${_stage}/SKSE/Plugins/DovaStash.dll")
if(DEFINED PDB AND EXISTS "${PDB}")
	file(COPY_FILE "${PDB}" "${_stage}/SKSE/Plugins/DovaStash.pdb")
	# The linker leaves the builder's user folder in it (temporary files): blank the name in the shipped copy.
	find_program(_python NAMES python python3 REQUIRED)
	execute_process(COMMAND "${_python}" -I "${CMAKE_CURRENT_LIST_DIR}/../../../tools/scrub_pdb.py" "${_stage}/SKSE/Plugins/DovaStash.pdb"
		RESULT_VARIABLE _rc)
	if(NOT _rc EQUAL 0)
		message(FATAL_ERROR "Package: scrubbing the PDB failed (${_rc})")
	endif()
endif()
file(COPY_FILE "${DEFAULT_INI}" "${_stage}/SKSE/Plugins/DovaStash.ini.default")

file(GLOB _dist "${DIST_DIR}/*")
foreach(_entry IN LISTS _dist)
	get_filename_component(_name "${_entry}" NAME)
	if(_name MATCHES "^(Layouts|Backups|AutoTest)$")
		continue()  # written by the plugin or the test harness, never shipped
	endif()
	file(COPY "${_entry}" DESTINATION "${_stage}/SKSE/Plugins/DovaStash")
endforeach()
file(REMOVE_RECURSE "${_stage}/SKSE/Plugins/DovaStash/Templates/User")

if(DEFINED INTERFACE_DIR AND IS_DIRECTORY "${INTERFACE_DIR}")
	file(COPY "${INTERFACE_DIR}/" DESTINATION "${_stage}/Interface")
endif()

if(DEFINED PRISMA_DIR AND IS_DIRECTORY "${PRISMA_DIR}")
	file(COPY "${PRISMA_DIR}/" DESTINATION "${_stage}/PrismaUI"
		PATTERN "lint.json" EXCLUDE)
endif()

set(_zip "${OUT_DIR}/DovaStash-${VERSION}.zip")
file(REMOVE "${_zip}")
file(GLOB _top RELATIVE "${_stage}" "${_stage}/*")
list(SORT _top)
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${_zip}" --format=zip ${_top}
	WORKING_DIRECTORY "${_stage}" RESULT_VARIABLE _rc)
if(NOT _rc EQUAL 0)
	message(FATAL_ERROR "Package: zipping failed (${_rc})")
endif()
message(STATUS "Packaged ${_zip}")
