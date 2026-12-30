add_library( cdc_lib_resource )

score_enable_strict_warnings( cdc_lib_resource )

target_sources( cdc_lib_resource PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/rsrc_reloc_input_stream.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/rsrc_reloc_input_stream.h
    ${CMAKE_CURRENT_SOURCE_DIR}/rsrc_relocation.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/rsrc_relocation.h
    ${CMAKE_CURRENT_SOURCE_DIR}/rsrc_resolve_object.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/rsrc_resolve_object.h
    ${CMAKE_CURRENT_SOURCE_DIR}/rsrc_resource_db.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/rsrc_resource.h )
target_compile_features( cdc_lib_resource PUBLIC cxx_std_20 )
target_include_directories( cdc_lib_resource PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../../ )
target_link_libraries( cdc_lib_resource PRIVATE cdc_lib_core cdc_lib_file fmt )
