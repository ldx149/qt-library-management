cmake_minimum_required(VERSION 3.21)

project(QtLibraryManagement LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Sql Network Test)

# 测试与演示直接使用 3 号维护的正式建表脚本。
set(CATALOG_SCHEMA_FILE "${CMAKE_CURRENT_SOURCE_DIR}/db/schema.sql")
set(CATALOG_DEMO_DATA_FILE "${CMAKE_CURRENT_SOURCE_DIR}/db/demo-data.sql")

add_library(catalog_core STATIC
    src/common/session.cpp
    src/catalog/book_service.cpp
    src/catalog/book_dialog.cpp
    src/catalog/admin_catalog_page.cpp
    src/catalog/admin_loan_page.cpp
)

target_include_directories(catalog_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(catalog_core PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Sql)

add_library(accounts_core STATIC
    src/common/session.cpp
    src/accounts/account_types.cpp
    src/accounts/auth_service.cpp
    src/accounts/captcha_widget.cpp
    src/accounts/in_memory_account_repository.cpp
    src/accounts/password_hasher.cpp
    src/accounts/reader_account_service.cpp
    src/accounts/register_card.cpp
    src/accounts/registration_captcha.cpp
    src/accounts/registration_service.cpp
    src/accounts/sqlite_account_repository.cpp
    src/accounts/login_dialog.cpp
    src/accounts/reader_editor_dialog.cpp
    src/accounts/reader_management_page.cpp
    src/app/image_backdrop_widget.cpp
    src/app/library_brand_widget.cpp
)

target_include_directories(accounts_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(accounts_core
    PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Sql Qt6::Network
)

add_library(library_core STATIC
    src/app/library_database.cpp
    src/app/main_window.cpp
    src/app/reader_service_adapter.cpp
    src/catalog/admin_circulation_page.cpp
    src/circulation/circulation_service.cpp
    src/reader/booktablemodel.cpp
    src/reader/loantablemodel.cpp
    src/reader/myloanspage.cpp
    src/reader/searchbookpage.cpp
    src/reader/uinotifier.cpp
)
target_link_libraries(library_core PUBLIC accounts_core catalog_core)

add_executable(qt_library_management
    src/main.cpp
    resources.qrc
)
target_link_libraries(qt_library_management PRIVATE library_core)

enable_testing()

add_executable(tst_catalog tests/tst_catalog.cpp)
target_link_libraries(tst_catalog PRIVATE catalog_core Qt6::Test)
target_compile_definitions(tst_catalog PRIVATE CATALOG_SCHEMA_FILE="${CATALOG_SCHEMA_FILE}")
add_test(NAME catalog_service COMMAND tst_catalog)

add_executable(tst_catalog_ui tests/tst_catalog_ui.cpp)
target_link_libraries(tst_catalog_ui PRIVATE catalog_core Qt6::Test)
target_compile_definitions(tst_catalog_ui PRIVATE CATALOG_SCHEMA_FILE="${CATALOG_SCHEMA_FILE}" CATALOG_DEMO_DATA_FILE="${CATALOG_DEMO_DATA_FILE}")
add_test(NAME catalog_ui COMMAND tst_catalog_ui)

add_executable(tst_accounts tests/accounts/tst_accounts.cpp)
target_link_libraries(tst_accounts PRIVATE accounts_core Qt6::Test)
add_test(NAME accounts COMMAND tst_accounts)

# 读者端注册、资料编辑和旧库升级的无显示器界面回归。
add_executable(tst_accounts_ui tests/accounts/tst_accounts_ui.cpp resources.qrc)
target_link_libraries(tst_accounts_ui PRIVATE library_core Qt6::Test)
add_test(NAME accounts_ui COMMAND tst_accounts_ui)

add_executable(tst_library_integration tests/integration/tst_library_integration.cpp resources.qrc)
target_link_libraries(tst_library_integration PRIVATE library_core Qt6::Test)
add_test(NAME library_integration COMMAND tst_library_integration)

add_executable(tst_reader tests/tst_reader.cpp resources.qrc)
target_link_libraries(tst_reader PRIVATE library_core Qt6::Test)
add_test(NAME reader COMMAND tst_reader)

add_executable(tst_demo_catalog tests/integration/tst_demo_catalog.cpp resources.qrc)
target_link_libraries(tst_demo_catalog PRIVATE library_core Qt6::Test)
add_test(NAME demo_catalog COMMAND tst_demo_catalog)

add_executable(tst_circulation_rollback tests/circulation/tst_circulation_rollback.cpp resources.qrc)
target_link_libraries(tst_circulation_rollback PRIVATE library_core Qt6::Test)
add_test(NAME circulation_rollback COMMAND tst_circulation_rollback)

add_executable(tst_circulation_due_statistics tests/circulation/tst_circulation_due_statistics.cpp resources.qrc)
target_link_libraries(tst_circulation_due_statistics PRIVATE library_core Qt6::Test)
add_test(NAME circulation_due_statistics COMMAND tst_circulation_due_statistics)

add_executable(tst_admin_circulation tests/circulation/tst_admin_circulation.cpp resources.qrc)
target_link_libraries(tst_admin_circulation PRIVATE library_core Qt6::Test)
add_test(NAME admin_circulation COMMAND tst_admin_circulation)

foreach(test_name catalog_service catalog_ui accounts accounts_ui library_integration reader demo_catalog circulation_rollback circulation_due_statistics admin_circulation)
    set_tests_properties(${test_name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endforeach()

add_executable(catalog_demo tests/demo_app/main.cpp)
target_link_libraries(catalog_demo PRIVATE catalog_core)
target_compile_definitions(catalog_demo PRIVATE CATALOG_SCHEMA_FILE="${CATALOG_SCHEMA_FILE}" CATALOG_DEMO_DATA_FILE="${CATALOG_DEMO_DATA_FILE}")
