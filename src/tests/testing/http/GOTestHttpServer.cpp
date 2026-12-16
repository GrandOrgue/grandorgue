/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html)
 */

#include "GOTestHttpServer.h"

#include <format>
#include <string>

#include <wx/init.h>

#include "GOTestScope.h"
#include "http/GOHttpServer.h"
#include "httplib.h"

const std::string GOTestHttpServer::TEST_NAME = "GOTestHttpServer";

// somewhere nobody else should be listening
static const unsigned TEST_PORT = 18791;

bool GOTestHttpServer::setUp() { return GOTest::setUp() && wxInitialize(); }

bool GOTestHttpServer::tearDown() {
  wxUninitialize();
  return GOTest::tearDown();
}

class GOTestHttpHandler : public GOHttpHandler {
private:
  std::string m_Name;

public:
  GOTestHttpHandler(std::string name) : m_Name(std::move(name)) {}

  bool HandleHttpRequest(
    const GOHttpRequest &request, GOHttpResponse &response) override {
    response.SetBody(
      m_Name + ":" + request.GetMethod() + ":" + request.GetPath() + ":"
      + request.GetBody());
    return true;
  }
};

void GOTestHttpServer::TestRoutesAndLongestPrefix() {
  GOHttpServer server;
  GOTestHttpHandler root("root");
  GOTestHttpHandler api("api");
  GOTestHttpHandler test("test");

  server.RegisterHandler("/", &root);
  server.RegisterHandler("/api", &api);
  server.RegisterHandler("/api/test", &test);
  GOAssert(server.Start(TEST_PORT), "server should start");

  httplib::Client client("127.0.0.1", TEST_PORT);

  auto res = client.Get("/api/test");

  GOAssert(res && res->status == 200, "GET /api/test should succeed");
  GOAssert(
    res->body == "test:GET:/api/test:",
    std::format("unexpected body '{}'", res ? res->body : ""));

  res = client.Get("/api/test/sub");

  GOAssert(res && res->status == 200, "GET /api/test/sub should succeed");
  GOAssert(
    res->body == "test:GET:/api/test/sub:",
    std::format("unexpected body '{}'", res ? res->body : ""));

  res = client.Get("/api/testing");

  GOAssert(res && res->status == 200, "GET /api/testing should succeed");
  GOAssert(
    res->body == "api:GET:/api/testing:",
    std::format("prefix should match whole path segments, got '{}'", res ? res->body : ""));

  res = client.Get("/other");

  GOAssert(res && res->status == 200, "GET /other should use root handler");
  GOAssert(res->body == "root:GET:/other:", "root handler should respond");

  res = client.Post("/api/test", "{\"x\":1}", "application/json");

  GOAssert(res && res->status == 200, "POST /api/test should succeed");
  GOAssert(
    res->body == "test:POST:/api/test:{\"x\":1}",
    std::format("unexpected POST body '{}'", res ? res->body : ""));
}

void GOTestHttpServer::TestUnregisterAndNotFound() {
  GOHttpServer server;
  GOTestHttpHandler handler("handler");

  server.RegisterHandler("/api/item", &handler);
  GOAssert(server.Start(TEST_PORT), "server should start");

  httplib::Client client("127.0.0.1", TEST_PORT);

  auto res = client.Get("/api/item");

  GOAssert(res && res->status == 200, "registered route should respond");

  server.UnregisterHandler(&handler);
  res = client.Get("/api/item");

  GOAssert(res && res->status == 404, "unregistered route should return 404");
  GOAssert(
    res->body.find("NOT_FOUND") != std::string::npos,
    "404 should have a JSON error body");
}

void GOTestHttpServer::TestStartStopAndBusyPort() {
  GOHttpServer server;
  GOTestHttpHandler handler("handler");

  server.RegisterHandler("/", &handler);
  GOAssert(server.Start(TEST_PORT), "server should start");
  GOAssert(server.IsRunning(), "server should be running");

  GOHttpServer second;
  GOAssert(
    !second.Start(TEST_PORT), "another server should not bind the same port");

  server.Stop();
  GOAssert(!server.IsRunning(), "server should stop");

  httplib::Client client("127.0.0.1", TEST_PORT);

  GOAssert(!client.Get("/"), "nothing should listen after Stop()");
  GOAssert(server.Start(TEST_PORT), "server should be able to restart");
  server.Stop();
}

void GOTestHttpServer::run() {
  GO_RUN_TEST(TestRoutesAndLongestPrefix())
  GO_RUN_TEST(TestUnregisterAndNotFound())
  GO_RUN_TEST(TestStartStopAndBusyPort())
}
