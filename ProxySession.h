//
// Created by vadim on 01.10.2025.
//

#ifndef HTTP_PROXY_SERVER_PROXYSESSION_H
#define HTTP_PROXY_SERVER_PROXYSESSION_H

#include <iostream>
#include <string>
#include <vector>

#include <boost/asio.hpp>

using namespace boost::asio::ip;

class ProxySession : public std::enable_shared_from_this<ProxySession> {
public:
    explicit ProxySession(tcp::socket client_socket_);
    void Start();

private:
    tcp::socket client_socket_;
    tcp::socket server_socket_;
    std::vector<char> client_buffer_;
    std::vector<char> server_buffer_;
    std::string target_host_;
    std::string target_port_;
    bool connected_to_target_ = false;
    bool client_request_parsed_ = false;

    void Close();
    void ConnectToTargetServer();
    void HandleClientData(size_t length);
    void HandleServerData(size_t length);
    std::string ModifyRequestForIP();
    void ParseHTTPRequest(const std::string& request);
    void ReadClientRequest();
    void ReadServerResponse();
    void SendErrorToClient(const std::string& status, const std::string& message);
    void TryDirectIPFallback();
    void WriteToClient(const std::string& data);
    void WriteToServer(const std::string& data);

};

#endif //HTTP_PROXY_SERVER_PROXYSESSION_H
