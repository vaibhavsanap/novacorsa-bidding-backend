#include "bidding_service.hpp"
#include "mongo_db/mongodb_instance.hpp"
#include "common/config.hpp"
#include <iostream>
#include <bsoncxx/builder/basic/document.hpp>
#include <bsoncxx/builder/basic/kvp.hpp>
#include <bsoncxx/json.hpp>
#include <mongocxx/exception/exception.hpp>
#include <mongocxx/options/index.hpp>
#include <bsoncxx/oid.hpp>
#include <ctime>
#include <iomanip>
#include <sstream>

BiddingService::BiddingService() {
    // Use shared MongoDB instance (must be created only once per process)
    MongoDBInstance::getInstance();
    
    // Create a connection pool with the connection URI
    mongocxx::uri uri(Config::instance().mongo_uri);
    pool_ = std::make_unique<mongocxx::pool>(uri);
    
    // Create indexes on initialization
    createIndexes();
}

BiddingService& BiddingService::instance() {
    static BiddingService instance;
    return instance;
}

std::string BiddingService::generateFolderId() {
    // Generate a unique folder ID (similar to MongoDB ObjectId format)
    // This will be used as the folder_id for image uploads
    bsoncxx::oid oid;
    return oid.to_string();
}

void BiddingService::createIndexes() {
    try {
        auto client = pool_->acquire();
        auto db = (*client)["novacorsa"];
        auto collection = db["car_biddings"];
        
        // Create index on make and model for faster queries
        bsoncxx::builder::basic::document index_doc;
        index_doc.append(bsoncxx::builder::basic::kvp("make", 1));
        index_doc.append(bsoncxx::builder::basic::kvp("model", 1));
        
        mongocxx::options::index index_options{};
        collection.create_index(index_doc.view(), index_options);
        
        // Create index on status for filtering active biddings
        bsoncxx::builder::basic::document status_index;
        status_index.append(bsoncxx::builder::basic::kvp("status", 1));
        collection.create_index(status_index.view(), index_options);
        
        // Create index on created_at for sorting
        bsoncxx::builder::basic::document created_at_index;
        created_at_index.append(bsoncxx::builder::basic::kvp("created_at", -1));
        collection.create_index(created_at_index.view(), index_options);
        
        std::cout << "Bidding service indexes created successfully" << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Error creating indexes: " << e.what() << std::endl;
    }
}

std::string BiddingService::createCarBidding(const boost::json::object& bidding_data) {
    auto client = pool_->acquire();
    auto db = (*client)["novacorsa"];
    auto collection = db["car_biddings"];
    
    // Validate required fields
    if (!bidding_data.contains("make") || bidding_data.at("make").as_string().empty()) {
        json::object error_obj;
        error_obj["error"] = "Missing required field: make";
        return json::serialize(error_obj);
    }
    
    if (!bidding_data.contains("model") || bidding_data.at("model").as_string().empty()) {
        json::object error_obj;
        error_obj["error"] = "Missing required field: model";
        return json::serialize(error_obj);
    }
    
    if (!bidding_data.contains("expected_price")) {
        json::object error_obj;
        error_obj["error"] = "Missing required field: expected_price";
        return json::serialize(error_obj);
    }
    
    if (!bidding_data.contains("kilometers_driven")) {
        json::object error_obj;
        error_obj["error"] = "Missing required field: kilometers_driven";
        return json::serialize(error_obj);
    }
    
    if (!bidding_data.contains("ownership_details") || bidding_data.at("ownership_details").as_string().empty()) {
        json::object error_obj;
        error_obj["error"] = "Missing required field: ownership_details";
        return json::serialize(error_obj);
    }
    
    if (!bidding_data.contains("location") || bidding_data.at("location").as_string().empty()) {
        json::object error_obj;
        error_obj["error"] = "Missing required field: location";
        return json::serialize(error_obj);
    }
    
    // Extract fields
    std::string make = std::string(bidding_data.at("make").as_string());
    std::string model = std::string(bidding_data.at("model").as_string());
    double expected_price = bidding_data.at("expected_price").as_double();
    int kilometers_driven = static_cast<int>(bidding_data.at("kilometers_driven").as_int64());
    std::string ownership_details = std::string(bidding_data.at("ownership_details").as_string());
    std::string location = std::string(bidding_data.at("location").as_string());
    
    // Generate folder_id for image uploads
    std::string folder_id = generateFolderId();
    
    // Get current timestamp
    auto now = std::time(nullptr);
    std::stringstream ss;
    ss << std::put_time(std::gmtime(&now), "%Y-%m-%dT%H:%M:%SZ");
    std::string created_at = ss.str();
    
    // Create document
    bsoncxx::builder::basic::document doc;
    bsoncxx::oid oid;
    doc.append(bsoncxx::builder::basic::kvp("_id", oid));
    doc.append(bsoncxx::builder::basic::kvp("make", make));
    doc.append(bsoncxx::builder::basic::kvp("model", model));
    doc.append(bsoncxx::builder::basic::kvp("expected_price", expected_price));
    doc.append(bsoncxx::builder::basic::kvp("kilometers_driven", kilometers_driven));
    doc.append(bsoncxx::builder::basic::kvp("ownership_details", ownership_details));
    doc.append(bsoncxx::builder::basic::kvp("location", location));
    doc.append(bsoncxx::builder::basic::kvp("folder_id", folder_id));
    doc.append(bsoncxx::builder::basic::kvp("created_at", created_at));
    doc.append(bsoncxx::builder::basic::kvp("status", "active"));
    
    try {
        // Insert document
        auto result = collection.insert_one(doc.view());
        
        if (!result) {
            json::object error_obj;
            error_obj["error"] = "Failed to create bidding entry";
            return json::serialize(error_obj);
        }
        
        // Build response with bidding_id and image_upload_url
        json::object response_obj;
        response_obj["bidding_id"] = oid.to_string();
        response_obj["folder_id"] = folder_id;
        
        // Construct image upload URL pointing to main backend
        std::string image_upload_url = Config::instance().main_backend_url + "/api/images/" + folder_id;
        response_obj["image_upload_url"] = image_upload_url;
        
        // Include the created bidding data
        json::object bidding_obj;
        bidding_obj["id"] = oid.to_string();
        bidding_obj["make"] = make;
        bidding_obj["model"] = model;
        bidding_obj["expected_price"] = expected_price;
        bidding_obj["kilometers_driven"] = kilometers_driven;
        bidding_obj["ownership_details"] = ownership_details;
        bidding_obj["location"] = location;
        bidding_obj["folder_id"] = folder_id;
        bidding_obj["created_at"] = created_at;
        bidding_obj["status"] = "active";
        
        response_obj["bidding"] = bidding_obj;
        
        return json::serialize(response_obj);
        
    } catch (const std::exception& e) {
        json::object error_obj;
        error_obj["error"] = "Database error";
        error_obj["message"] = e.what();
        return json::serialize(error_obj);
    }
}

std::string BiddingService::getCarBiddings(int page, int limit, const std::optional<std::string>& status) {
    auto client = pool_->acquire();
    auto db = (*client)["novacorsa"];
    auto collection = db["car_biddings"];
    
    // Calculate skip
    int skip = (page - 1) * limit;
    
    // Build filter query
    bsoncxx::builder::basic::document filter_builder;
    
    // If status is provided, filter by status (e.g., "active", "closed", "pending")
    if (status.has_value() && !status->empty()) {
        filter_builder.append(bsoncxx::builder::basic::kvp("status", *status));
    }
    
    mongocxx::options::find opts;
    opts.skip(skip);
    opts.limit(limit);
    
    // Sort by created_at descending (newest first)
    bsoncxx::builder::basic::document sort_doc;
    sort_doc.append(bsoncxx::builder::basic::kvp("created_at", -1));
    opts.sort(sort_doc.view());
    
    auto filter_view = filter_builder.view();
    auto cursor = collection.find(filter_view, opts);
    int64_t total = collection.count_documents(filter_view);
    
    json::object result;
    json::array biddings;
    
    for (auto&& doc : cursor) {
        // Convert BSON to JSON
        std::string json_str = bsoncxx::to_json(doc);
        auto bidding_json = json::parse(json_str).as_object();
        
        // Convert _id to id for consistency
        if (bidding_json.contains("_id")) {
            try {
                // MongoDB returns _id as {"$oid": "..."}
                auto id_obj = bidding_json.at("_id").as_object();
                if (id_obj.contains("$oid")) {
                    std::string id_str = id_obj.at("$oid").as_string().c_str();
                    bidding_json["id"] = id_str;
                    bidding_json.erase("_id");
                }
            } catch (...) {
                // If _id is not in expected format, try to use it as-is or skip
            }
        }
        
        biddings.push_back(bidding_json);
    }
    
    result["data"] = biddings;
    
    // Add pagination metadata
    json::object meta;
    meta["page"] = page;
    meta["limit"] = limit;
    meta["total"] = total;
    meta["total_pages"] = (total + limit - 1) / limit;  // Ceiling division
    result["meta"] = meta;
    
    return json::serialize(result);
}

