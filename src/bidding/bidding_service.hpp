#pragma once

#include <mongocxx/client.hpp>
#include <mongocxx/instance.hpp>
#include <mongocxx/uri.hpp>
#include <mongocxx/pool.hpp>
#include <bsoncxx/json.hpp>
#include <boost/json.hpp>
#include <string>
#include <memory>
#include <optional>

namespace json = boost::json;

struct CarBidding {
    std::string id;
    std::string make;
    std::string model;
    double expected_price;
    int kilometers_driven;
    std::string ownership_details;
    std::string location;
    std::string folder_id;  // Used for image uploads
    std::string created_at;
    std::string status;  // e.g., "active", "closed", "pending"
};

class BiddingService {
public:
    BiddingService();
    static BiddingService& instance();
    
    // Creates a new car bidding entry and returns JSON with bidding_id and image_upload_url
    std::string createCarBidding(const boost::json::object& bidding_data);
    
    // Returns a JSON string containing paginated bidding cars results
    std::string getCarBiddings(int page, int limit, const std::optional<std::string>& status = std::nullopt);

private:
    std::unique_ptr<mongocxx::pool> pool_;
    
    // Generate a unique folder_id for image uploads
    std::string generateFolderId();
    
    // Create database indexes for optimization
    void createIndexes();
};

