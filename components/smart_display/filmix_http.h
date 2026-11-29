#pragma once
// Panel-local HTTPS transport for the Filmix website. It never calls Home Assistant or logs headers/bodies; helpers are tested in tests/test_filmix_protocol.cpp.
#ifdef USE_ESP32
#include "esp_http_client.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace filmix {
struct HttpRequest {
  std::string url;
  std::string method = "GET";
  std::string body;
  std::string cookie;
  std::string referer;
  std::string content_type;
  std::string origin;
  std::string user_agent;
  std::string accept;
  std::string x_requested_with;
};
struct HttpResponse {
  int status = 0;
  std::vector<std::pair<std::string, std::string>> headers;
  std::string body;
  std::string error;
};

// One bounded request at a time. begin() starts a worker so DNS/TLS/HTTP never block LVGL's loop.
// take() moves the completed result to the caller; all response headers (including repeated Set-Cookie) are retained.
class HttpTransport {
 public:
  bool begin(const HttpRequest &request);
  bool busy() const;
  bool take(HttpResponse &response);

 private:
  static void task_entry(void *arg);
  static esp_err_t event_handler(esp_http_client_event_t *event);
  void run();

  HttpRequest request_;
  HttpResponse response_;
  bool ready_ = false;
  bool busy_ = false;
};
}  // namespace filmix
#endif  // USE_ESP32
