cmake_minimum_required(VERSION 3.21)
project(Dearline VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# 交付下限以 Qt 6.12 官方 macOS 包为准（arm64 框架 minos 14.4）。
# 不设置时 CMake 会跟随构建机 SDK（当前机器是 macOS 27），导致分发包在旧系统上直接拒启。
if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "14.4" CACHE STRING "Minimum macOS version" FORCE)
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Sql Network Test)
qt_standard_project_setup(REQUIRES 6.5)

# HTML 邮件优先用内嵌 Qt WebEngine 渲染（完整 CSS）；找不到与当前 Qt 同版本的
# WebEngine 模块时退回 Qt 富文本，保证基础 Qt 安装仍可编译。dev233 上装了
# 不同 minor 版本的 qt6-webengine 时必须避免混链。
option(DEARLINE_WEBENGINE "使用 Qt WebEngine 渲染 HTML 邮件" ON)
set(DEARLINE_HAVE_WEBENGINE OFF)
if(DEARLINE_WEBENGINE)
    find_package(Qt6 QUIET COMPONENTS WebEngineQuick)
    if(Qt6WebEngineQuick_FOUND)
        if(Qt6WebEngineQuick_VERSION VERSION_EQUAL Qt6Core_VERSION)
            set(DEARLINE_HAVE_WEBENGINE ON)
            message(STATUS "Dearline HTML renderer: Qt WebEngine ${Qt6WebEngineQuick_VERSION}")
        else()
            message(WARNING "忽略 QtWebEngine ${Qt6WebEngineQuick_VERSION}：与 QtCore ${Qt6Core_VERSION} 不同版本，退回富文本渲染")
        endif()
    else()
        message(STATUS "Dearline HTML renderer: Qt rich text（未找到 Qt WebEngine）")
    endif()
endif()

file(GLOB QML_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/qml/*.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/qml/*.js"
)

# 构建标记：git 短哈希 + 构建时间，用来区分“看起来一样”的不同构建。
execute_process(
    COMMAND git rev-parse --short HEAD
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE DEARLINE_GIT_HASH
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(NOT DEARLINE_GIT_HASH)
    set(DEARLINE_GIT_HASH "sync")
endif()
string(TIMESTAMP DEARLINE_BUILD_TIME "%m-%d %H:%M")
set(DEARLINE_BUILD_STAMP "${DEARLINE_GIT_HASH} · ${DEARLINE_BUILD_TIME}")
message(STATUS "Dearline build stamp: ${DEARLINE_BUILD_STAMP}")

option(DEARLINE_BUILD_BENCH "构建性能基准工具（不参与测试）" OFF)
option(DEARLINE_WARNINGS "为本项目目标开启编译警告" ON)

if(DEARLINE_WARNINGS)
    if(MSVC)
        add_compile_options(/W4)
    else()
        add_compile_options(-Wall -Wextra -Wpedantic)
    endif()
endif()

add_library(dearline_core STATIC
    src/core/Account.h
    src/core/Account.cpp
    src/core/Task.h
    src/core/Task.cpp
    src/core/TaskSync.h
    src/core/TaskSync.cpp
    src/core/AppLog.h
    src/core/AppLog.cpp
    src/core/MimeParser.h
    src/core/MimeParser.cpp
    src/core/TextCodec.h
    src/core/TextCodec.cpp
    src/core/ImapClient.h
    src/core/ImapClient.cpp
    src/core/MailSyncService.h
    src/core/MailSyncService.cpp
    src/core/SmtpClient.h
    src/core/SmtpClient.cpp
    src/core/OutboxService.h
    src/core/OutboxService.cpp
    src/core/MailTypes.h
    src/core/MailTypes.cpp
    src/core/MailListModel.h
    src/core/MailListModel.cpp
    src/core/MailStore.h
    src/core/MailStore.cpp
    src/core/SearchQuery.h
    src/core/SearchQuery.cpp
    src/core/SeedData.h
    src/core/SeedData.cpp
    src/core/AppController.h
    src/core/AppController.cpp
    src/core/AssistantService.h
    src/core/AssistantService.cpp
    src/agent/RuntimeInfo.h
    src/agent/RuntimeInfo.cpp
    src/agent/AgentServer.h
    src/agent/AgentServer.cpp
    src/agent/AgentClient.h
    src/agent/AgentClient.cpp
)
target_include_directories(dearline_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")

# 字符集解码兜底：Qt 没有 ICU 时（macOS 官方包就是这种）用 iconv 解 GBK/Big5 等。
find_package(Iconv)
if(Iconv_FOUND)
    target_link_libraries(dearline_core PRIVATE Iconv::Iconv)
    target_compile_definitions(dearline_core PRIVATE DEARLINE_HAVE_ICONV=1)
    message(STATUS "Dearline charset fallback: iconv")
else()
    message(STATUS "Dearline charset fallback: none（只有 UTF-8/Latin1）")
endif()
target_link_libraries(dearline_core PUBLIC Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Sql Qt6::Network)
target_compile_definitions(dearline_core PUBLIC
    DEARLINE_VERSION="${PROJECT_VERSION}"
    DEARLINE_BUILD_STAMP="${DEARLINE_BUILD_STAMP}"
)
if(DEARLINE_HAVE_WEBENGINE)
    target_compile_definitions(dearline_core PUBLIC DEARLINE_HAVE_WEBENGINE=1)
endif()

qt_add_executable(dearline src/main.cpp)
qt_add_resources(dearline "dearline_qml"
    PREFIX "/qml"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/qml"
    FILES ${QML_SOURCES}
)

if(APPLE)
    set_target_properties(dearline PROPERTIES
        MACOSX_BUNDLE TRUE
        OUTPUT_NAME "Dearline"
        MACOSX_BUNDLE_BUNDLE_NAME "Dearline"
        MACOSX_BUNDLE_GUI_IDENTIFIER "app.dearline.client"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_ICON_FILE "Dearline.icns"
    )
    set(MAC_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/Dearline.icns")
    set_source_files_properties(${MAC_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
    target_sources(dearline PRIVATE ${MAC_ICON})
    # 原生标题栏配色（Objective-C++）
    enable_language(OBJCXX)
    target_sources(dearline PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/macos/windowstyle.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/macos/windowstyle.mm"
    )
    target_link_libraries(dearline PRIVATE "-framework Cocoa")
endif()

target_link_libraries(dearline PRIVATE dearline_core Qt6::Quick Qt6::QuickControls2)
if(DEARLINE_HAVE_WEBENGINE)
    target_link_libraries(dearline PRIVATE Qt6::WebEngineQuick)
endif()

qt_add_executable(dearline-cli src/cli/main.cpp)
target_link_libraries(dearline-cli PRIVATE dearline_core)

qt_add_executable(dearline-mcp src/mcp/main.cpp)
target_link_libraries(dearline-mcp PRIVATE dearline_core)

enable_testing()
qt_add_executable(tst_core tests/tst_core.cpp)
target_link_libraries(tst_core PRIVATE dearline_core Qt6::Test)
add_test(NAME core COMMAND tst_core)

qt_add_executable(tst_search tests/tst_search.cpp)
target_link_libraries(tst_search PRIVATE dearline_core Qt6::Test)
add_test(NAME search COMMAND tst_search)

qt_add_executable(tst_transport tests/tst_transport.cpp)
target_link_libraries(tst_transport PRIVATE dearline_core Qt6::Test)
add_test(NAME transport COMMAND tst_transport)

qt_add_executable(tst_types tests/tst_types.cpp)
target_link_libraries(tst_types PRIVATE dearline_core Qt6::Test)
add_test(NAME types COMMAND tst_types)

qt_add_executable(tst_smtp tests/tst_smtp.cpp)
target_link_libraries(tst_smtp PRIVATE dearline_core Qt6::Test)
add_test(NAME smtp COMMAND tst_smtp)

qt_add_executable(tst_imap tests/tst_imap.cpp)
target_link_libraries(tst_imap PRIVATE dearline_core Qt6::Test)
add_test(NAME imap COMMAND tst_imap)

qt_add_executable(tst_mime tests/tst_mime.cpp)
target_link_libraries(tst_mime PRIVATE dearline_core Qt6::Test)
add_test(NAME mime COMMAND tst_mime)

qt_add_executable(tst_assistant tests/tst_assistant.cpp)
target_link_libraries(tst_assistant PRIVATE dearline_core Qt6::Test)
add_test(NAME assistant COMMAND tst_assistant)

# QML 冒烟测试：用离屏后端加载一遍 QML 并出图，语法/绑定错误会让应用以 2 退出。
add_test(NAME qml_load COMMAND ${CMAKE_COMMAND} -E env
    QT_QPA_PLATFORM=offscreen
    QT_QUICK_BACKEND=software
    $<TARGET_FILE:dearline>
    --data-dir ${CMAKE_CURRENT_BINARY_DIR}/qml-test-data
    --qml-dir ${CMAKE_CURRENT_SOURCE_DIR}/qml
    --size 900x700
    --screenshot ${CMAKE_CURRENT_BINARY_DIR}/qml-test.png
    --no-agent)

# UI 组件冒烟检查：关键控件必须存在，且尺寸/位置符合设计稿，
# 防止重构时把组件静默删掉（例如侧栏的写邮件按钮）。
add_test(NAME ui_check COMMAND ${CMAKE_COMMAND} -E env
    QT_QPA_PLATFORM=offscreen
    QT_QUICK_BACKEND=software
    $<TARGET_FILE:dearline>
    --data-dir ${CMAKE_CURRENT_BINARY_DIR}/ui-check-data
    --qml-dir ${CMAKE_CURRENT_SOURCE_DIR}/qml
    --size 1750x899
    --demo
    --self-check
    --no-agent)

# QML -> C++ 接口检查：QML 调用的 app./store. 方法必须真的在 C++ 里可调用，
# 否则运行时会静默 TypeError（截图脚本里很容易漏掉）。
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME qml_api COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-qml-api.py
        ${CMAKE_CURRENT_SOURCE_DIR})
    # 全部界面状态冒烟：逐个状态离屏渲染，检查退出码与 QML 运行时警告/TypeError。
    add_test(NAME ui_states COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-ui-states.py
        $<TARGET_FILE:dearline>)
    set_tests_properties(ui_states PROPERTIES TIMEOUT 300)
endif()

qt_add_executable(tst_sync tests/tst_sync.cpp)
target_link_libraries(tst_sync PRIVATE dearline_core Qt6::Test)
add_test(NAME sync COMMAND tst_sync)

if(DEARLINE_BUILD_BENCH)
    qt_add_executable(dearline-bench tools/bench_store.cpp)
    target_link_libraries(dearline-bench PRIVATE dearline_core)

    qt_add_executable(dearline-netcheck tools/netcheck.cpp)
    target_link_libraries(dearline-netcheck PRIVATE Qt6::Network)

    qt_add_executable(dearline-livecheck tools/netcheck_client.cpp)
    target_link_libraries(dearline-livecheck PRIVATE dearline_core)
endif()

if(APPLE)
    install(TARGETS dearline BUNDLE DESTINATION . RUNTIME DESTINATION bin)
    install(TARGETS dearline-cli dearline-mcp RUNTIME DESTINATION bin)
else()
    install(TARGETS dearline dearline-cli dearline-mcp RUNTIME DESTINATION bin)
endif()
