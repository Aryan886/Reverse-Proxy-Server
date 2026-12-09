#pragma once
#include <string>
#include <vector>

// Plain data read from the config file. main turns it into proxy objects.
struct BackendAddress {
    std::string host;
    int port;
};

struct RouteConfig {
    std::string prefix;
    std::string policy;  // "round_robin" or "least_connections"
    std::vector<BackendAddress> backends;
};

struct ProxyConfig {
    int port = 8080;
    std::string accessLogPath;  // empty means no access log
    std::vector<RouteConfig> routes;
};

// Reads a file such as proxy.conf. Throws std::runtime_error naming the
// line if the file cannot be opened or a line is invalid.
ProxyConfig loadConfig(const std::string& path);
