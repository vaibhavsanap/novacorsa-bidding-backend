cmake_minimum_required(VERSION 3.10)
project(NovaCorsaBiddingBackend)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find necessary packages
set(Boost_NO_BOOST_CMAKE ON)
find_package(Boost REQUIRED COMPONENTS json)
find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)

# MongoDB Driver
find_package(mongocxx REQUIRED)
find_package(bsoncxx REQUIRED)

# Source files
set(SOURCES
    src/main.cpp
    src/bidding/bidding_service.cpp
)

add_executable(novacorsa_bidding_backend ${SOURCES})

# Set include directories - src/ is the root for includes
target_include_directories(novacorsa_bidding_backend 
    PRIVATE 
    ${CMAKE_SOURCE_DIR}/src
    ${Boost_INCLUDE_DIRS}
)

target_link_libraries(novacorsa_bidding_backend
    PRIVATE
    Boost::json
    OpenSSL::SSL
    OpenSSL::Crypto
    Threads::Threads
    mongo::mongocxx_shared
    mongo::bsoncxx_shared
)

