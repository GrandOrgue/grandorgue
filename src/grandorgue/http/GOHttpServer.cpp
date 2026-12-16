/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html)
 */

#include "GOHttpServer.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <condition_variable>
#include <exception>
#include <map>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <wx/strconv.h>
#include <wx/string.h>

#include "httplib.h"

static const size_t MAX_PAYLOAD_LENGTH = 1024;
static const time_t REQUEST_TIMEOUT_SEC = 5;

GOHttpRequest::GOHttpRequest(
  std::string method,
  std::string path,
  std::map<std::string, std::string, std::less<>> headers,
  std::string body)
  : m_Method(std::move(method)),
    m_Path(std::move(path)),
    m_Headers(std::move(headers)),
    m_Body(std::move(body)) {}

const std::string &GOHttpRequest::GetHeader(const std::string &name) const {
  static const std::string empty;

  auto it = m_Headers.find(name);

  return it != m_Headers.end() ? it->second : empty;
}

class GOHttpServer::Impl {
private:
  struct Route {
    std::string prefix;
    GOHttpHandler *p_handler;
  };

  std::unique_ptr<httplib::Server> mp_server;
  std::thread m_Thread;
  std::atomic_bool m_IsRunning{false};
  std::atomic_bool m_IsStopping{false};
  std::atomic_uint m_ActiveRequests{0};
  GOHttpMainThreadInvoker m_MainThreadInvoker;
  GOHttpEventProcessor m_EventProcessor;
  mutable std::shared_mutex m_RoutesMutex;
  std::vector<Route> m_Routes;

  static bool isPathMatching(
    const std::string &prefix, const std::string &path) {
    bool isOk;

    if (prefix == "/")
      isOk = true;
    else if (path == prefix)
      isOk = true;
    else
      isOk = path.size() > prefix.size()
        && path.compare(0, prefix.size(), prefix) == 0
        && path[prefix.size()] == '/';
    return isOk;
  }

  static std::string normalizePrefix(const wxString &prefix) {
    std::string res = prefix.ToStdString(wxConvUTF8);

    if (res.empty() || res[0] != '/')
      res = "/" + res;
    while (res.size() > 1 && res.back() == '/')
      res.pop_back();
    return res;
  }

  void dispatchRequest(const GOHttpRequest &request, GOHttpResponse &response) {
    std::vector<Route> matching;
    bool isHandled = false;

    {
      std::shared_lock<std::shared_mutex> lock(m_RoutesMutex);

      for (const Route &route : m_Routes)
        if (isPathMatching(route.prefix, request.GetPath()))
          matching.push_back(route);
    }
    std::sort(
      matching.begin(), matching.end(), [](const Route &one, const Route &two) {
        return one.prefix.size() > two.prefix.size();
      });
    for (const Route &route : matching) {
      if (!isHandled && route.p_handler->HandleHttpRequest(request, response))
        isHandled = true;
    }
    if (!isHandled) {
      response.SetStatus(404);
      response.SetBody(
        R"({"error":{"code":"NOT_FOUND","message":"Not found"}})");
    }
  }

  class ActiveRequestGuard {
  private:
    std::atomic_uint &r_ActiveRequests;

  public:
    ActiveRequestGuard(std::atomic_uint &activeRequests)
      : r_ActiveRequests(activeRequests) {
      r_ActiveRequests.fetch_add(1);
    }
    ~ActiveRequestGuard() { r_ActiveRequests.fetch_sub(1); }
  };

  void handleRequest(const httplib::Request &req, httplib::Response &res) {
    ActiveRequestGuard guard(m_ActiveRequests);

    if (m_IsStopping.load()) {
      res.status = 503;
      res.set_header("Content-Type", "application/json; charset=utf-8");
      res.body
        = R"({"error":{"code":"STOPPING","message":"Server is stopping"}})";
    } else {
      GOHttpRequest request(
        req.method, req.path, toLowerHeaders(req.headers), req.body);
      GOHttpResponse response;

      if (m_MainThreadInvoker) {
        std::mutex mutex;
        std::condition_variable cv;
        bool isDone = false;
        std::exception_ptr error;

        m_MainThreadInvoker([&]() {
          try {
            dispatchRequest(request, response);
          } catch (...) {
            error = std::current_exception();
          }
          {
            std::lock_guard<std::mutex> lock(mutex);

            isDone = true;
          }
          cv.notify_one();
        });
        {
          std::unique_lock<std::mutex> lock(mutex);

          cv.wait(lock, [&isDone]() { return isDone; });
        }
        if (error)
          std::rethrow_exception(error);
      } else
        dispatchRequest(request, response);
      res.status = response.GetStatus();
      res.set_header("Cache-Control", "no-store");
      res.set_header("Content-Type", response.GetContentType());
      res.body = response.GetBody();
    }
  }

  static std::map<std::string, std::string, std::less<>> toLowerHeaders(
    const httplib::Headers &headers) {
    std::map<std::string, std::string, std::less<>> res;

    for (const auto &header : headers) {
      std::string key = header.first;

      for (char &c : key)
        c = tolower((unsigned char)c);
      res[key] = header.second;
    }
    return res;
  }

  void configureServer(httplib::Server &server) {
    server.set_payload_max_length(MAX_PAYLOAD_LENGTH);
    server.set_read_timeout(REQUEST_TIMEOUT_SEC);
    server.set_write_timeout(REQUEST_TIMEOUT_SEC);
    server.set_socket_options([](socket_t sock) {
#ifndef _WIN32
      // SO_REUSEADDR lets a quick restart bind again without allowing a second
      // listener on the same port like SO_REUSEPORT does
      httplib::set_socket_opt(sock, SOL_SOCKET, SO_REUSEADDR, 1);
#endif
    });

    auto handler = [this](const httplib::Request &req, httplib::Response &res) {
      handleRequest(req, res);
    };

    server.Get(".*", handler);
    server.Post(".*", handler);
    server.Put(".*", handler);
    server.Delete(".*", handler);
    server.Patch(".*", handler);
    server.set_exception_handler(
      [](const httplib::Request &, httplib::Response &res, std::exception_ptr) {
        res.status = 500;
        res.set_header("Content-Type", "application/json; charset=utf-8");
        res.body
          = R"({"error":{"code":"INTERNAL","message":"Internal error"}})";
      });
  }

public:
  bool Start(unsigned port) {
    bool isStarted = false;

    if (!m_IsRunning.load()) {
      mp_server = std::make_unique<httplib::Server>();
      configureServer(*mp_server);
      if (mp_server->bind_to_port("0.0.0.0", (int)port)) {
        m_IsRunning.store(true);
        try {
          m_Thread = std::thread([this]() {
            mp_server->listen_after_bind();
            m_IsRunning.store(false);
          });
          isStarted = true;
        } catch (const std::system_error &) {
          m_IsRunning.store(false);
          mp_server->stop();
          mp_server.reset();
        }
      } else
        mp_server.reset();
    }
    return isStarted;
  }

  void Stop() {
    if (m_Thread.joinable()) {
      m_IsStopping.store(true);
      if (mp_server)
        mp_server->stop();
      while (m_ActiveRequests.load() > 0) {
        if (m_EventProcessor)
          m_EventProcessor();
        else
          break;
        std::this_thread::yield();
      }
      m_Thread.join();
    }
    mp_server.reset();
    m_IsStopping.store(false);
    m_IsRunning.store(false);
  }

  bool IsRunning() const { return m_IsRunning.load(); }

  void RegisterHandler(const wxString &prefix, GOHttpHandler *pHandler) {
    const std::string normalized = normalizePrefix(prefix);
    bool isFound = false;

    std::unique_lock<std::shared_mutex> lock(m_RoutesMutex);

    for (Route &route : m_Routes)
      if (route.p_handler == pHandler) {
        route.prefix = normalized;
        isFound = true;
      }
    if (!isFound)
      m_Routes.push_back(Route{normalized, pHandler});
  }

  void UnregisterHandler(GOHttpHandler *pHandler) {
    std::unique_lock<std::shared_mutex> lock(m_RoutesMutex);

    m_Routes.erase(
      std::remove_if(
        m_Routes.begin(),
        m_Routes.end(),
        [pHandler](const Route &route) { return route.p_handler == pHandler; }),
      m_Routes.end());
  }

  void SetMainThreadInvoker(GOHttpMainThreadInvoker invoker) {
    m_MainThreadInvoker = std::move(invoker);
  }

  void SetMainThreadEventProcessor(GOHttpEventProcessor processor) {
    m_EventProcessor = std::move(processor);
  }
};

GOHttpServer::GOHttpServer() : mp_impl(std::make_unique<Impl>()) {}

GOHttpServer::~GOHttpServer() { Stop(); }

bool GOHttpServer::Start(unsigned port) { return mp_impl->Start(port); }

void GOHttpServer::Stop() { mp_impl->Stop(); }

bool GOHttpServer::IsRunning() const { return mp_impl->IsRunning(); }

void GOHttpServer::RegisterHandler(
  const wxString &prefix, GOHttpHandler *pHandler) {
  mp_impl->RegisterHandler(prefix, pHandler);
}

void GOHttpServer::UnregisterHandler(GOHttpHandler *pHandler) {
  mp_impl->UnregisterHandler(pHandler);
}

void GOHttpServer::SetMainThreadInvoker(GOHttpMainThreadInvoker invoker) {
  mp_impl->SetMainThreadInvoker(std::move(invoker));
}

void GOHttpServer::SetMainThreadEventProcessor(GOHttpEventProcessor processor) {
  mp_impl->SetMainThreadEventProcessor(std::move(processor));
}
