#include "ProxySession.h"

ProxySession::ProxySession(tcp::socket client_socket)
        : client_socket_(std::move(client_socket))
        , server_socket_(client_socket_.get_executor()) {

    client_buffer_.resize(8192);
    server_buffer_.resize(8192);
    target_port_ = "80";

    try {
        std::string client_ip = client_socket_.remote_endpoint().address().to_string();
        int client_port = client_socket_.remote_endpoint().port();
        std::cout << "ProxySession: Created for client " << client_ip << ":" << client_port << std::endl;
    } catch (const std::exception& e) {
        std::cout << "ProxySession: Created (client info unavailable)" << std::endl;
    }
}

void ProxySession::Start() {
    std::cout << "ProxySession: Starting session" << std::endl;
    ReadClientRequest();
}

void ProxySession::ReadClientRequest() {
    auto self = shared_from_this();

    client_socket_.async_read_some(
            boost::asio::buffer(client_buffer_),
            [this, self](boost::system::error_code ec, size_t length) {
                if (!ec) {
                    std::cout << "ProxySession: Received " << length << " bytes from client" << std::endl;
                    HandleClientData(length);
                } else {
                    // Закрываем только если это не обычное завершение соединения
                    if (ec != boost::asio::error::eof && ec != boost::asio::error::operation_aborted) {
                        std::cerr << "ProxySession: Read client error: " << ec.message() << std::endl;
                    } else {
                        std::cout << "ProxySession: Client disconnected normally" << std::endl;
                    }
                    Close();
                }
            });
}

void ProxySession::HandleClientData(size_t length) {
    std::cout << "ProxySession: Handling " << length << " bytes from client" << std::endl;

    std::string request(client_buffer_.data(), length);
    std::cout << "=== RAW REQUEST ===" << std::endl;
    std::cout << request << std::endl;
    std::cout << "=== END REQUEST ===" << std::endl;

    if (!client_request_parsed_) {
        ParseHTTPRequest(request);
        client_request_parsed_ = true;
    } else {
        if (connected_to_target_) {
            WriteToServer(request);
        }
        ReadClientRequest();
    }
}

void ProxySession::ParseHTTPRequest(const std::string& request) {
    std::cout << "ProxySession: Parsing HTTP request..." << std::endl;

    std::istringstream stream(request);
    std::string line;

    // Парсим первую строку
    if (std::getline(stream, line)) {
        std::cout << "First line: " << line << std::endl;

        std::istringstream first_line(line);
        std::string method, url, protocol;
        first_line >> method >> url >> protocol;

        // Простая логика извлечения хоста
        if (url.find("http://") == 0) {
            size_t start = 7;
            size_t end = url.find('/', start);
            if (end != std::string::npos) {
                target_host_ = url.substr(start, end - start);
            } else {
                target_host_ = url.substr(start);
            }
        }
    }

    // Ищем Host header
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        if (line.find("Host:") == 0) {
            target_host_ = line.substr(5);
            target_host_.erase(0, target_host_.find_first_not_of(" \t"));
            break;
        }

        if (line.empty()) {
            break;
        }
    }

    // Если не нашли хост, используем заглушку
    if (target_host_.empty()) {
        target_host_ = "httpbin.org";
        std::cout << "Using default host: " << target_host_ << std::endl;
    }

    std::cout << "Final target host: " << target_host_ << std::endl;
    ConnectToTargetServer();
}

void ProxySession::ConnectToTargetServer() {
    auto self = shared_from_this();

    std::cout << "ProxySession: Connecting to " << target_host_ << ":" << target_port_ << std::endl;

    // СОЗДАЕМ resolver в куче чтобы он не уничтожался раньше времени
    auto resolver_ptr = std::make_shared<tcp::resolver>(client_socket_.get_executor());

    std::cout << "ProxySession: Starting DNS resolution..." << std::endl;

    resolver_ptr->async_resolve(target_host_, target_port_,
                                [this, self, resolver_ptr](boost::system::error_code ec, tcp::resolver::results_type endpoints) {
                                    if (!ec) {
                                        std::cout << "ProxySession: DNS resolution SUCCESS!" << std::endl;
                                        std::cout << "ProxySession: Found endpoints:" << std::endl;

                                        for (const auto& endpoint : endpoints) {
                                            std::cout << "  - " << endpoint.endpoint().address().to_string()
                                                      << ":" << endpoint.endpoint().port() << std::endl;
                                        }

                                        // Используем первый endpoint
                                        auto target_endpoint = endpoints.begin();
                                        if (target_endpoint != endpoints.end()) {
                                            std::cout << "ProxySession: Connecting to "
                                                      << target_endpoint->endpoint().address().to_string() << std::endl;

                                            server_socket_.async_connect(target_endpoint->endpoint(),
                                                                         [this, self](boost::system::error_code ec) {
                                                                             if (!ec) {
                                                                                 connected_to_target_ = true;
                                                                                 std::cout << "ProxySession: Connected to target server!" << std::endl;

                                                                                 // Отправляем запрос на сервер
                                                                                 std::string request_data(client_buffer_.data(), client_buffer_.size());
                                                                                 WriteToServer(request_data);

                                                                                 // Начинаем читать ответ от сервера
                                                                                 ReadServerResponse();

                                                                                 // Продолжаем читать от клиента
                                                                                 ReadClientRequest();

                                                                             } else {
                                                                                 std::cerr << "ProxySession: Connection failed: " << ec.message() << std::endl;
                                                                                 SendErrorToClient("502 Bad Gateway", "Cannot connect to target: " + ec.message());
                                                                             }
                                                                         });
                                        } else {
                                            std::cerr << "ProxySession: No endpoints found" << std::endl;
                                            SendErrorToClient("502 Bad Gateway", "No DNS results");
                                        }
                                    } else {
                                        std::cerr << "ProxySession: DNS resolution FAILED: " << ec.message() << std::endl;
                                        std::cerr << "ProxySession: Error code: " << ec.value() << std::endl;

                                        // Попробуем использовать IP напрямую как fallback
                                        TryDirectIPFallback();
                                    }
                                });
}

void ProxySession::TryDirectIPFallback() {
    auto self = shared_from_this();

    std::cout << "ProxySession: Trying direct IP fallback..." << std::endl;

    // Попробуем известные IP адреса httpbin.org
    std::vector<std::string> known_ips = {
            "34.206.19.58",    // httpbin.org IP 1
            "34.226.180.179",  // httpbin.org IP 2
            "54.165.105.238"   // httpbin.org IP 3
    };

    for (const auto& ip : known_ips) {
        std::cout << "ProxySession: Trying IP: " << ip << std::endl;

        tcp::endpoint endpoint(boost::asio::ip::address::from_string(ip), 80);

        server_socket_.async_connect(endpoint,
                                     [this, self, ip, known_ips](boost::system::error_code ec) {
                                         if (!ec) {
                                             connected_to_target_ = true;
                                             std::cout << "ProxySession: Connected via direct IP: " << ip << std::endl;

                                             // Модифицируем Host header чтобы использовать оригинальное имя
                                             std::string modified_request = ModifyRequestForIP();
                                             WriteToServer(modified_request);
                                             ReadServerResponse();
                                             ReadClientRequest();

                                         } else {
                                             std::cerr << "ProxySession: Direct IP connection failed: " << ec.message() << std::endl;
                                             // Пробуем следующий IP или отправляем ошибку
                                             if (ip == known_ips.back()) {
                                                 SendErrorToClient("502 Bad Gateway", "All connection attempts failed");
                                             }
                                         }
                                     });

        // Ждём немного перед следующей попыткой
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        break; // На первой итерации прерываем, чтобы не создавать несколько асинхронных операций
    }
}

std::string ProxySession::ModifyRequestForIP() {
    std::string request(client_buffer_.data(), client_buffer_.size());

    // Заменяем абсолютный URL на относительный, но сохраняем Host header
    size_t method_end = request.find(' ');
    size_t url_start = method_end + 1;
    size_t url_end = request.find(' ', url_start);

    if (method_end != std::string::npos && url_end != std::string::npos) {
        std::string method = request.substr(0, method_end);
        std::string url = request.substr(url_start, url_end - url_start);

        // Если это абсолютный URL, извлекаем путь
        if (url.find("http://") == 0) {
            size_t path_start = url.find('/', 7); // после "http://"
            if (path_start != std::string::npos) {
                std::string path = url.substr(path_start);
                request.replace(url_start, url_end - url_start, path);
            }
        }
    }

    return request;
}

void ProxySession::ReadServerResponse() {
    auto self = shared_from_this();

    server_socket_.async_read_some(
            boost::asio::buffer(server_buffer_),
            [this, self](boost::system::error_code ec, size_t length) {
                if (!ec && length > 0) {
                    std::cout << "ProxySession: Received " << length << " bytes from server" << std::endl;
                    HandleServerData(length);
                } else {
                    // Если сервер закрыл соединение - это нормально, не нужно сразу закрывать клиента
                    if (ec == boost::asio::error::eof) {
                        std::cout << "ProxySession: Server closed connection" << std::endl;
                        // Закрываем только серверную часть, клиент может ещё отправлять данные
                        boost::system::error_code ignore_ec;
                        server_socket_.close(ignore_ec);
                    } else if (ec && ec != boost::asio::error::operation_aborted) {
                        std::cerr << "ProxySession: Read server error: " << ec.message() << std::endl;
                        Close();
                    }
                }
            });
}

void ProxySession::HandleServerData(size_t length) {
    std::string response_data(server_buffer_.data(), length);
    WriteToClient(response_data);
}

void ProxySession::WriteToClient(const std::string& data) {
    auto self = shared_from_this();
    auto buffer_ptr = std::make_shared<std::string>(data);

    boost::asio::async_write(client_socket_, boost::asio::buffer(*buffer_ptr),
                             [this, self, buffer_ptr](boost::system::error_code ec, size_t bytes_written) {
                                 if (!ec) {
                                     std::cout << "ProxySession: Sent " << bytes_written << " bytes to client" << std::endl;
                                     ReadServerResponse(); // Продолжаем читать от сервера
                                 } else {
                                     if (ec != boost::asio::error::operation_aborted) {
                                         std::cerr << "ProxySession: Write to client error: " << ec.message() << std::endl;
                                         Close();
                                     }
                                 }
                             });
}

void ProxySession::WriteToServer(const std::string& data) {
    auto self = shared_from_this();
    auto buffer_ptr = std::make_shared<std::string>(data);

    boost::asio::async_write(server_socket_, boost::asio::buffer(*buffer_ptr),
                             [this, self, buffer_ptr](boost::system::error_code ec, size_t bytes_written) {
                                 if (!ec) {
                                     std::cout << "ProxySession: Sent " << bytes_written << " bytes to server" << std::endl;
                                 } else {
                                     if (ec != boost::asio::error::operation_aborted) {
                                         std::cerr << "ProxySession: Write to server error: " << ec.message() << std::endl;
                                         SendErrorToClient("502 Bad Gateway", "Error communicating with target server");
                                     }
                                 }
                             });
}


void ProxySession::SendErrorToClient(const std::string& status, const std::string& message) {
    auto self = shared_from_this();

    std::string error_response =
            "HTTP/1.1 " + status + "\r\n"
                                   "Content-Type: text/plain\r\n"
                                   "Connection: close\r\n"
                                   "\r\n"
                                   "Proxy Error: " + message + "\r\n";

    auto buffer_ptr = std::make_shared<std::string>(error_response);

    boost::asio::async_write(client_socket_, boost::asio::buffer(*buffer_ptr),
                             [this, self, buffer_ptr](boost::system::error_code ec, size_t /* bytes_written */) {
                                 if (ec) {
                                     std::cerr << "ProxySession: Error sending error message to client: " << ec.message() << std::endl;
                                 }
                                 // После отправки ошибки закрываем соединение
                                 Close();
                             });
}

void ProxySession::Close() {
    std::cout << "ProxySession: Closing connections..." << std::endl;

    boost::system::error_code ec;

    if (client_socket_.is_open()) {
        client_socket_.close(ec);
    }

    if (server_socket_.is_open()) {
        server_socket_.close(ec);
    }

    std::cout << "ProxySession: Session finished" << std::endl;
}