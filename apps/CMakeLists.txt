find_package(Qt6 COMPONENTS Core Gui Widgets)

if(Qt6_FOUND)
    add_subdirectory(dtpedit)
endif()