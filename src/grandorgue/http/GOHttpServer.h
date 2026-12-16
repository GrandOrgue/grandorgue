/*
 * Copyright 2006 Milan Digital Audio LLC
 * Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
 * License GPL-2.0 or later
 * (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html)
 */

#ifndef GOHTTPSERVER_H
#define GOHTTPSERVER_H

#include <functional>
#include <map>
#include <memory>
#include <string>

#include <wx/string.h>

using GOHttpMainThreadInvoker = std::function<void(std::function<void()>)>;
using GOHttpEventProcessor = std::function<void()>;

/**
 * An HTTP request received by GOHttpServer.
 *
 * The path is percent-decoded and does not contain the query string.
 */
class GOHttpRequest {
private:
  std::string m_Method;
  std::string m_Path;
  std::map<std::string, std::string, std::less<>> m_Headers;
  std::string m_Body;

public:
  GOHttpRequest(
    std::string method,
    std::string path,
    std::map<std::string, std::string, std::less<>> headers,
    std::string body);

  const std::string &GetMethod() const { return m_Method; }
  const std::string &GetPath() const { return m_Path; }
  const std::string &GetBody() const { return m_Body; }

  /**
   * @param name header name in lowercase
   * @return the header value or an empty string if the header is absent
   */
  const std::string &GetHeader(const std::string &name) const;
};

/**
 * The response to be filled by a GOHttpHandler
 */
class GOHttpResponse {
private:
  int m_Status = 200;
  std::string m_ContentType = "application/json; charset=utf-8";
  std::string m_Body;

public:
  int GetStatus() const { return m_Status; }
  const std::string &GetContentType() const { return m_ContentType; }
  const std::string &GetBody() const { return m_Body; }

  void SetStatus(int status) { m_Status = status; }
  void SetBody(
    const std::string &body,
    const std::string &contentType = "application/json; charset=utf-8") {
    m_ContentType = contentType;
    m_Body = body;
  }
};

/**
 * A handler for requests whose path starts with a registered prefix.
 */
class GOHttpHandler {
public:
  virtual ~GOHttpHandler() = default;

  /**
   * Handles a request. Called on a server thread.
   * @return true if the request has been handled; false lets GOHttpServer try
   * the next shorter prefix
   */
  virtual bool HandleHttpRequest(
    const GOHttpRequest &request, GOHttpResponse &response)
    = 0;
};

/**
 * A small HTTP server with a route table by path prefix.
 *
 * Handlers are matched by the longest registered prefix. A prefix matches
 * the path itself or a path starting with it followed by '/'. The "/" prefix
 * matches every path and can be used as a fallback.
 */
class GOHttpServer {
private:
  class Impl;
  std::unique_ptr<Impl> mp_impl;

public:
  GOHttpServer();
  ~GOHttpServer();

  GOHttpServer(const GOHttpServer &) = delete;
  GOHttpServer &operator=(const GOHttpServer &) = delete;

  /**
   * Starts listening on the specified port on all interfaces
   * @return true if the server has started
   */
  bool Start(unsigned port);
  /** Stops listening and waits for the server thread to finish */
  void Stop();
  bool IsRunning() const;

  /**
   * Registers a handler for a path prefix
   * @param prefix the path prefix, starting with '/'
   * @param pHandler the handler, must stay alive until UnregisterHandler
   */
  void RegisterHandler(const wxString &prefix, GOHttpHandler *pHandler);
  void UnregisterHandler(GOHttpHandler *pHandler);

  /**
   * Sets a callback that runs tasks synchronously on the main thread.
   * When set, handlers are invoked on the main thread instead of on a server
   * thread.
   */
  void SetMainThreadInvoker(GOHttpMainThreadInvoker invoker);

  /**
   * Sets a callback that processes the pending events queued by the main
   * thread invoker. Called by Stop() on the main thread so pending requests
   * can finish before the server is destroyed.
   */
  void SetMainThreadEventProcessor(GOHttpEventProcessor processor);
};

#endif
