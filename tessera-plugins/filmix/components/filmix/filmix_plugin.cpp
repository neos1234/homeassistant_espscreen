#include "filmix_plugin.h"
#include "esphome/components/smart_display/plugin_host.h"
#include <algorithm>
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
    ui::set_text(title_, "Filmix");
    status_ = ui::text(parent_, Font::BODY, theme::MUTED);
    lv_obj_set_pos(status_, 0, ui::px(34)); lv_obj_set_size(status_, width_, ui::px(42));
    list_ = lv_obj_create(parent_);
    lv_obj_set_pos(list_, 0, ui::px(84));
    lv_obj_set_size(list_, width_, std::max(1, height_ - ui::px(88)));
    lv_obj_set_style_bg_opa(list_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list_, 0, 0);
    lv_obj_set_style_pad_all(list_, 0, 0);
    lv_obj_set_style_pad_row(list_, ui::px(6), 0);
    lv_obj_set_flex_flow(list_, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_flag(list_, LV_OBJ_FLAG_SCROLLABLE);
    if (plugin_->client().authorized()) show_catalog();
    else show_login();
  }
  void on_tick(uint32_t) override {
    auto state = plugin_->client().state();
    if (state != last_state_) {
      last_state_ = state;
      if (state == filmix::WebsiteClient::State::READY) show_catalog();
      else if (state == filmix::WebsiteClient::State::DETAIL) show_translations();
      else if (state == filmix::WebsiteClient::State::PLAYABLE) show_playlist();
    }
    const std::string message = !plugin_->client().error().empty() ? plugin_->client().error() :
        (plugin_->client().busy() ? "Связываемся с Filmix…" :
         plugin_->client().authorized() ? "Войдите в поиск или выберите раздел" : "Введите данные аккаунта");
    ui::set_text(status_, message);
  }
  bool on_back() override {
    if (plugin_->client().state() == filmix::WebsiteClient::State::DETAIL ||
        plugin_->client().state() == filmix::WebsiteClient::State::PLAYABLE) {
      plugin_->client().return_to_catalog();
      show_catalog();
      return true;
    }
    return false;
  }
 private:
  static void login_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (!self || !self->username_ || !self->password_) return;
    std::string user = lv_textarea_get_text(self->username_);
    std::string pass = lv_textarea_get_text(self->password_);
    self->plugin_->client().login(std::move(user), std::move(pass));
    lv_textarea_set_text(self->password_, "");
    lv_obj_add_state(self->login_, LV_STATE_DISABLED);
  }
  static void search_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (!self || !self->query_) return;
    const std::string query = lv_textarea_get_text(self->query_);
    if (!query.empty()) self->plugin_->client().search(query);
  }
  static void browse_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (self) self->plugin_->client().browse(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)) == 1);
  }
  static void item_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (!self) return;
    const size_t i = static_cast<size_t>(lv_obj_get_user_data(lv_event_get_target(e)) ?
      reinterpret_cast<intptr_t>(lv_obj_get_user_data(lv_event_get_target(e))) : 0);
    if (i < self->plugin_->client().results().size()) self->plugin_->client().open_item(self->plugin_->client().results()[i]);
  }
  static void translation_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (!self) return;
    const size_t i = static_cast<size_t>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(lv_event_get_target(e))));
    self->plugin_->client().select_translation(i);
  }
  static void quality_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (!self) return;
    const size_t i = static_cast<size_t>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(lv_event_get_target(e))));
    if (self->plugin_->client().select_quality(i)) self->show_receivers();
  }
  static void player_event(lv_event_t *e) {
    auto *self = static_cast<FilmixCard *>(lv_event_get_user_data(e));
    if (!self) return;
    const size_t i = static_cast<size_t>(reinterpret_cast<intptr_t>(lv_obj_get_user_data(lv_event_get_target(e))));
    if (i < self->plugin_->players().size())
      self->plugin_->play(self->plugin_->players()[i], self->plugin_->client().stream_url());
  }
  lv_obj_t *button(const char *caption, lv_event_cb_t cb, intptr_t data = 0) {
    auto *b = lv_button_create(list_);
    lv_obj_set_width(b, lv_pct(100)); lv_obj_set_height(b, ui::px(46));
    auto *label = ui::label(b, Font::BODY, theme::INK);
    ui::set_text(label, caption); lv_obj_center(label);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, this);
    lv_obj_set_user_data(b, reinterpret_cast<void *>(data));
    return b;
  }
  void clear_list() { lv_obj_clean(list_); }
  void show_login() {
    clear_list();
    username_ = lv_textarea_create(list_);
    lv_obj_set_width(username_, lv_pct(100)); lv_obj_set_height(username_, ui::px(48));
    lv_textarea_set_one_line(username_, true); lv_textarea_set_placeholder_text(username_, "Логин Filmix");
    password_ = lv_textarea_create(list_);
    lv_obj_set_width(password_, lv_pct(100)); lv_obj_set_height(password_, ui::px(48));
    lv_textarea_set_one_line(password_, true); lv_textarea_set_password_mode(password_, true);
    lv_textarea_set_placeholder_text(password_, "Пароль Filmix");
    login_ = button("Войти", login_event);
  }
  void show_catalog() {
    clear_list();
    query_ = lv_textarea_create(list_);
    lv_obj_set_width(query_, lv_pct(100)); lv_obj_set_height(query_, ui::px(48));
    lv_textarea_set_one_line(query_, true); lv_textarea_set_placeholder_text(query_, "Название фильма или сериала");
    button("Найти", search_event);
    button("Фильмы", [](lv_event_t *e) { auto *s=static_cast<FilmixCard *>(lv_event_get_user_data(e)); if(s) s->plugin_->client().browse(false); });
    button("Сериалы", [](lv_event_t *e) { auto *s=static_cast<FilmixCard *>(lv_event_get_user_data(e)); if(s) s->plugin_->client().browse(true); });
    for (size_t i=0; i<plugin_->client().results().size(); ++i) {
      auto *b=button(plugin_->client().results()[i].title.c_str(), item_event, static_cast<intptr_t>(i));
      (void)b;
    }
  }
  void show_translations() {
    clear_list();
    for (size_t i=0; i<plugin_->client().player_info().translations.size(); ++i)
      button(plugin_->client().player_info().translations[i].name.c_str(), translation_event, static_cast<intptr_t>(i));
  }
  void show_playlist() {
    clear_list();
    const auto &entries=plugin_->client().playlist();
    for (size_t i=0; i<entries.size(); ++i) {
      const auto &entry=entries[i];
      for (size_t q=0; q<entry.qualities.size(); ++q)
        button((entry.title + " · " + std::to_string(entry.qualities[q].height) + "p").c_str(),
               quality_event, static_cast<intptr_t>(q));
    }
    if (!plugin_->client().stream_url().empty()) show_receivers();
  }
  void show_receivers() {
    clear_list();
    for (size_t i=0; i<plugin_->players().size(); ++i)
      button(plugin_->players()[i].c_str(), player_event, static_cast<intptr_t>(i));
  }
  FilmixPlugin *plugin_;
  lv_obj_t *parent_{}, *title_{}, *status_{}, *list_{}, *username_{}, *password_{}, *login_{}, *query_{};
  int width_=0, height_=0;
  filmix::WebsiteClient::State last_state_=filmix::WebsiteClient::State::LOGGED_OUT;
};

void FilmixPlugin::setup() { add_card("main", [this]() { return new FilmixCard(this); }); }
void FilmixPlugin::on_ready() {
  JsonDocument request;
  request["ask"] = "get_states";
  const uint32_t re = tessera::send(this, request.as<JsonObjectConst>());
  states_requested_ = re != 0;
}
void FilmixPlugin::on_interval(uint32_t) {
  const auto before = client_.state();
  client_.poll();
  if (before != client_.state()) tessera::refresh();
}
void FilmixPlugin::on_message(JsonObjectConst message) {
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
