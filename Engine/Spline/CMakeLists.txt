# Luma::Spline - editable spline actors (SplineComponent) and their curve
# evaluation. Water bodies, roads and other tools build on it.
add_library(LumaSpline ${LUMA_LIBRARY_TYPE}
    src/Spline.cpp
    src/SplineRegistration.cpp)

add_library(Luma::Spline ALIAS LumaSpline)

target_include_directories(LumaSpline
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(LumaSpline
    PUBLIC Luma::Core Luma::Math Luma::Serialization Luma::Scene)

set_target_properties(LumaSpline PROPERTIES FOLDER "Engine")
