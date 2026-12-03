set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(FetchContent)
find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 Core Network)

if(CMAKE_BUILD_TYPE MATCHES Release)
    add_compile_definitions(QT_NO_DEBUG_OUTPUT)
endif()

add_compile_definitions(USE_ANDROID_KEYSTORE)
add_compile_options(-Wall -Wextra -Werror)

if (NOT ANDROID AND NOT CMAKE_BUILD_TYPE MATCHES RelWithDebInfo)
    if (ENABLE_ASAN)
        add_compile_options(-fsanitize=address)
        add_compile_options(-fno-omit-frame-pointer)
        add_link_options(-fsanitize=address)
    endif()

    if (ENABLE_TEST_COVERAGE)
        add_compile_options(-fprofile-arcs -ftest-coverage)
        add_link_options(-fprofile-arcs -ftest-coverage)
    endif()
endif()

include_directories(lexicon)

qt_add_qml_module(libatproto
    VERSION 6.20
    URI atproto.lib
    IMPORT_PATH .
    SOURCES
        client.h
        client.cpp
        tlds.h
        xjson.h
        xjson.cpp
        xrpc_client.h
        xrpc_client.cpp
        lexicon/app_bsky_actor.h
        lexicon/app_bsky_actor.cpp
        lexicon/com_atproto_server.h
        lexicon/com_atproto_server.cpp
        lexicon/app_bsky_feed.h
        lexicon/app_bsky_feed.cpp
        lexicon/lexicon.h
        lexicon/lexicon.cpp
        lexicon/app_bsky_richtext.h
        lexicon/app_bsky_richtext.cpp
        lexicon/app_bsky_embed.h
        lexicon/app_bsky_embed.cpp
        lexicon/com_atproto_label.h
        lexicon/com_atproto_label.cpp
        lexicon/com_atproto_repo.h
        lexicon/com_atproto_repo.cpp
        lexicon/app_bsky_graph.h
        lexicon/app_bsky_graph.cpp
        lexicon/com_atproto_identity.h
        lexicon/com_atproto_identity.cpp
        tlds.cpp
        at_uri.h
        at_uri.cpp
        post_master.h
        post_master.cpp
        lexicon/app_bsky_notification.h
        lexicon/app_bsky_notification.cpp
        graph_master.h
        graph_master.cpp
        user_preferences.h
        user_preferences.cpp
        at_regex.h
        at_regex.cpp
        presence.h
        lexicon/com_atproto_moderation.h
        lexicon/com_atproto_moderation.cpp
        profile_master.h
        profile_master.cpp
        lexicon/app_bsky_unspecced.h
        lexicon/app_bsky_unspecced.cpp
        rich_text_master.h
        rich_text_master.cpp
        lexicon/app_bsky_graph_include.h
        SOURCES qml_utils.h
        SOURCES lexicon/app_bsky_labeler.h
        SOURCES lexicon/app_bsky_labeler.cpp
        SOURCES lexicon/plc_directory.h
        SOURCES lexicon/plc_directory.cpp
        SOURCES plc_directory_client.h
        SOURCES plc_directory_client.cpp
        SOURCES lexicon/chat_bsky_actor.h
        SOURCES lexicon/chat_bsky_actor.cpp
        SOURCES lexicon/chat_bsky_convo.h
        SOURCES lexicon/chat_bsky_convo.cpp
        SOURCES chat_master.h
        SOURCES chat_master.cpp
        SOURCES lexicon/app_bsky_video.h
        SOURCES lexicon/app_bsky_video.cpp
        SOURCES lexicon/app_bsky_feed_include.h
        SOURCES identity_resolver.h
        SOURCES identity_resolver.cpp
        SOURCES lexicon/app_bsky_embed_include.h
        SOURCES xrpc_network_thread.h
        SOURCES xrpc_network_thread.cpp
        SOURCES scoped_handle.h
        SOURCES scoped_handle.cpp
        SOURCES time_monitor.h
        SOURCES time_monitor.cpp
        SOURCES notification_master.h
        SOURCES notification_master.cpp
        SOURCES lexicon/app_bsky_notification_include.h
        SOURCES lexicon/app_bsky_bookmark.h
        SOURCES lexicon/app_bsky_bookmark.cpp
        SOURCES repo_master.h
        SOURCES repo_master.cpp
        SOURCES lexicon/app_bsky_draft.h
        SOURCES lexicon/app_bsky_draft.cpp
        SOURCES json_web_key.h
        SOURCES json_web_key.cpp
        SOURCES oauth.h
        SOURCES oauth.cpp
        SOURCES network_client.h
        SOURCES network_utils.h
        SOURCES network_utils.cpp
        SOURCES lexicon/chat_bsky_group.h
        SOURCES lexicon/chat_bsky_group.cpp
        SOURCES lexicon/chat_bsky_group_include.h
        SOURCES lexicon/chat_bsky_embed.h
        SOURCES lexicon/chat_bsky_embed.cpp
        SOURCES lexicon/chat_bsky_notification.h
        SOURCES lexicon/chat_bsky_notification.cpp
        SOURCES file_slice.h
        SOURCES file_slice.cpp
        SOURCES video_master.h
        SOURCES video_master.cpp
        SOURCES string_enum.h
        SOURCES lexicon/com_atproto_admin.h
        SOURCES lexicon/com_atproto_admin.cpp
        SOURCES lexicon/tools_ozone_inbox.h
        SOURCES lexicon/tools_ozone_inbox.cpp
        SOURCES
        SOURCES
        SOURCES client_callbacks.h
        SOURCES function_utils.h
)

if (ANDROID)
    FetchContent_Declare(
      android_openssl
      DOWNLOAD_EXTRACT_TIMESTAMP true
      URL      https://github.com/KDAB/android_openssl/archive/refs/heads/master.zip
#      URL_HASH MD5=c97d6ad774fab16be63b0ab40f78d945 #optional
    )
    FetchContent_MakeAvailable(android_openssl)
    include(${android_openssl_SOURCE_DIR}/android_openssl.cmake)

    # Add OpenSSL headers
    target_include_directories(libatproto PRIVATE
       ${android_openssl_SOURCE_DIR}/ssl_3/${ANDROID_ABI}/include
    )

    add_android_openssl_libraries(libatproto)
else()
    if (ENABLE_TEST_COVERAGE)
        set(COVERAGE_LIB -lgcov)
    endif()

    set(SSL_LIB -lssl -lcrypto)
endif()

target_link_libraries(libatproto PRIVATE
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Core
    Qt6::Network
    ${SSL_LIB}
    ${COVERAGE_LIB}
)

target_include_directories(libatproto INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
