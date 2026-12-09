#include "config_loader.h"
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

ProxyConfig loadConfig(const std::string& path) {
    // Step 1: open the file for reading.
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error("Cannot open config file " + path);
    }

    ProxyConfig config;
    std::string line;
    int lineNumber = 0;

    // Stops the program with a message that points at the wrong line.
    auto fail = [&](const std::string& message) {
        throw std::runtime_error(path + " line " + std::to_string(lineNumber) + ": " + message);
    };

    // Step 2: read the file one line at a time.
    while (std::getline(file, line)) {
        ++lineNumber;

        // Step 3: split the line into words. The first word says what the line sets.
        std::istringstream words(line);
        std::string keyword;
        if (!(words >> keyword) || keyword[0] == '#') {
            continue;  // skip blank lines and comments
        }

        if (keyword == "listen") {
            // listen 8080
            if (!(words >> config.port)) {
                fail("listen needs a port number");
            }
        } else if (keyword == "access_log") {
            // access_log access.log
            if (!(words >> config.accessLogPath)) {
                fail("access_log needs a file name");
            }
        } else if (keyword == "route") {
            // route /api round_robin 127.0.0.1:9001 127.0.0.1:9002
            RouteConfig route;
            words >> route.prefix >> route.policy;
            if (route.policy != "round_robin" && route.policy != "least_connections") {
                fail("policy must be round_robin or least_connections");
            }
            std::string address;
            while (words >> address) {
                std::size_t colon = address.find(':');
                if (colon == std::string::npos) {
                    fail("backend '" + address + "' should look like host:port");
                }
                std::string host = address.substr(0, colon);
                int port = std::atoi(address.substr(colon + 1).c_str());
                if (port < 1 || port > 65535) {
                    fail("backend '" + address + "' has an invalid port");
                }
                route.backends.push_back({host, port});
            }
            if (route.backends.empty()) {
                fail("route needs at least one backend");
            }
            config.routes.push_back(route);
        } else {
            fail("unknown setting '" + keyword + "'");
        }
    }

    // Step 4: nothing to close by hand. The ifstream closes the file
    // automatically when this function ends (RAII).
    if (config.routes.empty()) {
        throw std::runtime_error(path + " does not define any route");
    }
    return config;
}
