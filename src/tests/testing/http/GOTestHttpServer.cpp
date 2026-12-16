/*
 * Copyright 2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html)
 */

#include "GOTestHttpServer.h"

#include <deque>
#include <format>
#include <future>
#include <mutex>
#include <string>
#include <thread>

#include <nlohmann/json.hpp>
#include <wx/init.h>

#include "GOTestScope.h"
#include "config/GOConfig.h"
#include "control/GOButtonCallback.h"
#include "control/GOCallbackButtonControl.h"
#include "http/GOHttpServer.h"
#include "httplib.h"
#include "midi/objects/GOMidiObjectContext.h"
#include "model/GOOrganModel.h"
#include "model/GOSwitch.h"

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
    std::format(
      "prefix should match whole path segments, got '{}'",
      res ? res->body : ""));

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

class GOTestButtonCallback : public GOButtonCallback {
public:
  unsigned m_Count = 0;

  void ButtonStateChanged(GOButtonControl *, bool newState) override {
    if (newState)
      m_Count++;
  }
};

void GOTestHttpServer::TestButtonApi() {
  static const GOMidiObjectContext context("Test", "Test");
  GOConfig config(TEST_NAME, "/nonexistent/GrandOrgueConfigHttpTest");
  GOOrganModel model(config);

  GOSwitch sw(model);

  sw.SetContext(&context);
  sw.SetName("Switch");

  GOHttpRequest getRequest("GET", "/api/Test/Switch", {}, "");
  GOHttpResponse response;

  GOAssert(sw.HandleHttpRequest(getRequest, response), "GET should be handled");
  GOAssert(response.GetStatus() == 200, "GET should return 200");

  nlohmann::json json = nlohmann::json::parse(response.GetBody());

  GOAssert(json["path"] == "Test/Switch", "path should match");
  GOAssert(json["name"] == "Switch", "name should match");
  GOAssert(json["isPushbutton"] == false, "switch is not a push button");
  GOAssert(json["isEngaged"] == false, "switch starts disengaged");

  GOHttpRequest putOn("PUT", "/api/Test/Switch", {}, R"({"isEngaged":true})");

  response = GOHttpResponse();
  GOAssert(sw.HandleHttpRequest(putOn, response), "PUT should be handled");
  json = nlohmann::json::parse(response.GetBody());
  GOAssert(json["isEngaged"] == true, "PUT true should engage");
  GOAssert(sw.IsEngaged(), "switch should be engaged");

  GOHttpRequest putOff("PUT", "/api/Test/Switch", {}, R"({"isEngaged":false})");

  response = GOHttpResponse();
  sw.HandleHttpRequest(putOff, response);
  GOAssert(!sw.IsEngaged(), "PUT false should disengage");

  GOHttpRequest badRequest("PUT", "/api/Test/Switch", {}, "{");

  response = GOHttpResponse();
  sw.HandleHttpRequest(badRequest, response);
  GOAssert(response.GetStatus() == 400, "malformed JSON should be 400");

  GOHttpRequest postRequest("POST", "/api/Test/Switch", {}, "");

  response = GOHttpResponse();
  sw.HandleHttpRequest(postRequest, response);
  GOAssert(response.GetStatus() == 405, "POST should be 405");

  GOTestButtonCallback callback;
  GOCallbackButtonControl pushButton(model, &callback, true, false);

  pushButton.SetContext(&context);
  pushButton.SetName("Push");

  GOHttpRequest pushRequest(
    "PUT", "/api/Test/Push", {}, R"({"isEngaged":true})");

  response = GOHttpResponse();
  pushButton.HandleHttpRequest(pushRequest, response);
  json = nlohmann::json::parse(response.GetBody());
  GOAssert(json["isPushbutton"] == true, "push button should be reported");
  GOAssert(callback.m_Count == 1, "PUT true should trigger a push button");
}

void GOTestHttpServer::TestStopDrainsMainThreadTasks() {
  GOHttpServer server;
  GOTestHttpHandler handler("handler");
  std::mutex queueMutex;
  std::deque<std::function<void()>> queue;

  server.RegisterHandler("/api/item", &handler);
  server.SetMainThreadInvoker([&](std::function<void()> task) {
    std::lock_guard<std::mutex> lock(queueMutex);

    queue.push_back(std::move(task));
  });
  server.SetMainThreadEventProcessor([&]() {
    std::function<void()> task;

    {
      std::lock_guard<std::mutex> lock(queueMutex);

      if (!queue.empty()) {
        task = std::move(queue.front());
        queue.pop_front();
      }
    }
    if (task)
      task();
  });
  GOAssert(server.Start(TEST_PORT), "server should start");

  auto future = std::async(std::launch::async, []() {
    httplib::Client client("127.0.0.1", TEST_PORT);

    return client.Get("/api/item");
  });
  for (unsigned i = 0; i < 500; i++) {
    {
      std::lock_guard<std::mutex> lock(queueMutex);

      if (!queue.empty())
        break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  server.Stop();

  auto result = future.get();

  GOAssert(result && result->status == 200, "pending request should finish");
  GOAssert(result->body == "handler:GET:/api/item:", "handler should respond");
}

void GOTestHttpServer::run() {
  GO_RUN_TEST(TestRoutesAndLongestPrefix())
  GO_RUN_TEST(TestUnregisterAndNotFound())
  GO_RUN_TEST(TestStartStopAndBusyPort())
  GO_RUN_TEST(TestButtonApi())
  GO_RUN_TEST(TestStopDrainsMainThreadTasks())
}
