#pragma once
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"
#include "filmix_client.h"

namespace esphome::filmix_plugin {

class FilmixPlugin : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::LATE; }
  void on_ready() override;
  void on_interval(uint32_t now_ms) override;
  void on_message(JsonObjectConst message) override;
  filmix::WebsiteClient &client() { return client_; }
  const std::vector<std::string> &players() const { return players_; }
  bool login_from_settings(const std::string &username, const std::string &password);
  bool play(const std::string &entity, const std::string &url);
  bool control(const std::string &entity, bool stop);
  bool settings(tessera::SettingsPage &page) override;
 private:
  filmix::WebsiteClient client_;
  std::vector<std::string> players_;
  bool states_requested_ = false;
  uint32_t last_states_request_ms_ = 0;
  uint32_t states_request_id_ = 0;
};

}  // namespace esphome::filmix_plugin
