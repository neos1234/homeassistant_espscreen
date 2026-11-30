#include "filmix_plugin.h"
#include "esphome/components/smart_display/keyboard_lvgl.h"
#include "esphome/components/smart_display/calendar_paint.h"
#include <algorithm>
#include <memory>
#include <string>
#include <utility>

namespace esphome::filmix_plugin {
namespace ui = tessera::ui;
using tessera::Font;

static Font filmix_keyboard_font(calendar_card::Face face) {
  static const Font fonts[calendar_card::FACES] = {
      Font::BODY, Font::BODY, Font::BODY_LARGE, Font::HEADLINE,
      Font::VALUE, Font::DIGITS, Font::ICON, Font::ICON};
  return fonts[face];
}
static const calendar_paint::Faces &filmix_keyboard_faces() {
  static const calendar_paint::Faces faces = [] {
    calendar_paint::Faces out{};
    for (int i = 0; i < calendar_card::FACES; ++i) out[i] = ui::font(filmix_keyboard_font(static_cast<calendar_card::Face>(i)));
    return out;
  }();
  return faces;
}
static calendar_card::Measure filmix_keyboard_measure() {
  calendar_card::Measure m;
  const auto &faces = filmix_keyboard_faces();
  for (int i = 0; i < calendar_card::FACES; ++i) m.line[i] = faces[i] ? lv_font_get_line_height(faces[i]) : 0;
  m.width = [](calendar_card::Face face, const std::string &value) { return ui::text_width(value, filmix_keyboard_font(face)); };
  m.circle = ui::px(54);
  return m;
}

class FilmixTile final : public tessera::Tile {
 public:
  explicit FilmixTile(FilmixPlugin *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    tile_ = c.tile;
    username_ = c.options["username"] | "";
    password_ = c.options["password"] | "";
    plugin_->set_credentials(username_, password_);
    auto *name = ui::label(c.parent, Font::TITLE, theme::INK);
    ui::set_text(name, plugin_->text("filmix.title"));
    lv_obj_set_width(name, c.width);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(name, LV_ALIGN_CENTER, 0, -ui::px(12));

    auto *hint = ui::label(c.parent, Font::BODY, theme::MUTED);
    ui::set_text(hint, plugin_->text("filmix.open_hint"));
    lv_obj_set_width(hint, c.width);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(hint, LV_ALIGN_CENTER, 0, ui::px(20));
  }

  void on_tap() override {
    plugin_->login_with_tile_credentials();
    tessera::open_card(plugin_->plugin_id(), "main", "", tile_);
  }

 private:
  FilmixPlugin *plugin_;
  int tile_ = -1;
  std::string username_, password_;
};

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
    keyboard_.on.changed = [this](const std::string &) { update_field_labels(); };
    keyboard_.on.send = [this](const std::string &) { keyboard_.hide(); active_field_ = ActiveField::NONE; update_field_labels(); };
    keyboard_.on.hidden = [this]() { active_field_ = ActiveField::NONE; update_field_labels(); };
    last_state_ = plugin_->client().state();
    if (plugin_->client().authorized()) show_catalog();
    else if (plugin_->has_credentials()) {
      plugin_->login_with_tile_credentials();
      show_connecting();
    } else show_login();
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
  enum class ActiveField : uint8_t { NONE, QUERY, USERNAME, PASSWORD };
  static void query_field_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (self) self->open_keyboard(ActiveField::QUERY);
  }
  static void username_field_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (self) self->open_keyboard(ActiveField::USERNAME);
  }
  static void password_field_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (self) self->open_keyboard(ActiveField::PASSWORD);
  }
  static void login_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (!self) return;
    if (self->plugin_->client().busy()) return;
    if (self->username_entry_.text.empty() || self->password_entry_.text.empty()) {
      ui::set_text(self->status_, self->plugin_->text("filmix.login_required"));
      return;
    }
    if (!self->plugin_->client().login(self->username_entry_.text, self->password_entry_.text))
      ui::set_text(self->status_, self->plugin_->text("filmix.login_required"));
    else
      ui::set_text(self->status_, self->plugin_->text("filmix.connecting"));
    self->wipe_password();
    self->update_field_labels();
  }
  static void search_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (!self) return;
    const std::string query = keyboard::typed(self->query_entry_);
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
  lv_obj_t *field_button(const char *caption, lv_event_cb_t callback, lv_obj_t **label_out) {
    auto *b = lv_obj_create(list_);
    lv_obj_set_width(b, lv_pct(100)); lv_obj_set_height(b, ui::px(46));
    lv_obj_set_y(b, (lv_obj_get_child_count(list_) - 1) * ui::px(52));
    lv_obj_set_style_bg_opa(b, LV_OPA_80, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    auto *label = ui::label(b, Font::BODY, theme::INK);
    ui::set_text(label, caption);
    lv_obj_set_pos(label, ui::px(12), 0);
    lv_obj_set_width(label, width_ - ui::px(24));
    lv_obj_center(label);
    lv_obj_add_event_cb(b, callback, LV_EVENT_CLICKED, this);
    if (label_out) *label_out = label;
    return b;
  }
  void open_keyboard(ActiveField field) {
    active_field_ = field;
    keyboard::Entry *entry = &query_entry_;
    keyboard::Spec spec;
    spec.layout = &keyboard::qwerty();
    spec.send_word = plugin_->text("filmix.done");
    spec.mask = false;
    spec.most = 256;
    if (field == ActiveField::USERNAME) {
      entry = &username_entry_; spec.hint = plugin_->text("filmix.username"); spec.most = 128;
    } else if (field == ActiveField::PASSWORD) {
      entry = &password_entry_; spec.hint = plugin_->text("filmix.password"); spec.most = 255; spec.mask = true;
    } else {
      spec.hint = plugin_->text("filmix.query"); spec.send_word = plugin_->text("filmix.search");
    }
    keyboard_.show(parent_, filmix_keyboard_measure(), filmix_keyboard_faces(), width_, height_, ui::px(82), *entry, spec);
  }
  void wipe_password() {
    if (!password_entry_.text.empty()) {
      volatile char *p = &password_entry_.text[0];
      for (size_t i = 0; i < password_entry_.text.size(); ++i) p[i] = 0;
    }
    password_entry_.text.clear(); password_entry_.at = 0;
  }
  void update_field_labels() {
    if (query_label_) ui::set_text(query_label_, query_entry_.text.empty() ? plugin_->text("filmix.query") : query_entry_.text);
    if (username_label_) ui::set_text(username_label_, username_entry_.text.empty() ? plugin_->text("filmix.username") : username_entry_.text);
    if (password_label_) ui::set_text(password_label_, password_entry_.text.empty() ? plugin_->text("filmix.password") : keyboard::shown_text(password_entry_.text, true));
  }
  void clear_list() {
    keyboard_.hide(); active_field_ = ActiveField::NONE;
    lv_obj_clean(list_); actions_.clear();
    query_label_ = nullptr; username_label_ = nullptr; password_label_ = nullptr;
  }
  void show_connecting() {
    clear_list(); selected_player_.clear();
    auto *note = ui::text(list_, Font::BODY, theme::MUTED);
    lv_obj_set_width(note, width_); ui::set_text(note, plugin_->text("filmix.connecting"));
  }
  void show_login() {
    clear_list(); selected_player_.clear();
    auto *note = ui::text(list_, Font::BODY, theme::MUTED);
    lv_obj_set_width(note, width_);
    ui::set_text(note, plugin_->text("filmix.login_hint"));
    field_button(plugin_->text("filmix.username"), username_field_event, &username_label_);
    field_button(plugin_->text("filmix.password"), password_field_event, &password_label_);
    update_field_labels();
    plain_button(plugin_->text("filmix.login"), login_event);
  }
  void show_catalog() {
    clear_list(); selected_player_.clear();
    field_button(plugin_->text("filmix.query"), query_field_event, &query_label_);
    update_field_labels();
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
  lv_obj_t *parent_{}, *title_{}, *status_{}, *list_{}, *query_label_{}, *username_label_{}, *password_label_{};
  keyboard::Entry query_entry_, username_entry_, password_entry_;
  keyboard::lvgl::Sheet keyboard_;
  ActiveField active_field_ = ActiveField::NONE;
  int width_ = 0, height_ = 0;
  size_t result_count_ = 0;
  std::string selected_player_;
  bool receivers_visible_ = false;
  filmix::WebsiteClient::State last_state_ = filmix::WebsiteClient::State::LOGGED_OUT;
  std::vector<std::unique_ptr<ActionData>> actions_;
};

void FilmixPlugin::setup() {
  add_card("main", [this]() { return new FilmixCard(this); });
  add_tile("open", [this]() { return new FilmixTile(this); });
}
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
