#include "reverse_proxy.h"
#include "backend_pool.h"
#include "http_parser.h"
#include "scheduling_policy.h"
#include <ctime>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <vector>

ReverseProxy::ReverseProxy(int port) : port_(port) {}

void ReverseProxy::addRoute(const std::string& prefix, BackendPool& pool, SchedulingPolicy& policy) {
    router_.addRoute(prefix, pool, policy);
}

void ReverseProxy::openAccessLog(const std::string& path) {
    // std::ios::app = append: new lines go at the end, old lines are kept.
    accessLog_.open(path, std::ios::app);
    if (!accessLog_.is_open()) {
        throw std::runtime_error("Cannot open access log " + path);
    }
}

void ReverseProxy::writeAccessLog(const HttpRequest& request, const std::string& response,
                                  const std::string& backend) {
    if (!accessLog_.is_open()) {
        return;  // proxy.conf has no access_log line
    }
    // A response starts like "HTTP/1.1 200 OK", so the status code is characters 9-11.
    std::string status = response.size() >= 12 ? response.substr(9, 3) : "???";
    std::time_t now = std::time(nullptr);

    // Example line: 2026-12-09 14:03:11 GET /api/id 200 127.0.0.1:9001
    accessLog_ << std::put_time(std::localtime(&now), "%Y-%m-%d %H:%M:%S") << ' '
               << request.method << ' ' << request.target << ' '
               << status << ' ' << backend << std::endl;  // endl also saves the line to disk now
}

void ReverseProxy::reply(const Socket& client, const HttpRequest& request,
                         const std::string& response, const std::string& backend) {
    writeAccessLog(request, response, backend);
    client.sendAll(response);
}

HttpRequest ReverseProxy::readRequest(const Socket& client) const {
    std::string message;
    while (message.find("\r\n\r\n") == std::string::npos) {
        std::string part = client.receive();
        if (part.empty()) {
            throw std::runtime_error("Client disconnected before sending a complete request");
        }
        message += part;
        if (message.size() > 8192) {
            throw std::runtime_error("Request exceeds the 8 KiB demo limit");
        }
    }
    return parseRequest(message);
}

std::string ReverseProxy::forwardRequest(const HttpRequest& request, const BackendServer& backend) const {
    Socket connection = Socket::connectTo(backend.getHost(), backend.getPort());
    connection.sendAll(makeBackendRequest(request, backend.getHost(), backend.getPort()));

    std::string response;
    while (true) {
        std::string part = connection.receive();
        if (part.empty()) {
            break;
        }
        response += part;
        if (response.size() > 1024 * 1024) {
            throw std::runtime_error("Backend response exceeds the 1 MiB demo limit");
        }
    }
    if (response.empty()) {
        throw std::runtime_error("Backend returned an empty response");
    }
    return response;
}

void ReverseProxy::handleClient(const Socket& client) {
    HttpRequest request;
    try {
        request = readRequest(client);
    } catch (const std::exception& error) {
        std::cerr << "Request failed: " << error.what() << '\n';
        reply(client, request, makeErrorResponse(400, "Bad Request"), "-");
        return;
    }
    if (request.method != "GET") {
        reply(client, request, makeErrorResponse(405, "Method Not Allowed"), "-");
        return;
    }

    const Route* route = router_.findRoute(request.target);
    if (route == nullptr) {
        reply(client, request, makeErrorResponse(404, "Not Found"), "-");
        return;
    }
    if (route->pool->size() == 0) {
        reply(client, request, makeErrorResponse(503, "Service Unavailable"), "-");
        return;
    }

    // Try other servers if one fails. 502 is sent only if every attempt fails.
    std::string response = makeErrorResponse(502, "Bad Gateway");
    std::string usedBackend = "-";
    std::vector<BackendServer*> failed;
    for (std::size_t attempt = 0; attempt < route->pool->size(); ++attempt) {
        BackendServer* backend = route->policy->selectBackend(*route->pool);
        backend->incrementConnections();
        try {
            response = forwardRequest(request, *backend);
            backend->decrementConnections();
            usedBackend = backend->getHost() + ':' + std::to_string(backend->getPort());
            std::cout << request.target << " -> " << backend->getHost()
                      << ':' << backend->getPort() << std::endl;
            break;
        } catch (const std::exception& error) {
            std::cerr << "Backend " << backend->getHost() << ':' << backend->getPort()
                      << " failed: " << error.what() << '\n';
            // Stays counted as busy so least connections picks a different server.
            failed.push_back(backend);
        }
    }
    for (BackendServer* backend : failed) {
        backend->decrementConnections();
    }
    reply(client, request, response, usedBackend);
}

void ReverseProxy::run() {
    Socket listener = Socket::listenOn(port_);
    std::cout << "Proxy ready at http://127.0.0.1:" << port_
              << " (GET requests only). Press Ctrl+C to stop." << std::endl;
    while (true) {
        Socket client = listener.acceptClient();
        try {
            handleClient(client);
        } catch (const std::exception& error) {
            std::cerr << "Could not reply to client: " << error.what() << '\n';
        }
    }
}
