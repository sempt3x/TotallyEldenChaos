# Runs after every build (cmake -P). Builds the mod folder that goes next to ModEngine 2's config_eldenring.toml:
#   <mod>/TotallyEldenChaos/TotallyEldenChaos.dll
#   <mod>/TotallyEldenChaos/TotallyEldenChaos.pdb
#   <mod>/TotallyEldenChaos/TotallyEldenChaos.ini          (only copied if missing, so your edits survive)
#   <mod>/TotallyEldenChaos/offsets.json, teleports.json  (only copied if missing, they can be edited by hand)
#   <mod>/TotallyEldenChaos/Fonts/                        (Cinzel, EB Garamond, OFL.txt)
#   <mod>/TotallyEldenChaos/TotallyEldenChaos-Konfig.exe  (config tool, if it was built)
#   <mod>/TotallyEldenChaos/LICENSE.txt, THIRD-PARTY-NOTICES.md (+ DOTNET-*.txt with the config tool)

function(deploy_to target_dir overwrite_user_files)
	set(dir "${target_dir}/TotallyEldenChaos")
	file(MAKE_DIRECTORY "${dir}")
	file(COPY "${DLL}" DESTINATION "${dir}")
	if(EXISTS "${PDB}")
		file(COPY "${PDB}" DESTINATION "${dir}")
	endif()
	foreach(user_file TotallyEldenChaos.ini offsets.json teleports.json)
		if(overwrite_user_files OR NOT EXISTS "${dir}/${user_file}")
			file(COPY "${DATA_DIR}/TotallyEldenChaos/${user_file}" DESTINATION "${dir}")
		endif()
	endforeach()
	file(COPY "${DATA_DIR}/TotallyEldenChaos/Fonts" DESTINATION "${dir}")
	file(COPY_FILE "${SOURCE_DIR}/LICENSE" "${dir}/LICENSE.txt")
	file(COPY_FILE "${SOURCE_DIR}/THIRD-PARTY-NOTICES.md" "${dir}/THIRD-PARTY-NOTICES.md")
	if(TOOL AND EXISTS "${TOOL}")
		file(COPY "${TOOL}" DESTINATION "${dir}")
		# the .exe bundles the .NET runtime and WPF: their notices (copied by ConfigTool.csproj after publish)
		get_filename_component(tool_dir "${TOOL}" DIRECTORY)
		foreach(notice DOTNET-LICENSE.txt DOTNET-THIRD-PARTY-NOTICES.txt)
			if(EXISTS "${tool_dir}/${notice}")
				file(COPY "${tool_dir}/${notice}" DESTINATION "${dir}")
			else()
				message(WARNING "${notice} missing next to the config tool")
			endif()
		endforeach()
	endif()
endfunction()

# build/mod always gets a fresh copy (it is the template for the zip)
file(REMOVE_RECURSE "${MOD_DIR}")
deploy_to("${MOD_DIR}" TRUE)

if(NOT TOOL OR NOT EXISTS "${TOOL}")
	message(WARNING "Config tool not built (${TOOL}), the zip contains only the DLL")
endif()

file(MAKE_DIRECTORY "${DIST_DIR}")
set(zip "${DIST_DIR}/TotallyEldenChaos-${VERSION}.zip")
file(REMOVE "${zip}")
execute_process(
	COMMAND "${CMAKE_COMMAND}" -E tar cf "${zip}" --format=zip TotallyEldenChaos
	WORKING_DIRECTORY "${MOD_DIR}"
	RESULT_VARIABLE zip_result
)
if(NOT zip_result EQUAL 0)
	message(WARNING "Could not create ${zip}")
else()
	message(STATUS "Packaged ${zip}")
endif()

if(DEPLOY_DIR)
	deploy_to("${DEPLOY_DIR}" FALSE)
	message(STATUS "Deployed to ${DEPLOY_DIR}/TotallyEldenChaos")
endif()
