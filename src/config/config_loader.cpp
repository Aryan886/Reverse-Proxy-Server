#include "config_loader.h"
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace {

int parsePort(const std::string& text) {
    std::size_t used = 0;
    int port = 0;
    try {
        port = std::stoi(text, &used);
    } catch (const std::exception&) {
        throw std::runtime_error("'" + text + "' is not a port number");
    }
    if (used != text.size() || port < 1 || port > 65535) {
        throw std::runtime_error("'" + text + "' is not a port between 1 and 65535");
    }
    return port;
}

BackendAddress parseAddress(const std::string& text) {
    std::size_t colon = text.rfind(':');
    if (colon == std::string::npos || colon == 0) {
        throw std::runtime_error("'" + text + "' should look like host:port");
    }
    return {text.substr(0, colon), parsePort(text.substr(colon + 1))};
}

// Handles one non-empty line. Each line starts with a keyword.
void parseLine(const std::string& line, ProxyConfig& config) {
    std::istringstream words(line);
    std::string keyword;
    words >> keyword;

    if (keyword == "listen") {
        std::string port;
        if (!(words >> port)) {
            throw std::runtime_error("listen needs a port");
        }
        config.port = parsePort(port);
    } else if (keyword == "access_log") {
        if (!(words >> config.accessLogPath)) {
            throw std::runtime_error("access_log needs a file path");
        }
    } else if (keyword == "route") {
        RouteConfig route;
        if (!(words >> route.prefix >> route.policy)) {
            throw std::runtime_error("route needs a prefix, a policy and at least one backend");
        }
        if (route.policy != "round_robin" && route.policy != "least_connections") {
            throw std::runtime_error("unknown policy '" + route.policy + "'");
        }
        std::string address;
        while (words >> address) {
            route.backends.push_back(parseAddress(address));
        }
        if (route.backends.empty()) {
            throw std::runtime_error("route " + route.prefix + " has no backends");
        }
        config.routes.push_back(route);
        return;  // the loop above already read every remaining word
    } else {
        throw std::runtime_error("unknown setting '" + keyword + "'");
    }

    std::string extra;
    if (words >> extra) {
        throw std::runtime_error("unexpected '" + extra + "' after " + keyword);
    }
}

}  

ProxyConfig loadConfig(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error("Cannot open config file " + path);
    }

    ProxyConfig config;
    std::string line;
    int lineNumber = 0;
    while (std::getline(file, line)) {
        ++lineNumber;
        std::size_t comment = line.find('#');
        if (comment != std::string::npos) {
            line.erase(comment);
        }
        if (line.find_first_not_of(" \t\r") == std::string::npos) {
            continue;  // blank or comment-only line
        }
        try {
            parseLine(line, config);
        } catch (const std::exception& error) {
            throw std::runtime_error(path + " line " + std::to_string(lineNumber) + ": " + error.what());
        }
    }

    if (config.routes.empty()) {
        throw std::runtime_error(path + " does not define any route");
    }
    return config;
}
