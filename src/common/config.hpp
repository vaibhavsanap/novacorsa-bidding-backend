#pragma once

#include <string>
#include <fstream>
#include <iostream>
#include <cstdlib>
#include <boost/json.hpp>

class Config {
public:
    std::string mongo_uri;
    std::string main_backend_url;  // URL of the main backend for image uploads

    static Config& instance() {
        static Config instance;
        return instance;
    }

    Config() {
        load();
    }

    void load() {
        // Set defaults
        mongo_uri = "mongodb://localhost:27017";
        main_backend_url = "https://localhost:8080";

        // Try loading from config.json first
        std::ifstream f("config.json");
        if (f.is_open()) {
            std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            try {
                auto j = boost::json::parse(content).as_object();
                if (j.contains("mongo_uri")) {
                    mongo_uri = j.at("mongo_uri").as_string().c_str();
                }
                if (j.contains("main_backend_url")) {
                    main_backend_url = j.at("main_backend_url").as_string().c_str();
                }
            } catch (const std::exception& e) {
                std::cerr << "Error parsing config.json: " << e.what() << std::endl;
            }
        }

        // Environment variables override config.json (useful for Docker)
        const char* env_mongo_uri = std::getenv("MONGO_URI");
        if (env_mongo_uri != nullptr) {
            mongo_uri = env_mongo_uri;
        }

        const char* env_main_backend_url = std::getenv("MAIN_BACKEND_URL");
        if (env_main_backend_url != nullptr) {
            main_backend_url = env_main_backend_url;
        }

        std::cout << "Config loaded - MongoDB URI: " << mongo_uri << ", Main Backend URL: " << main_backend_url << std::endl;
    }
};

