// Panel-local HTTPS transport; same-origin and cookie helper coverage: tests/test_filmix_protocol.cpp.
#ifdef USE_ESP32
#include "filmix_http.h"
#include "filmix_protocol.h"

#include "esphome/components/network/util.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <mutex>

#include "esp_http_client.h"
#if CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
#include "esp_crt_bundle.h"
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace filmix {
namespace {
constexpr size_t MAX_BODY = 256 * 1024;
constexpr size_t MAX_REQUEST_BODY = 16 * 1024;
constexpr size_t MAX_REQUEST_URL = 2048;
constexpr size_t MAX_REQUEST_COOKIE = 2048;
constexpr size_t MAX_HEADERS = 48;
constexpr size_t MAX_HEADER_BYTES = 4096;
constexpr uint32_t REQUEST_TIMEOUT_MS = 15000;
std::mutex transport_mutex;
struct EventContext {
  HttpResponse *response;
  size_t header_bytes = 0;
  bool overflow = false;
};
void erase_secret(std::string &value) {
  if (!value.empty()) {
    volatile char *bytes = &value[0];
    for (size_t i = 0; i < value.size(); ++i) bytes[i] = 0;
  }
  value.clear();
}
}  // namespace

bool HttpTransport::begin(const HttpRequest &request) {
  if (request.url.rfind("https://", 0) != 0 || request.url.size() > MAX_REQUEST_URL ||
      request.body.size() > MAX_REQUEST_BODY || request.cookie.size() > MAX_REQUEST_COOKIE ||
      request.referer.size() > MAX_REQUEST_URL || request.content_type.size() > 128 || request.origin.size() > MAX_REQUEST_URL ||
      request.user_agent.size() > 256 || request.accept.size() > 256 || request.x_requested_with.size() > 64 ||
      request.url.find_first_of("\r\n") != std::string::npos ||
      (request.method != "GET" && request.method != "POST") ||
      (request.method == "GET" && !request.body.empty())) return false;
  // A session cookie is sent only to the same origin as its page/API Referer.
  if (!request.cookie.empty() &&
      (request.referer.empty() || !detail::same_origin(request.referer, request.url))) return false;
  if (request.cookie.find_first_of("\r\n") != std::string::npos ||
      request.referer.find_first_of("\r\n") != std::string::npos ||
      request.content_type.find_first_of("\r\n") != std::string::npos ||
      request.origin.find_first_of("\r\n") != std::string::npos ||
      request.user_agent.find_first_of("\r\n") != std::string::npos ||
      request.accept.find_first_of("\r\n") != std::string::npos ||
      request.x_requested_with.find_first_of("\r\n") != std::string::npos) return false;
  {
    std::lock_guard<std::mutex> guard(transport_mutex);
    if (busy_) return false;
    request_ = request;
    response_ = HttpResponse{};
    ready_ = false;
    busy_ = true;
  }
  TaskHandle_t task = nullptr;
  if (xTaskCreate(&HttpTransport::task_entry, "filmix_https", 12288, this, 4, &task) != pdPASS) {
    std::lock_guard<std::mutex> guard(transport_mutex);
    erase_secret(request_.body);
    erase_secret(request_.cookie);
    erase_secret(request_.referer);
    busy_ = false;
    response_.error = "could not start HTTPS worker";
    ready_ = true;
    return false;
  }
  return true;
}

bool HttpTransport::busy() const {
  std::lock_guard<std::mutex> guard(transport_mutex);
  return busy_;
}

bool HttpTransport::take(HttpResponse &response) {
  std::lock_guard<std::mutex> guard(transport_mutex);
  if (!ready_) return false;
  response = std::move(response_);
  response_ = HttpResponse{};
  ready_ = false;
  return true;
}

void HttpTransport::task_entry(void *arg) {
  auto *self = static_cast<HttpTransport *>(arg);
  self->run();
  vTaskDelete(nullptr);
}

esp_err_t HttpTransport::event_handler(esp_http_client_event_t *evt) {
  if (evt == nullptr || evt->user_data == nullptr) return ESP_OK;
  auto *ctx = static_cast<EventContext *>(evt->user_data);
  auto &response = *ctx->response;
  if (evt->event_id == HTTP_EVENT_ON_HEADER && evt->header_key && evt->header_value) {
    const size_t n = strlen(evt->header_key) + strlen(evt->header_value);
    if (response.headers.size() >= MAX_HEADERS || ctx->header_bytes + n > MAX_HEADER_BYTES) {
      ctx->overflow = true;
      return ESP_FAIL;
    }
    std::string name(evt->header_key);
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    response.headers.emplace_back(std::move(name), evt->header_value);
    ctx->header_bytes += n;
  } else if (evt->event_id == HTTP_EVENT_ON_DATA && evt->data && evt->data_len > 0) {
    const size_t count = static_cast<size_t>(evt->data_len);
    if (response.body.size() + count > MAX_BODY) {
      ctx->overflow = true;
      return ESP_FAIL;
    }
    response.body.append(static_cast<const char *>(evt->data), count);
  }
  return ESP_OK;
}

void HttpTransport::run() {
  HttpRequest request;
  {
    std::lock_guard<std::mutex> guard(transport_mutex);
    request = request_;
  }
  HttpResponse result;
  if (!esphome::network::is_connected()) {
    result.error = "panel is not connected to the network";
  } else {
    EventContext context{&result};
    esp_http_client_config_t config = {};
    config.url = request.url.c_str();
    config.method = request.method == "POST" ? HTTP_METHOD_POST : HTTP_METHOD_GET;
    config.timeout_ms = REQUEST_TIMEOUT_MS;
    config.disable_auto_redirect = true;
    config.max_redirection_count = 0;
    config.event_handler = &HttpTransport::event_handler;
    config.user_data = &context;
    config.buffer_size = 1024;
#if CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
    config.crt_bundle_attach = esp_crt_bundle_attach;
#endif
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == nullptr) {
      result.error = "could not initialise HTTPS client";
    } else {
      if (!request.cookie.empty())
        esp_http_client_set_header(client, "Cookie", request.cookie.c_str());
      if (!request.referer.empty())
        esp_http_client_set_header(client, "Referer", request.referer.c_str());
      if (!request.content_type.empty())
        esp_http_client_set_header(client, "Content-Type", request.content_type.c_str());
      if (!request.origin.empty()) esp_http_client_set_header(client, "Origin", request.origin.c_str());
      if (!request.user_agent.empty()) esp_http_client_set_header(client, "User-Agent", request.user_agent.c_str());
      if (!request.accept.empty()) esp_http_client_set_header(client, "Accept", request.accept.c_str());
      if (!request.x_requested_with.empty())
        esp_http_client_set_header(client, "X-Requested-With", request.x_requested_with.c_str());
      if (request.method == "POST")
        esp_http_client_set_post_field(client, request.body.data(), request.body.size());
      const esp_err_t err = esp_http_client_perform(client);
      result.status = esp_http_client_get_status_code(client);
      if (context.overflow) {
        result.error = "Filmix response exceeded the panel safety limit";
        result.body.clear();
        result.headers.clear();
      } else if (err != ESP_OK) {
        result.error = "HTTPS request failed";
        result.body.clear();
        result.headers.clear();
      }
      esp_http_client_cleanup(client);
    }
  }
  // The POST body may contain a password; erase the worker's copies before releasing the result.
  erase_secret(request.body);
  erase_secret(request.cookie);
  erase_secret(request.referer);
  {
    std::lock_guard<std::mutex> guard(transport_mutex);
    erase_secret(request_.body);
    erase_secret(request_.cookie);
    erase_secret(request_.referer);
    response_ = std::move(result);
    ready_ = true;
    busy_ = false;
  }
}
}  // namespace filmix

#endif  // USE_ESP32
