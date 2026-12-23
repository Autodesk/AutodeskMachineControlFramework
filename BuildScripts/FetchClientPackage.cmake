# Provides the Svelte client package for a build, run in script mode:
#
#   cmake -DAMCF_SOURCE_DIR=<repository> -DMODE=hash -P FetchClientPackage.cmake
#       Prints the source hash of the client, the SHA-256 of the git trees of Client/core and Client/svelte at HEAD.
#       It only changes when the client sources change, so it stays the same across rebases and branches.
#
#   cmake -DAMCF_SOURCE_DIR=<repository> -DOUTPUT_FILE=<file> -DCACHE_DIR=<directory> -P FetchClientPackage.cmake
#       Copies the client package of the source hash to OUTPUT_FILE. The package is taken from, in this order:
#         1. Artifacts/clientdist/clientpackage_svelte.zip, if its _sourcehash_client_svelte.txt matches (local build)
#         2. CACHE_DIR, if an earlier download matches its checksum
#         3. the GitHub release "client-artifacts", which CI publishes for every client change on develop and master
#         4. Artifacts/clientdist/clientpackage_svelte.zip of another source hash, with a warning
#       Without any package the build continues without the Svelte client, with a warning.
#
# Environment:
#   AMCF_CLIENT_ARTIFACT_URL   base URL of the release assets, must use https
#   AMCF_CLIENT_OFFLINE        set to 1 to skip the download

cmake_minimum_required(VERSION 3.10)

set(CLIENT_RELEASE_URL "https://github.com/Autodesk/AutodeskMachineControlFramework/releases/download/client-artifacts")
set(CLIENT_PACKAGE_PREFIX "clientpackage_svelte")

if(NOT AMCF_SOURCE_DIR)
	message(FATAL_ERROR "AMCF_SOURCE_DIR is not set")
endif()
file(TO_CMAKE_PATH "${AMCF_SOURCE_DIR}" AMCF_SOURCE_DIR)
get_filename_component(AMCF_SOURCE_DIR "${AMCF_SOURCE_DIR}" ABSOLUTE)

find_program(GIT_EXECUTABLE git)
if(NOT GIT_EXECUTABLE)
	message(FATAL_ERROR "git was not found")
endif()

execute_process(
	COMMAND "${GIT_EXECUTABLE}" ls-tree HEAD -- Client/core Client/svelte
	WORKING_DIRECTORY "${AMCF_SOURCE_DIR}"
	OUTPUT_VARIABLE CLIENT_TREES
	RESULT_VARIABLE GIT_RESULT
)
if(NOT GIT_RESULT EQUAL 0 OR CLIENT_TREES STREQUAL "")
	message(FATAL_ERROR "Could not read the client trees from git in ${AMCF_SOURCE_DIR}")
endif()
string(SHA256 SOURCE_HASH "${CLIENT_TREES}")

if(MODE STREQUAL "hash")
	execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "${SOURCE_HASH}")
	return()
endif()

if(NOT OUTPUT_FILE OR NOT CACHE_DIR)
	message(FATAL_ERROR "OUTPUT_FILE and CACHE_DIR must be set")
endif()
file(TO_CMAKE_PATH "${OUTPUT_FILE}" OUTPUT_FILE)
file(TO_CMAKE_PATH "${CACHE_DIR}" CACHE_DIR)

set(ASSET_NAME "${CLIENT_PACKAGE_PREFIX}_${SOURCE_HASH}.zip")
set(CACHED_PACKAGE "${CACHE_DIR}/${ASSET_NAME}")
set(CACHED_CHECKSUM "${CACHED_PACKAGE}.sha256")
set(LOCAL_PACKAGE "${AMCF_SOURCE_DIR}/Artifacts/clientdist/${CLIENT_PACKAGE_PREFIX}.zip")
set(LOCAL_HASH_FILE "${AMCF_SOURCE_DIR}/Artifacts/clientdist/_sourcehash_client_svelte.txt")

message(STATUS "Svelte client source hash: ${SOURCE_HASH}")
file(REMOVE "${OUTPUT_FILE}")

# Reads the first SHA-256 of a sha256sum file ("<hash>  <file name>") into OUT_VAR, or an empty string.
function(read_checksum CHECKSUM_FILE OUT_VAR)
	set(CHECKSUM "")
	if(EXISTS "${CHECKSUM_FILE}")
		file(READ "${CHECKSUM_FILE}" CHECKSUM_TEXT)
		string(REGEX MATCH "^[0-9a-fA-F]+" CHECKSUM "${CHECKSUM_TEXT}")
		string(LENGTH "${CHECKSUM}" CHECKSUM_LENGTH)
		if(NOT CHECKSUM_LENGTH EQUAL 64)
			set(CHECKSUM "")
		endif()
		string(TOLOWER "${CHECKSUM}" CHECKSUM)
	endif()
	set(${OUT_VAR} "${CHECKSUM}" PARENT_SCOPE)
endfunction()

# Sets OUT_VAR to TRUE if PACKAGE_FILE exists and matches the checksum in CHECKSUM_FILE.
function(package_matches_checksum PACKAGE_FILE CHECKSUM_FILE OUT_VAR)
	set(MATCHES FALSE)
	read_checksum("${CHECKSUM_FILE}" EXPECTED)
	if(EXPECTED AND EXISTS "${PACKAGE_FILE}")
		file(SHA256 "${PACKAGE_FILE}" ACTUAL)
		if(ACTUAL STREQUAL EXPECTED)
			set(MATCHES TRUE)
		endif()
	endif()
	set(${OUT_VAR} ${MATCHES} PARENT_SCOPE)
endfunction()

function(use_package PACKAGE_FILE DESCRIPTION)
	execute_process(COMMAND "${CMAKE_COMMAND}" -E copy "${PACKAGE_FILE}" "${OUTPUT_FILE}" RESULT_VARIABLE COPY_RESULT)
	if(NOT COPY_RESULT EQUAL 0)
		message(FATAL_ERROR "Could not copy ${PACKAGE_FILE} to ${OUTPUT_FILE}")
	endif()
	message(STATUS "Svelte client package: ${DESCRIPTION}")
endfunction()

# 1. Local build of the same sources
if(EXISTS "${LOCAL_PACKAGE}" AND EXISTS "${LOCAL_HASH_FILE}")
	file(STRINGS "${LOCAL_HASH_FILE}" LOCAL_HASH LIMIT_COUNT 1)
	string(STRIP "${LOCAL_HASH}" LOCAL_HASH)
	if(LOCAL_HASH STREQUAL SOURCE_HASH)
		use_package("${LOCAL_PACKAGE}" "local build ${LOCAL_PACKAGE}")
		return()
	endif()
endif()

# 2. Earlier download
package_matches_checksum("${CACHED_PACKAGE}" "${CACHED_CHECKSUM}" CACHE_VALID)
if(CACHE_VALID)
	use_package("${CACHED_PACKAGE}" "cached ${CACHED_PACKAGE}")
	return()
endif()

# 3. GitHub release
if(NOT "$ENV{AMCF_CLIENT_OFFLINE}" STREQUAL "1")
	if(NOT "$ENV{AMCF_CLIENT_ARTIFACT_URL}" STREQUAL "")
		set(CLIENT_RELEASE_URL "$ENV{AMCF_CLIENT_ARTIFACT_URL}")
	endif()
	string(REGEX REPLACE "/+$" "" CLIENT_RELEASE_URL "${CLIENT_RELEASE_URL}")

	if(NOT CLIENT_RELEASE_URL MATCHES "^https://[^ ]+$")
		message(WARNING "AMCF_CLIENT_ARTIFACT_URL must be an https URL, the download is skipped: ${CLIENT_RELEASE_URL}")
	else()
		file(MAKE_DIRECTORY "${CACHE_DIR}")
		set(DOWNLOAD_PACKAGE "${CACHED_PACKAGE}.download")
		set(DOWNLOAD_CHECKSUM "${CACHED_CHECKSUM}.download")
		message(STATUS "Downloading ${CLIENT_RELEASE_URL}/${ASSET_NAME}")

		file(DOWNLOAD "${CLIENT_RELEASE_URL}/${ASSET_NAME}.sha256" "${DOWNLOAD_CHECKSUM}"
			TLS_VERIFY ON TIMEOUT 60 STATUS CHECKSUM_STATUS)
		list(GET CHECKSUM_STATUS 0 CHECKSUM_RESULT)
		if(CHECKSUM_RESULT EQUAL 0)
			file(DOWNLOAD "${CLIENT_RELEASE_URL}/${ASSET_NAME}" "${DOWNLOAD_PACKAGE}"
				TLS_VERIFY ON TIMEOUT 300 STATUS PACKAGE_STATUS)
			list(GET PACKAGE_STATUS 0 PACKAGE_RESULT)
		else()
			set(PACKAGE_STATUS "${CHECKSUM_STATUS}")
			set(PACKAGE_RESULT 1)
		endif()

		if(PACKAGE_RESULT EQUAL 0)
			package_matches_checksum("${DOWNLOAD_PACKAGE}" "${DOWNLOAD_CHECKSUM}" DOWNLOAD_VALID)
			if(DOWNLOAD_VALID)
				file(RENAME "${DOWNLOAD_CHECKSUM}" "${CACHED_CHECKSUM}")
				file(RENAME "${DOWNLOAD_PACKAGE}" "${CACHED_PACKAGE}")
				use_package("${CACHED_PACKAGE}" "downloaded ${ASSET_NAME}")
				return()
			endif()
			message(WARNING "The downloaded client package does not match its checksum and is discarded.")
		else()
			message(WARNING "The client package ${ASSET_NAME} could not be downloaded: ${PACKAGE_STATUS}\n"
				"CI publishes it after the client change is pushed to develop or master. "
				"Run Artifacts/build_client_svelte_clean to build it locally.")
		endif()
		file(REMOVE "${DOWNLOAD_PACKAGE}" "${DOWNLOAD_CHECKSUM}")
	endif()
endif()

# 4. Local build of other sources
if(EXISTS "${LOCAL_PACKAGE}")
	message(WARNING "Using ${LOCAL_PACKAGE}, which was not built from the current client sources.")
	use_package("${LOCAL_PACKAGE}" "outdated local build ${LOCAL_PACKAGE}")
	return()
endif()

message(WARNING "No Svelte client package is available, the build continues without the Svelte client.")
