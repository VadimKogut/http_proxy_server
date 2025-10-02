//
// Created by vadim on 01.10.2025.
//

#include "ProxyServer.h"

ProxyServer::ProxyServer(boost::asio::io_context &context, short port)
: acceptor_(context, tcp::endpoint(tcp::v4(),port)),
context_(context)
{
    std::cout << "Proxy server initialized on port" << port << std::endl;
    std::cout << "Listening on: " << acceptor_.local_endpoint() << std::endl;
}

void ProxyServer::Start() {
    DoAccept();

    std::cout << "Proxy server started successfully!" << std::endl;
    std::cout << "ready do accept connections..." <<std::endl;
}

void ProxyServer::DoAccept() {
    acceptor_.async_accept(
        [this](boost::system::error_code ec, tcp::socket socket){
            if(!ec){
                try{
                    std::string client_ip = socket.remote_endpoint().address().to_string();
                    int client_port = socket.remote_endpoint().port();

                    std::cout << "New client connected: " << client_ip << ":" << client_port <<std::endl;

                    auto session = std::make_shared<ProxySession>(std::move(socket));
                    session->Start();

                    std::cout << "Session created for client " << client_ip << ":" << client_port << std::endl;
                }
                catch (const std::exception& e){
                    std::cerr << "Error creating session: " << e.what() << std::endl;
                }
            }
            else{
                std::cerr << "Accept error: " << ec.message() << std::endl;
            }

            DoAccept();
        });

    std::cout << "Waiting for new connections..."<<std::endl;
}