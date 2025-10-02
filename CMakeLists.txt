cmake_minimum_required(VERSION 4.0)
project(http_proxy_server)

set(CMAKE_CXX_STANDARD 20)

add_executable(http_proxy_server
        main.cpp
        ProxyServer.h
        ProxyServer.cpp
        ProxySession.h
        ProxySession.cpp
)

set(BOOST_ROOT "C:/boost")
target_include_directories(http_proxy_server PRIVATE ${BOOST_ROOT})

# Пример использования
add_executable(my_app main.cpp)
target_include_directories(my_app PRIVATE ${BOOST_ROOT})

# Линковка с системными библиотеками Windows
target_link_libraries(${PROJECT_NAME} PRIVATE
        ws2_32
        mswsock
        advapi32
)

# Опции компилятора для Windows
if(WIN32)
    target_compile_definitions(${PROJECT_NAME} PRIVATE
            WIN32_LEAN_AND_MEAN
            _WIN32_WINNT=0x0601
            BOOST_ASIO_DISABLE_IOCP=1  # Отключаем IOCP для MinGW
    )
endif()

target_compile_options(${PROJECT_NAME} PRIVATE
        -Wall -Wextra -pedantic
)