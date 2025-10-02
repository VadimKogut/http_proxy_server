#ifndef HTTP_PROXY_SERVER_PROXYSERVER_H
#define HTTP_PROXY_SERVER_PROXYSERVER_H

#include <boost/asio.hpp>
#include <iostream>

#include "ProxySession.h"

using namespace boost::asio::ip;

class ProxyServer {
public:
    ProxyServer(boost::asio::io_context& context, short port);
    void Start();

private:
    boost::asio::ip::tcp::acceptor acceptor_;
    boost::asio::io_context& context_;

    void DoAccept();
};


#endif //HTTP_PROXY_SERVER_PROXYSERVER_H
