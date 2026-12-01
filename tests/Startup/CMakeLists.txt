add_executable(Tweny2StartupSmoke StartupSmoke.cpp)
target_link_libraries(Tweny2StartupSmoke PRIVATE Tweny2::App)

add_test(NAME Tweny2.Startup COMMAND Tweny2StartupSmoke)
set_tests_properties(Tweny2.Startup PROPERTIES
    ENVIRONMENT "SDL_VIDEODRIVER=offscreen;SDL_AUDIODRIVER=dummy;SDL_RENDER_DRIVER="
    SKIP_RETURN_CODE 77
    TIMEOUT 15
)
