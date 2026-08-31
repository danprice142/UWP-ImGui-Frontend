if(NOT DEFINED UWP_IMGUI_FRONTEND_UWP_BUILD)
	set(UWP_IMGUI_FRONTEND_UWP_BUILD OFF)
	if(CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
		set(UWP_IMGUI_FRONTEND_UWP_BUILD ON)
	endif()
endif()

add_library(UwpImGuiFrontendSample STATIC
	MinimalHost.cpp
	MinimalHost.h
	SampleInputMappingHost.cpp
	SampleInputMappingHost.h
)

target_compile_features(UwpImGuiFrontendSample PUBLIC cxx_std_20)
target_include_directories(UwpImGuiFrontendSample PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}"
)
target_compile_definitions(UwpImGuiFrontendSample PRIVATE
	_WIN32_WINNT=0x0A00
	_CRT_SECURE_NO_WARNINGS
	NOMINMAX
	WIN32_LEAN_AND_MEAN
)
target_link_libraries(UwpImGuiFrontendSample PUBLIC
	UwpImGuiFrontend
	windowsapp
)

if(MSVC)
	set_property(TARGET UwpImGuiFrontendSample PROPERTY
		MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>$<$<BOOL:${UWP_IMGUI_FRONTEND_UWP_BUILD}>:DLL>")
	target_compile_options(UwpImGuiFrontendSample PRIVATE /EHsc)
endif()

set_target_properties(UwpImGuiFrontendSample PROPERTIES FOLDER "samples")

if(WIN32 AND CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
	add_library(UwpImGuiFrontendSampleImGui STATIC
		"${UWP_IMGUI_FRONTEND_IMGUI_DIR}/imgui.cpp"
		"${UWP_IMGUI_FRONTEND_IMGUI_DIR}/imgui_draw.cpp"
		"${UWP_IMGUI_FRONTEND_IMGUI_DIR}/imgui_tables.cpp"
		"${UWP_IMGUI_FRONTEND_IMGUI_DIR}/imgui_widgets.cpp"
		"${UWP_IMGUI_FRONTEND_IMGUI_DIR}/backends/imgui_impl_dx12.cpp"
	)
	target_include_directories(UwpImGuiFrontendSampleImGui PUBLIC
		"${UWP_IMGUI_FRONTEND_IMGUI_DIR}"
		"${UWP_IMGUI_FRONTEND_IMGUI_DIR}/backends"
	)
	target_compile_definitions(UwpImGuiFrontendSampleImGui PRIVATE
		UWP_IMGUI_FRONTEND_UWP
		_WIN32_WINNT=0x0A00
		_CRT_SECURE_NO_WARNINGS
		NOMINMAX
		WIN32_LEAN_AND_MEAN
	)
	target_compile_options(UwpImGuiFrontendSampleImGui PRIVATE /EHsc)
	set_property(TARGET UwpImGuiFrontendSampleImGui PROPERTY
		MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
	target_link_libraries(UwpImGuiFrontendSampleImGui PRIVATE
		d3d12
		d3dcompiler
		dxgi
	)

	set(sample_manifest "${CMAKE_CURRENT_SOURCE_DIR}/UWP-App/Package.appxmanifest")
	set(sample_assets
		"${CMAKE_CURRENT_SOURCE_DIR}/UWP-App/Assets/StoreLogo.png"
		"${CMAKE_CURRENT_SOURCE_DIR}/UWP-App/Assets/Square44x44Logo.png"
		"${CMAKE_CURRENT_SOURCE_DIR}/UWP-App/Assets/Square150x150Logo.png"
	)
	file(GLOB_RECURSE sample_frontend_assets CONFIGURE_DEPENDS
		"${UWP_IMGUI_FRONTEND_ASSET_DIR}/*")
	set_source_files_properties("${sample_manifest}" PROPERTIES
		VS_DEPLOYMENT_CONTENT 1)
	foreach(asset IN LISTS sample_assets)
		get_filename_component(asset_name "${asset}" NAME)
		set_source_files_properties("${asset}" PROPERTIES
			VS_DEPLOYMENT_CONTENT 1
			VS_DEPLOYMENT_LOCATION "Assets"
			VS_SETTINGS "DeploymentContent=true;DeploymentLocation=Assets;Link=Assets\\${asset_name}"
		)
	endforeach()
	foreach(asset IN LISTS sample_frontend_assets)
		file(RELATIVE_PATH asset_relative "${UWP_IMGUI_FRONTEND_ASSET_DIR}" "${asset}")
		get_filename_component(asset_location "${asset_relative}" DIRECTORY)
		set(deployment_location "resources")
		if(NOT asset_location STREQUAL "")
			set(deployment_location "resources/${asset_location}")
		endif()
		file(TO_NATIVE_PATH "resources/${asset_relative}" asset_link)
		set_source_files_properties("${asset}" PROPERTIES
			VS_DEPLOYMENT_CONTENT 1
			VS_DEPLOYMENT_LOCATION "${deployment_location}"
			VS_SETTINGS "DeploymentContent=true;DeploymentLocation=${deployment_location};Link=${asset_link}"
		)
	endforeach()

	add_executable(UwpImGuiFrontendSampleApp WIN32
		UWP-App/App.cpp
		UWP-App/D3D12Renderer.cpp
		UWP-App/D3D12Renderer.h
		"${sample_manifest}"
		${sample_assets}
		${sample_frontend_assets}
	)
	target_compile_features(UwpImGuiFrontendSampleApp PRIVATE cxx_std_20)
	target_compile_definitions(UwpImGuiFrontendSampleApp PRIVATE
		UWP_IMGUI_FRONTEND_UWP
		_WIN32_WINNT=0x0A00
		_CRT_SECURE_NO_WARNINGS
		NOMINMAX
		WIN32_LEAN_AND_MEAN
	)
	target_compile_options(UwpImGuiFrontendSampleApp PRIVATE /EHsc)
	target_include_directories(UwpImGuiFrontendSampleApp PRIVATE
		"${CMAKE_CURRENT_SOURCE_DIR}"
		"${CMAKE_CURRENT_SOURCE_DIR}/UWP-App"
		"${UWP_IMGUI_FRONTEND_IMGUI_DIR}/backends"
	)
	target_link_options(UwpImGuiFrontendSampleApp PRIVATE
		/APPCONTAINER
		/WINMD:NO
	)
	target_link_libraries(UwpImGuiFrontendSampleApp PRIVATE
		UwpImGuiFrontendSample
		UwpImGuiFrontendSampleImGui
		d3d12
		d3dcompiler
		dxgi
		windowsapp
		windowscodecs
	)
	set_property(TARGET UwpImGuiFrontendSampleApp PROPERTY
		MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
	set_target_properties(UwpImGuiFrontendSampleApp PROPERTIES
		OUTPUT_NAME "UwpImGuiFrontendSample"
		VS_WINRT_COMPONENT OFF
		VS_WINRT_EXTENSIONS OFF
		VS_GLOBAL_CharacterSet "Unicode"
		VS_GLOBAL_DefaultLanguage "en-US"
		VS_GLOBAL_AppContainerApplication "true"
		VS_GLOBAL_ApplicationType "Windows Store"
		VS_GLOBAL_ApplicationTypeRevision "10.0"
		VS_GLOBAL_WindowsTargetPlatformMinVersion "10.0.19041.0"
		FOLDER "samples"
	)
	uwp_imgui_frontend_copy_assets(UwpImGuiFrontendSampleApp
		"$<TARGET_FILE_DIR:UwpImGuiFrontendSampleApp>/resources")
endif()
