#include "reverse_proxy.h"
#include "backend_pool.h"
#include "config_loader.h"
#include "least_connection_policy.h"
#include "round_robin_policy.h"
#include <exception>
#include <iostream>
#include <memory>
#include <vector>

std::unique_ptr<SchedulingPolicy> makePolicy(const std::string& name) {
    if (name == "least_connections") {
        return std::make_unique<LeastConnectionPolicy>();
    }
    return std::make_unique<RoundRobinPolicy>();
}

int main(int argc, char* argv[]) {
    try {
        std::string configPath = argc > 1 ? argv[1] : "proxy.conf";
        ProxyConfig config = loadConfig(configPath);

        // The router keeps pointers to these objects, so each one lives in its
        // own heap allocation that does not move when the vectors grow.
        // They are created before the proxy so they outlive it.
        std::vector<std::unique_ptr<BackendPool>> pools;
        std::vector<std::unique_ptr<SchedulingPolicy>> policies;

        ReverseProxy proxy(config.port);
        if (!config.accessLogPath.empty()) {
            proxy.openAccessLog(config.accessLogPath);
        }
        for (const RouteConfig& route : config.routes) {
            pools.push_back(std::make_unique<BackendPool>());
            for (const BackendAddress& address : route.backends) {
                pools.back()->addBackend(BackendServer(address.host, address.port));
            }
            policies.push_back(makePolicy(route.policy));
            proxy.addRoute(route.prefix, *pools.back(), *policies.back());
        }
        proxy.run();
    } catch (const std::exception& error) {
        std::cerr << "Proxy stopped: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
