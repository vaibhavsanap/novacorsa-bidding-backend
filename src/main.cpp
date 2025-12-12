#include <boost/beast/core.hpp>
#include "bidding/bidding_service.hpp"
#include "common/config.hpp"
#include <boost/beast/http.hpp>
#include <boost/beast/version.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/asio/dispatch.hpp>
#include <boost/asio/strand.hpp>
#include <boost/config.hpp>
#include <boost/json.hpp>
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include <boost/asio/ssl.hpp>
#include <type_traits>
#include <mutex>
#include <iomanip>
#include <ctime>
#include <optional>

namespace json = boost::json;

namespace beast = boost::beast;         // from <boost/beast.hpp>
namespace http = beast::http;           // from <boost/beast/http.hpp>
namespace net = boost::asio;            // from <boost/asio.hpp>
namespace ssl = boost::asio::ssl;       // from <boost/asio/ssl.hpp>
using tcp = boost::asio::ip::tcp;       // from <boost/asio/ip/tcp.hpp>

// Simple thread-safe file logger
class Logger {
    std::ofstream logFile;
    std::mutex mtx;

public:
    static Logger& instance() {
        static Logger instance;
        return instance;
    }

    Logger() {
        // Open log file in append mode. Docker wrapper can mount a volume to map this.
        logFile.open("server.log", std::ios::app);
        if (!logFile.is_open()) {
            std::cerr << "Failed to open server.log" << std::endl;
        }
    }

    void log(const std::string& message) {
        std::lock_guard<std::mutex> lock(mtx);
        auto t = std::time(nullptr);
        auto tm = *std::localtime(&t);
        
        if (logFile.is_open()) {
            logFile << std::put_time(&tm, "[%Y-%m-%d %H:%M:%S] ") << message << std::endl;
            logFile.flush(); // Ensure it writes immediately for debugging
        }
        // Also print to stdout for Docker logs
        std::cout << std::put_time(&tm, "[%Y-%m-%d %H:%M:%S] ") << message << std::endl;
    }
};

void log_info(const std::string& msg) {
    Logger::instance().log("[INFO] " + msg);
}

void log_error(const std::string& msg) {
    Logger::instance().log("[ERROR] " + msg);
}

// This function produces an HTTP response for the given request.
template<class Body, class Allocator, class Send>
void handle_request(
    beast::string_view doc_root,
    http::request<Body, http::basic_fields<Allocator>>&& req,
    Send&& send) {
    log_info("Handling request: " + std::string(req.method_string()) + " " + std::string(req.target()));

    // Returns a bad request response
    auto const bad_request =
    [&req](beast::string_view why)
    {
        http::response<http::string_body> res{http::status::bad_request, req.version()};
        res.set(http::field::server, BOOST_BEAST_VERSION_STRING);
        res.set(http::field::content_type, "application/json");
        res.keep_alive(req.keep_alive());
        json::object error_obj;
        error_obj["error"] = "Bad Request";
        error_obj["message"] = std::string(why);
        res.body() = json::serialize(error_obj);
        res.prepare_payload();
        return res;
    };

    // Make sure we can handle the method
    if( req.method() != http::verb::get &&
        req.method() != http::verb::head &&
        req.method() != http::verb::post &&
        req.method() != http::verb::options)
        return send(bad_request("Unknown HTTP-method"));

    // Request path must be absolute and not contain "..".
    if( req.target().empty() ||
        req.target()[0] != '/' ||
        req.target().find("..") != beast::string_view::npos)
        return send(bad_request("Illegal request-target"));

    // Health check endpoint
    if (req.target() == "/health" || req.target() == "/hello") {
        http::response<http::string_body> res{http::status::ok, req.version()};
        res.set(http::field::server, BOOST_BEAST_VERSION_STRING);
        res.set(http::field::content_type, "application/json");
        res.set(http::field::access_control_allow_origin, "*");
        res.keep_alive(req.keep_alive());
        json::object health_obj;
        health_obj["status"] = "ok";
        health_obj["service"] = "novacorsa_bidding_backend";
        res.body() = json::serialize(health_obj);
        res.prepare_payload();
        return send(std::move(res));
    }

    // CORS preflight handling
    if (req.method() == http::verb::options) {
        http::response<http::string_body> res{http::status::no_content, req.version()};
        res.set(http::field::server, BOOST_BEAST_VERSION_STRING);
        res.set(http::field::access_control_allow_origin, "*");
        res.set(http::field::access_control_allow_methods, "GET, POST, OPTIONS");
        res.set(http::field::access_control_allow_headers, "Content-Type, Authorization");
        res.set(http::field::access_control_max_age, "86400");
        res.keep_alive(req.keep_alive());
        res.prepare_payload();
        return send(std::move(res));
    }

    // Car Bidding API endpoint
    if (req.target().starts_with("/api/bidding/cars")) {
        // Handle GET request for fetching car biddings
        if (req.method() == http::verb::get) {
            try {
                // Parse query parameters
                int page = 1;
                int limit = 10;
                std::optional<std::string> status = std::nullopt;
                
                auto target = req.target();
                auto query_pos = target.find('?');
                if (query_pos != beast::string_view::npos) {
                    auto query = target.substr(query_pos + 1);
                    std::string q_str(query);
                    
                    // Parse page parameter
                    std::string p_key = "page=";
                    auto p_pos = q_str.find(p_key);
                    if (p_pos != std::string::npos) {
                        page = std::atoi(q_str.c_str() + p_pos + p_key.length());
                        if (page < 1) page = 1;
                    }
                    
                    // Parse limit parameter
                    std::string l_key = "limit=";
                    auto l_pos = q_str.find(l_key);
                    if (l_pos != std::string::npos) {
                        limit = std::atoi(q_str.c_str() + l_pos + l_key.length());
                        if (limit < 1) limit = 10;
                        if (limit > 100) limit = 100;  // Max limit
                    }
                    
                    // Parse status parameter
                    std::string s_key = "status=";
                    auto s_pos = q_str.find(s_key);
                    if (s_pos != std::string::npos) {
                        auto status_start = s_pos + s_key.length();
                        auto status_end = q_str.find('&', status_start);
                        if (status_end == std::string::npos) {
                            status_end = q_str.length();
                        }
                        std::string status_value = q_str.substr(status_start, status_end - status_start);
                        if (!status_value.empty()) {
                            status = status_value;
                        }
                    }
                }
                
                log_info("GET /api/bidding/cars - page: " + std::to_string(page) + ", limit: " + std::to_string(limit) + 
                         (status.has_value() ? ", status: " + *status : ", status: none"));
                
                std::string result = BiddingService::instance().getCarBiddings(page, limit, status);
                
                http::response<http::string_body> res{http::status::ok, req.version()};
                res.set(http::field::server, BOOST_BEAST_VERSION_STRING);
                res.set(http::field::content_type, "application/json");
                res.set(http::field::access_control_allow_origin, "*");
                res.keep_alive(req.keep_alive());
                res.body() = result;
                res.prepare_payload();
                return send(std::move(res));
            } catch (const std::exception& e) {
                log_error("Exception in GET /api/bidding/cars: " + std::string(e.what()));
                return send(bad_request(e.what()));
            } catch (...) {
                log_error("Unknown exception in GET /api/bidding/cars");
                return send(bad_request("Unknown error occurred"));
            }
        }
        
        // Handle POST request for creating a car bidding entry
        if (req.method() == http::verb::post) {
            try {
                auto json_body = json::parse(req.body()).as_object();
                std::string result = BiddingService::instance().createCarBidding(json_body);
                
                // Check if result contains error
                auto result_obj = json::parse(result).as_object();
                http::status status = http::status::created;
                if (result_obj.contains("error")) {
                    status = http::status::bad_request;
                }
                
                http::response<http::string_body> res{status, req.version()};
                res.set(http::field::server, BOOST_BEAST_VERSION_STRING);
                res.set(http::field::content_type, "application/json");
                res.set(http::field::access_control_allow_origin, "*");
                res.keep_alive(req.keep_alive());
                res.body() = result;
                res.prepare_payload();
                return send(std::move(res));
            } catch (const std::exception& e) {
                return send(bad_request(e.what()));
            }
        }
        
        // Method not allowed for other HTTP methods
        return send(bad_request("Method not allowed. Use GET to fetch car biddings or POST to create a car bidding entry."));
    }
    
    return send(bad_request("Resource not found"));
}

//------------------------------------------------------------------------------

// Report a failure
void fail(beast::error_code ec, char const* what)
{
    log_error(std::string(what) + ": " + ec.message());
}

// Handles an HTTP server connection
class session : public std::enable_shared_from_this<session>
{
    beast::ssl_stream<beast::tcp_stream> stream_;
    beast::flat_buffer buffer_;
    std::shared_ptr<std::string const> doc_root_;
    http::request<http::string_body> req_;

public:
    // Take ownership of the stream
    session(
        tcp::socket&& socket,
        ssl::context& ctx,
        std::shared_ptr<std::string const> const& doc_root)
        : stream_(std::move(socket), ctx)
        , doc_root_(doc_root)
    {
    }

    // Start the asynchronous operation
    void run()
    {
        // Set the timeout.
        beast::get_lowest_layer(stream_).expires_after(std::chrono::seconds(30));

        // Perform the SSL handshake
        stream_.async_handshake(
            ssl::stream_base::server,
            beast::bind_front_handler(
                &session::on_handshake,
                shared_from_this()));
    }

    void on_handshake(beast::error_code ec)
    {
        if(ec)
            return fail(ec, "handshake");

        do_read();
    }

    void do_read()
    {
        // Make the request empty before reading,
        // otherwise the operation behavior is undefined.
        req_ = {};

        // Set the timeout.
        beast::get_lowest_layer(stream_).expires_after(std::chrono::seconds(30));

        // Read a request
        http::async_read(stream_, buffer_, req_,
            beast::bind_front_handler(
                &session::on_read,
                shared_from_this()));
    }

    void on_read(
        beast::error_code ec,
        std::size_t bytes_transferred)
    {
        boost::ignore_unused(bytes_transferred);

        // This means they closed the connection
        if(ec == http::error::end_of_stream)
            return do_close();

        if(ec)
            return fail(ec, "read");

        // Send the response
        handle_request(*doc_root_, std::move(req_),
            [this](auto&& response)
            {
                // The lifetime of the message has to extend
                // for the duration of the async operation so
                // we use a shared_ptr to manage it.
                using response_type = typename std::decay<decltype(response)>::type;
                auto sp = std::make_shared<response_type>(std::forward<decltype(response)>(response));

                // Write the response
                http::async_write(this->stream_, *sp,
                    [sp, self = this->shared_from_this()](beast::error_code ec, std::size_t bytes)
                    {
                        self->on_write(sp->need_eof(), ec, bytes);
                    });
            });
    }

    void on_write(
        bool close,
        beast::error_code ec,
        std::size_t bytes_transferred)
    {
        boost::ignore_unused(bytes_transferred);

        if(ec)
            return fail(ec, "write");

        if(close)
        {
            // This means we close the connection
            return do_close();
        }

        // We're done with the response so delete it
        req_ = {};

        // Read another request
        do_read();
    }

    void do_close()
    {
        // Set the timeout.
        beast::get_lowest_layer(stream_).expires_after(std::chrono::seconds(30));

        // Perform the SSL shutdown
        stream_.async_shutdown(
            beast::bind_front_handler(
                &session::on_shutdown,
                shared_from_this()));
    }

    void
    on_shutdown(beast::error_code ec)
    {
        if(ec)
            return fail(ec, "shutdown");

        // At this point the connection is closed gracefully
    }
};

//------------------------------------------------------------------------------

// Accepts incoming connections and launches the sessions
class listener : public std::enable_shared_from_this<listener>
{
    net::io_context& ioc_;
    ssl::context& ctx_;
    tcp::acceptor acceptor_;
    std::shared_ptr<std::string const> doc_root_;

public:
    listener(
        net::io_context& ioc,
        ssl::context& ctx,
        tcp::endpoint endpoint,
        std::shared_ptr<std::string const> const& doc_root)
        : ioc_(ioc)
        , ctx_(ctx)
        , acceptor_(net::make_strand(ioc))
        , doc_root_(doc_root)
    {
        beast::error_code ec;

        // Open the acceptor
        acceptor_.open(endpoint.protocol(), ec);
        if(ec)
        {
            fail(ec, "open");
            return;
        }

        // Allow address reuse
        acceptor_.set_option(net::socket_base::reuse_address(true), ec);
        if(ec)
        {
            fail(ec, "set_option");
            return;
        }

        // Bind to the server address
        acceptor_.bind(endpoint, ec);
        if(ec)
        {
            fail(ec, "bind");
            return;
        }

        // Start listening for connections
        acceptor_.listen(net::socket_base::max_listen_connections, ec);
        if(ec)
        {
            fail(ec, "listen");
            return;
        }
    }

    // Start accepting incoming connections
    void run()
    {
        do_accept();
    }

private:
    void do_accept()
    {
        // The new connection gets its own strand
        acceptor_.async_accept(
            net::make_strand(ioc_),
            beast::bind_front_handler(
                &listener::on_accept,
                shared_from_this()));
    }

    void on_accept(beast::error_code ec, tcp::socket socket)
    {
        if(ec)
        {
            fail(ec, "accept");
        }
        else
        {
            // Create the session and run it
            std::make_shared<session>(
                std::move(socket),
                ctx_,
                doc_root_)->run();
        }

        // Accept another connection
        do_accept();
    }
};

//------------------------------------------------------------------------------

int main(int argc, char* argv[])
{
    try {
        auto const address = net::ip::make_address("0.0.0.0");
        auto const port = static_cast<unsigned short>(8081);  // Different port from main backend
        auto const doc_root = std::make_shared<std::string>(".");
        auto const threads = 2;

        log_info("Initializing bidding backend server...");

        // The io_context is required for all I/O
        net::io_context ioc{threads};

        // The SSL context is required, and holds certificates
        ssl::context ctx{ssl::context::tlsv12};

        // This holds the self-signed certificate used by the server
        log_info("Loading certificates...");
        ctx.use_certificate_chain_file("cert.pem");
        ctx.use_private_key_file("key.pem", ssl::context::pem);

        // Create and launch a listening port
        std::make_shared<listener>(
            ioc,
            ctx,
            tcp::endpoint{address, port},
            doc_root)->run();

        // Run the I/O service on the requested number of threads
        std::vector<std::thread> v;
        v.reserve(threads - 1);
        for(auto i = threads - 1; i > 0; --i)
            v.emplace_back(
            [&ioc]
            {
                try {
                    ioc.run();
                } catch(const std::exception& e) {
                    log_error("Exception in worker thread: " + std::string(e.what()));
                }
            });
        
        log_info("Starting Boost.Beast HTTPS bidding backend server at https://0.0.0.0:" + std::to_string(port));
        ioc.run();
    } catch (const std::exception& e) {
        log_error("Fatal exception in main: " + std::string(e.what()));
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

