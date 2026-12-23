#include <boost/asio.hpp>
#include <exception>
#include <iostream>
#include <memory>
#include <algorithm>
#include <thread>
#include "server.h"
#include "utils.h"

int main() {
    load_dotenv();
    try {
        boost::asio::io_context io;
        auto server = std::make_shared<Server>(io, 8080);

        std::cout << "========================================\n"
                  << "             ThinkZ Project             \n"
                  << "========================================\n\n"
                  << "Server listening on http://localhost:8080\n"
                  << std::endl;

        server->router().add_route("POST", "/chat",
            [server](const Request& req) -> boost::asio::awaitable<Response> {
                co_return co_await server->handle_chat(req);
            });
        server->router().add_route("GET", "/help",
            [server](const Request&) -> boost::asio::awaitable<Response> {
                co_return server->handle_help();
            });
        server->router().add_route("GET", "/health",
            [server](const Request&) -> boost::asio::awaitable<Response> {
                co_return server->handle_health();
            });
        
        server->start();

        unsigned thread_count = std::max(1u, std::thread::hardware_concurrency());
        std::vector<std::thread> threads;
        threads.reserve(thread_count);
        for (unsigned i = 0; i < thread_count; ++i) {
            threads.emplace_back([&io](){
                try{
                    io.run();
                }catch(std::exception& e){
                    std::cerr << "io_context worker error: " << e.what() << "\n";
                }
            });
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
