#pragma once

#include <mongocxx/instance.hpp>

// Shared MongoDB instance manager
// MongoDB C++ driver only allows one instance per process
class MongoDBInstance {
public:
    static mongocxx::instance& getInstance() {
        static mongocxx::instance instance;
        return instance;
    }
    
private:
    MongoDBInstance() = delete;
};

