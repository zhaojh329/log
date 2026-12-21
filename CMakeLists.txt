find_package(Threads REQUIRED)

add_library(log STATIC log.c)
target_compile_options(log PRIVATE -fPIC)
target_link_libraries(log PUBLIC Threads::Threads)
