file(GLOB EST_MIGRATION_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/migrations/*.sql)
set(EST_MIGRATIONS_CPP ${CMAKE_CURRENT_BINARY_DIR}/generated/builtin_migrations.cpp)
est_embed_migrations(${EST_MIGRATIONS_CPP} ${EST_MIGRATION_FILES})

add_library(est_data
    src/sqlite.cpp
    src/database.cpp
    src/migrations.cpp
    src/backup.cpp
    ${EST_MIGRATIONS_CPP})
add_library(est::data ALIAS est_data)
target_include_directories(est_data PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(est_data PUBLIC est::core PRIVATE SQLite::SQLite3)
est_set_warnings(est_data)
