#include <gtest/gtest.h>
#include "config_loader.h"
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace {

// Writes text to a file in the temp folder and returns its path.
std::string writeTempFile(const std::string& name, const std::string& text) {
    std::filesystem::path path = std::filesystem::temp_directory_path() / name;
    std::ofstream file(path);
    file << text;
    return path.string();
}

}  // namespace

TEST(ConfigLoaderTest, ReadsListenAccessLogAndRoutes) {
    std::string path = writeTempFile("proxy_test_valid.conf",
        "# comment line\n"
        "listen 9090\n"
        "\n"
        "access_log requests.log\n"
        "route /api round_robin 127.0.0.1:9001 127.0.0.1:9002  # two servers\n"
        "route /static least_connections localhost:9003\n");

    ProxyConfig config = loadConfig(path);
    EXPECT_EQ(config.port, 9090);
    EXPECT_EQ(config.accessLogPath, "requests.log");
    ASSERT_EQ(config.routes.size(), 2u);

    EXPECT_EQ(config.routes[0].prefix, "/api");
    EXPECT_EQ(config.routes[0].policy, "round_robin");
    ASSERT_EQ(config.routes[0].backends.size(), 2u);
    EXPECT_EQ(config.routes[0].backends[1].host, "127.0.0.1");
    EXPECT_EQ(config.routes[0].backends[1].port, 9002);

    EXPECT_EQ(config.routes[1].policy, "least_connections");
    EXPECT_EQ(config.routes[1].backends[0].host, "localhost");
    EXPECT_EQ(config.routes[1].backends[0].port, 9003);
}

TEST(ConfigLoaderTest, UsesDefaultsWhenOptionalSettingsAreMissing) {
    std::string path = writeTempFile("proxy_test_defaults.conf",
        "route /api round_robin 127.0.0.1:9001\r\n");  // Windows line ending
    ProxyConfig config = loadConfig(path);
    EXPECT_EQ(config.port, 8080);
    EXPECT_TRUE(config.accessLogPath.empty());
    ASSERT_EQ(config.routes.size(), 1u);
    EXPECT_EQ(config.routes[0].backends[0].port, 9001);
}

TEST(ConfigLoaderTest, ThrowsWhenFileIsMissing) {
    EXPECT_THROW(loadConfig("this_file_does_not_exist.conf"), std::runtime_error);
}

TEST(ConfigLoaderTest, ReportsTheLineNumberOfABadLine) {
    std::string path = writeTempFile("proxy_test_bad_line.conf",
        "listen 8080\n"
        "route /api round_robin 127.0.0.1:99999\n");
    try {
        loadConfig(path);
        FAIL() << "Expected a runtime_error";
    } catch (const std::runtime_error& error) {
        EXPECT_NE(std::string(error.what()).find("line 2"), std::string::npos) << error.what();
    }
}

TEST(ConfigLoaderTest, RejectsInvalidSettings) {
    const char* badFiles[] = {
        "listen 8080\n",                                    // no routes
        "listen\nroute /api round_robin 127.0.0.1:9001\n",  // listen without port
        "listen 80x\nroute /api round_robin 127.0.0.1:9001\n",
        "listen 8080 9090\nroute /api round_robin 127.0.0.1:9001\n",
        "route /api round_robin\n",                         // no backends
        "route /api random 127.0.0.1:9001\n",               // unknown policy
        "route /api round_robin 127.0.0.1\n",               // missing port
        "route /api round_robin :9001\n",                   // missing host
        "timeout 5\nroute /api round_robin 127.0.0.1:9001\n",
    };
    for (const char* text : badFiles) {
        std::string path = writeTempFile("proxy_test_invalid.conf", text);
        EXPECT_THROW(loadConfig(path), std::runtime_error) << text;
    }
}
