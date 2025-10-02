#include <iostream>
#include "ProxyServer.h"


int main(int argc, char* argv[]){
    setlocale(LC_ALL,"Russian");
    try{
        if(argc!=2){
            std::cerr << "Usage: " << argv[0] << " <port>" << std::endl;
            std::cerr << "Example: " << argv[0] << " 8080" << std::endl;
            return 1;
        }

        short port = std::atoi(argv[1]);
        if(port <= 0 || port > 65535){
            std::cerr << "Invalid port number: " << argv[1] << std::endl;
            std::cerr << "Port must be between 1 and 65535" << std::endl;
            return 1;
        }

        boost::asio::io_context io_context;

        ProxyServer server (io_context, port);
        server.Start();

        std::cout << "=== HTTP Proxy Server ===" << std::endl;
        std::cout << "Press Ctrl+C to stop the server" << std::endl;
        std::cout << "=========================" << std::endl;

        io_context.run();

        std::cout << "Server shutdown compete" << std::endl;

    }
    catch(const std::exception& e){
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}