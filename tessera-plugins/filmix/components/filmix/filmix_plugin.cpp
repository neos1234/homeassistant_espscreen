#include "filmix_plugin.h"
#include <algorithm>
#include <memory>
#include <string>
#include <utility>

namespace esphome::filmix_plugin {
namespace ui = tessera::ui;
using tessera::Font;

class FilmixCard final : public tessera::Card {
 public:
  explicit FilmixCard(FilmixPlugin *plugin) : plugin_(plugin) {}
  void open(const tessera::CardContext &c) override {
    parent_ = c.parent; width_ = c.width; height_ = c.height;
    title_ = ui::label(parent_, Font::TITLE, theme::INK);
    lv_obj_set_pos(title_, 0, 0); lv_obj_set_width(title_, width_);
    ui::set_text(title_, plugin_->text("filmix.title"));
    status_ = ui::text(parent_, Font::BODY, theme::MUTED);
    lv_obj_set_pos(status_, 0, ui::px(34)); lv_obj_set_size(status_, width_, ui::px(42));
    list_ = lv_obj_create(parent_);
    lv_obj_set_pos(list_, 0, ui::px(82));
    lv_obj_set_size(list_, width_, std::max(1, height_ - ui::px(86)));
    lv_obj_set_style_bg_opa(list_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list_, 0, 0);
    lv_obj_set_style_pad_all(list_, 0, 0);
    lv_obj_add_flag(list_, LV_OBJ_FLAG_SCROLLABLE);
    keyboard_ = lv_keyboard_create(parent_);
    lv_obj_set_size(keyboard_, width_, ui::px(220));
    lv_obj_align(keyboard_, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_flag(keyboard_, LV_OBJ_FLAG_HIDDEN);
    last_state_ = plugin_->client().state();
    if (plugin_->client().authorized()) show_catalog();
    else show_login();
  }
  void on_tick(uint32_t) override {
    const auto state = plugin_->client().state();
    const size_t count = plugin_->client().results().size();
    if (state != last_state_) {
      last_state_ = state;
      if (state == filmix::WebsiteClient::State::READY) show_catalog();
      else if (state == filmix::WebsiteClient::State::DETAIL) show_translations();
      else if (state == filmix::WebsiteClient::State::PLAYABLE) show_playlist();
    } else if (state == filmix::WebsiteClient::State::READY && count != result_count_) {
      show_catalog();
    }
    result_count_ = count;
    if (state == filmix::WebsiteClient::State::ERROR && login_) lv_obj_clear_state(login_, LV_STATE_DISABLED);
    const std::string message = !plugin_->client().error().empty() ? plugin_->client().error() :
        (plugin_->client().busy() ? plugin_->text("filmix.connecting") :
         plugin_->client().authorized() ? plugin_->text("filmix.catalog_hint") : plugin_->text("filmix.login_hint"));
    ui::set_text(status_, message);
  }
  bool on_back() override {
    const auto state = plugin_->client().state();
    if (state == filmix::WebsiteClient::State::PLAYABLE && receivers_visible_) {
      show_playlist();
      return true;
    }
    if (state == filmix::WebsiteClient::State::DETAIL || state == filmix::WebsiteClient::State::PLAYABLE) {
      plugin_->client().return_to_catalog();
      show_catalog();
      return true;
    }
    return false;
  }

 private:
  struct ActionData { FilmixCard *card; size_t index; };
  static ActionData *action_data(lv_event_t *e) {
    return static_cast<ActionData *>(lv_event_get_user_data(e));
  }
  static void focus_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (!self || !self->keyboard_) return;
    lv_keyboard_set_textarea(self->keyboard_, static_cast<lv_obj_t *>(lv_event_get_target(e)));
    lv_obj_remove_flag(self->keyboard_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(self->keyboard_);
  }
  static void login_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (!self || !self->username_ || !self->password_) return;
    std::string user = lv_textarea_get_text(self->username_);
    std::string pass = lv_textarea_get_text(self->password_);
    lv_obj_add_flag(self->keyboard_, LV_OBJ_FLAG_HIDDEN);
    self->plugin_->client().login(std::move(user), std::move(pass));
    lv_textarea_set_text(self->password_, "");
    if (self->login_) lv_obj_add_state(self->login_, LV_STATE_DISABLED);
  }
  static void search_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (!self || !self->query_) return;
    lv_obj_add_flag(self->keyboard_, LV_OBJ_FLAG_HIDDEN);
    const std::string query = lv_textarea_get_text(self->query_);
    if (!query.empty()) self->plugin_->client().search(query);
  }
  static void browse_films_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (self) self->plugin_->client().browse(false);
  }
  static void browse_series_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (self) self->plugin_->client().browse(true);
  }
  static void item_event(lv_event_t *e) {
    auto *d = action_data(e);
    if (d && d->index < d->card->plugin_->client().results().size())
      d->card->plugin_->client().open_item(d->card->plugin_->client().results()[d->index]);
  }
  static void translation_event(lv_event_t *e) {
    auto *d = action_data(e);
    if (d) d->card->plugin_->client().select_translation(d->index);
  }
  static void entry_event(lv_event_t *e) {
    auto *d = action_data(e);
    if (d) { d->card->plugin_->client().select_entry(d->index); d->card->show_playlist(); }
  }
  static void quality_event(lv_event_t *e) {
    auto *d = action_data(e);
    if (d && d->card->plugin_->client().select_quality(d->index)) d->card->show_receivers();
  }
  static void player_event(lv_event_t *e) {
    auto *d = action_data(e);
    if (!d || d->index >= d->card->plugin_->players().size()) return;
    auto *self = d->card;
    self->selected_player_ = self->plugin_->players()[d->index];
    const bool sent = self->plugin_->play(self->selected_player_, self->plugin_->client().stream_url());
    ui::set_text(self->status_, sent ? self->plugin_->text("filmix.command_sent") : self->plugin_->text("filmix.play_failed"));
    self->show_receivers();
  }
  static void pause_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (self && !self->selected_player_.empty()) self->plugin_->control(self->selected_player_, false);
  }
  static void stop_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (self && !self->selected_player_.empty()) self->plugin_->control(self->selected_player_, true);
  }
  lv_obj_t *button(const char *caption, lv_event_cb_t callback, size_t index = 0) {
    auto *b = lv_obj_create(list_);
    lv_obj_set_width(b, lv_pct(100)); lv_obj_set_height(b, ui::px(46));
    lv_obj_set_y(b, (lv_obj_get_child_count(list_) - 1) * ui::px(52));
    lv_obj_set_style_bg_opa(b, LV_OPA_80, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    auto *label = ui::label(b, Font::BODY, theme::INK);
    ui::set_text(label, caption); lv_obj_center(label);
    auto data = std::make_unique<ActionData>();
    data->card = this; data->index = index;
    lv_obj_add_event_cb(b, callback, LV_EVENT_CLICKED, data.get());
    actions_.push_back(std::move(data));
    return b;
  }
  lv_obj_t *plain_button(const char *caption, lv_event_cb_t callback) {
    auto *b = lv_obj_create(list_);
    lv_obj_set_width(b, lv_pct(100)); lv_obj_set_height(b, ui::px(46));
    lv_obj_set_y(b, (lv_obj_get_child_count(list_) - 1) * ui::px(52));
    lv_obj_set_style_bg_opa(b, LV_OPA_80, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    auto *label = ui::label(b, Font::BODY, theme::INK);
    ui::set_text(label, caption); lv_obj_center(label);
    lv_obj_add_event_cb(b, callback, LV_EVENT_CLICKED, this);
    return b;
  }
  void clear_list() { lv_obj_clean(list_); actions_.clear(); username_ = nullptr; password_ = nullptr; login_ = nullptr; query_ = nullptr; }
  void show_login() {
    clear_list(); selected_player_.clear();
    username_ = lv_textarea_create(list_);
    lv_obj_set_width(username_, lv_pct(100)); lv_obj_set_height(username_, ui::px(48));
    lv_textarea_set_one_line(username_, true); lv_textarea_set_placeholder_text(username_, plugin_->text("filmix.username"));
    lv_obj_add_event_cb(username_, focus_event, LV_EVENT_FOCUSED, this);
    password_ = lv_textarea_create(list_);
    lv_obj_set_width(password_, lv_pct(100)); lv_obj_set_height(password_, ui::px(48));
    lv_textarea_set_one_line(password_, true); lv_textarea_set_password_mode(password_, true);
    lv_textarea_set_placeholder_text(password_, plugin_->text("filmix.password"));
    lv_obj_add_event_cb(password_, focus_event, LV_EVENT_FOCUSED, this);
    login_ = plain_button(plugin_->text("filmix.sign_in"), login_event);
  }
  void show_catalog() {
    clear_list(); selected_player_.clear();
    query_ = lv_textarea_create(list_);
    lv_obj_set_width(query_, lv_pct(100)); lv_obj_set_height(query_, ui::px(48));
    lv_textarea_set_one_line(query_, true); lv_textarea_set_placeholder_text(query_, plugin_->text("filmix.query"));
    lv_obj_add_event_cb(query_, focus_event, LV_EVENT_FOCUSED, this);
    plain_button(plugin_->text("filmix.search"), search_event);
    plain_button(plugin_->text("filmix.films"), browse_films_event);
    plain_button(plugin_->text("filmix.series"), browse_series_event);
    for (size_t i = 0; i < plugin_->client().results().size(); ++i)
      button(plugin_->client().results()[i].title.c_str(), item_event, i);
  }
  void show_translations() {
    clear_list();
    const auto &items = plugin_->client().player_info().translations;
    for (size_t i = 0; i < items.size(); ++i) button(items[i].name.c_str(), translation_event, i);
  }
  void show_playlist() {
    receivers_visible_ = false;
    clear_list();
    const auto &entries = plugin_->client().playlist();
    if (entries.size() > 1 || plugin_->client().selected_item().series) {
      for (size_t i = 0; i < entries.size(); ++i) button(entries[i].title.c_str(), entry_event, i);
    }
    const size_t selected = plugin_->client().selected_entry();
    if (selected < entries.size()) {
      const auto &qualities = entries[selected].qualities;
      for (size_t i = 0; i < qualities.size(); ++i)
        button((std::to_string(qualities[i].height) + "p").c_str(), quality_event, i);
    }
  }
  void show_receivers() {
    receivers_visible_ = true;
    clear_list();
    if (plugin_->players().empty()) {
      auto *note = ui::text(list_, Font::BODY, theme::MUTED);
      lv_obj_set_width(note, width_); ui::set_text(note, plugin_->text("filmix.no_players"));
      return;
    }
    for (size_t i = 0; i < plugin_->players().size(); ++i)
      button(plugin_->players()[i].c_str(), player_event, i);
    if (!selected_player_.empty()) {
      plain_button(plugin_->text("filmix.pause"), pause_event);
      plain_button(plugin_->text("filmix.stop"), stop_event);
    }
  }
  FilmixPlugin *plugin_;
  lv_obj_t *parent_{}, *title_{}, *status_{}, *list_{}, *username_{}, *password_{}, *login_{}, *query_{}, *keyboard_{};
  int width_ = 0, height_ = 0;
  size_t result_count_ = 0;
  std::string selected_player_;
  bool receivers_visible_ = false;
  filmix::WebsiteClient::State last_state_ = filmix::WebsiteClient::State::LOGGED_OUT;
  std::vector<std::unique_ptr<ActionData>> actions_;
};

void FilmixPlugin::setup() { add_card("main", [this]() { return new FilmixCard(this); }); }
bool FilmixPlugin::settings(tessera::SettingsPage &page) {
  page.card(text("filmix.settings_open"), "\U000F0214", "main");
  return true;
}
void FilmixPlugin::on_ready() { on_interval(0); }
void FilmixPlugin::on_interval(uint32_t now_ms) {
  const auto before = client_.state();
  const size_t old_results = client_.results().size();
  client_.poll();
  if (!states_requested_ && (last_states_request_ms_ == 0 || now_ms - last_states_request_ms_ >= 30000)) {
    JsonDocument request;
    request["ask"] = "get_states";
    states_request_id_ = tessera::send(this, request.as<JsonObjectConst>());
    states_requested_ = states_request_id_ != 0;
    last_states_request_ms_ = now_ms == 0 ? 1 : now_ms;
  }
  if (before != client_.state() || old_results != client_.results().size()) tessera::refresh();
}
void FilmixPlugin::on_message(JsonObjectConst message) {
  if ((message["re"] | 0u) != states_request_id_) return;
  states_requested_ = false;
  if (!(message["ok"] | false)) return;
  JsonArrayConst states = message["result"].as<JsonArrayConst>();
  players_.clear();
  for (JsonObjectConst item : states) {
    const std::string entity = item["entity_id"] | "";
    if (entity.rfind("media_player.", 0) != 0) continue;
    if (std::string(item["state"] | "") == "unavailable") continue;
    players_.push_back(entity);
  }
  std::sort(players_.begin(), players_.end());
  tessera::refresh();
}
bool FilmixPlugin::play(const std::string &entity, const std::string &url) {
  if (url.empty()) return false;
  JsonDocument fields;
  fields["media_content_id"] = url;
  fields["media_content_type"] = "video";
  return tessera::action("media_player.play_media", entity, fields.as<JsonVariantConst>());
}
bool FilmixPlugin::control(const std::string &entity, bool stop) {
  return tessera::action(stop ? "media_player.media_stop" : "media_player.media_play_pause", entity);
}

}  // namespace esphome::filmix_plugin
