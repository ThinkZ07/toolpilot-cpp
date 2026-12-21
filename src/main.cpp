#include <boost/asio.hpp>
#include <exception>
#include <iostream>
#include <memory>
#include <thread>
#include "server.h"
#include "utils.h"

int main() {
    load_dotenv();
    try {
        boost::asio::io_context io;
        auto server = std::make_shared<Server>(io, 8080);

        std::cout << "========================================\n"
                  << "             LLM Integration            \n"
                  << "========================================\n\n"
                  << "Server listening on http://localhost:8080\n"
                  << std::endl;

        server->router().add_route("POST", "/chat", 
            [server](const std::optional<Request>& req) -> std::string{
                if(!req.has_value()){
                    return R"({"error":"missing request"})";
                }
                return server->handle_chat(req.value());
            });
        server->router().add_route("GET", "/help",
            [server](const std::optional<Request>& req) -> std::string{
                return server->handle_help();
            });
        server->router().add_route("GET", "/health",
            [server](const std::optional<Request>& req) -> std::string{
                return server->handle_health();
            });
        
        server->start();

        std::vector<std::thread> threads;
        for (unsigned i = 0; i < std::thread::hardware_concurrency(); ++i) {
            threads.emplace_back([&io]() { io.run(); });
        }
        
        for (auto& t : threads) {
            t.join();
        }
    }
    catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }
}
