set( CMAKE_AUTOUIC ON )
set( CMAKE_AUTOMOC ON )
set( CMAKE_AUTORCC ON )

qt_add_executable( cdc_dtpedit dtpedit.ui dtpedit.cpp )

target_link_libraries( cdc_dtpedit PRIVATE cdc_lib Qt6::Core Qt6::Gui Qt6::Widgets )
