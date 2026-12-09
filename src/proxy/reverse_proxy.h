#pragma once
#include "http_request.h"
#include "path_router.h"
#include "socket.h"
#include <fstream>
#include <string>

class BackendServer;

class ReverseProxy {
public:
    explicit ReverseProxy(int port);
    void addRoute(const std::string& prefix, BackendPool& pool, SchedulingPolicy& policy);
    // Optional: append one line per request to this file.
    void openAccessLog(const std::string& path);
    void run();

private:
    void handleClient(const Socket& client);
    HttpRequest readRequest(const Socket& client) const;
    void reply(const Socket& client, const HttpRequest& request,
               const std::string& response, const std::string& backend);
    void writeAccessLog(const HttpRequest& request, const std::string& response,
                        const std::string& backend);
    std::string forwardRequest(const HttpRequest& request, const BackendServer& backend) const;

    int port_;
    PathRouter router_;
    std::ofstream accessLog_;
};
