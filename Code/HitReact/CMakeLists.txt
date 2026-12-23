# HitReact (GPL v3 or later): active ragdoll hit reactions on Jolt, from Brutally RealRTCW VR.
# The reaction brain is plain C (hr_humanoid.c), the Jolt layer C++17 (hr_physics.cpp). It uses
# the Jolt 5.6 tree already in ActiveRagdoll/third_party (target br_jolt), built the same way.
add_library(br_hitreact STATIC hr_humanoid.c hr_physics.cpp)
target_include_directories(br_hitreact PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(br_hitreact PUBLIC br_jolt)
target_compile_features(br_hitreact PRIVATE cxx_std_17)
if(MSVC)
    # /fp:precise as HitReact's README asks: other float modes change its results.
    target_compile_options(br_hitreact PRIVATE /fp:precise /W3 $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
endif()

# Offline check of Renegade's skeleton and skinning on HitReact, with a stand-in physics
# layer (no Jolt, no game): cmake --build <build> --target hitreact_rig_check
add_executable(hitreact_rig_check EXCLUDE_FROM_ALL
    test/renegade_rig_check.cpp test/hr_physics_stub.cpp hr_humanoid.c)
target_include_directories(hitreact_rig_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(hitreact_rig_check PRIVATE cxx_std_17)
