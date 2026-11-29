#pragma once
// Native Filmix login and catalogue screen for the JC4880P443; all Filmix HTTP stays on this panel.
#ifdef USE_ESP32
#include "filmix_client.h"
#include "screen_hooks.h"
#include "theme.h"
#include "lvgl.h"

#include <string>

namespace filmix_screen {
inline filmix::WebsiteClient client;
inline const lv_font_t *font = nullptr;
inline lv_obj_t *root = nullptr, *username = nullptr, *password = nullptr, *query = nullptr;
inline lv_obj_t *keyboard = nullptr, *status = nullptr, *results = nullptr;
inline bool search_pending = false;\ninline bool keyboard_russian = true;
inline lv_obj_t *language_button = nullptr;
inline const char *RU_KEYMAP[] = {
  "й","ц","у","к","е","н","г","ш","щ","з","х","ъ",LV_SYMBOL_BACKSPACE,"\n",
  "ф","ы","в","а","п","р","о","л","д","ж","э",LV_SYMBOL_NEW_LINE,"\n",
  "я","ч","с","м","и","т","ь","б","ю",",",".","?","\n",
  LV_SYMBOL_CLOSE," "," "," ",LV_SYMBOL_OK,nullptr
};
inline const lv_buttonmatrix_ctrl_t RU_KEYCTRL[] = {
  4,4,4,4,4,4,4,4,4,4,4,4,6,
  4,4,4,4,4,4,4,4,4,4,4,6,
  4,4,4,4,4,4,4,4,4,4,4,4,
  2,4,6,4,2
};
inline void toggle_language(lv_event_t *) {
  keyboard_russian = !keyboard_russian;
  if (keyboard) lv_keyboard_set_mode(keyboard, keyboard_russian ? LV_KEYBOARD_MODE_USER_1 : LV_KEYBOARD_MODE_TEXT_LOWER);
  if (language_button) lv_label_set_text(lv_obj_get_child(language_button, 0), keyboard_russian ? "EN" : "RU");
}

inline filmix::WebsiteClient::State last_state = filmix::WebsiteClient::State::LOGGED_OUT;
inline size_t last_result_count = 0;

inline lv_obj_t *label(lv_obj_t *parent, const char *value, int x, int y, int width, int height) {
  auto *o = lv_label_create(parent);
  lv_label_set_text(o, value);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, width, height);
  lv_obj_set_style_text_color(o, theme::color(theme::INK), 0);
  if (font) lv_obj_set_style_text_font(o, font, 0);

  lv_label_set_long_mode(o, LV_LABEL_LONG_DOT);
  return o;
}
inline lv_obj_t *button(lv_obj_t *parent, const char *caption, int x, int y, int width, int height,
                        lv_event_cb_t callback) {
  auto *b = lv_button_create(parent);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, width, height);
  lv_obj_set_style_bg_color(b, theme::color(theme::ACCENT), 0);
  lv_obj_add_event_cb(b, callback, LV_EVENT_CLICKED, nullptr);
  auto *t = lv_label_create(b);
  if (font) lv_obj_set_style_text_font(t, font, 0);
  lv_label_set_text(t, caption);
  lv_obj_center(t);
  return b;
}
inline void hide_keyboard() {
  if (keyboard) lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
  if (language_button) lv_obj_add_flag(language_button, LV_OBJ_FLAG_HIDDEN);
}
inline void show_keyboard(lv_event_t *event) {
  if (!keyboard) return;
  auto *target = lv_event_get_target(event);
  const bool is_query = target == query;
  keyboard_russian = is_query;
  lv_keyboard_set_mode(keyboard, is_query ? LV_KEYBOARD_MODE_USER_1 : LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_keyboard_set_textarea(keyboard, target == password ? password : target == username ? username : query);
  if (language_button) {
    if (is_query) {
      lv_label_set_text(lv_obj_get_child(language_button, 0), "EN");
      lv_obj_remove_flag(language_button, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_add_flag(language_button, LV_OBJ_FLAG_HIDDEN);
    }
  }
  lv_obj_remove_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(keyboard);
  if (is_query && language_button) lv_obj_move_foreground(language_button);
}
inline void clear_page() {
  if (root) { lv_obj_delete(root); root = nullptr; }
  username = password = query = keyboard = status = results = language_button = nullptr;
}
inline void make_root() {
  if (root) clear_page();
  auto *display = lv_display_get_default();
  const int w = lv_display_get_horizontal_resolution(display);
  const int h = lv_display_get_vertical_resolution(display);
  root = lv_obj_create(lv_screen_active());
  lv_obj_remove_style_all(root);
  lv_obj_set_size(root, w, h);
  lv_obj_set_pos(root, 0, 0);
  lv_obj_set_style_bg_color(root, theme::color(theme::PAGE), 0);
  lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
  lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);
}
inline void render_login();
inline void render_catalog();
inline void login_clicked(lv_event_t *) {
  if (!username || !password) return;
  std::string user = lv_textarea_get_text(username);
  std::string pass = lv_textarea_get_text(password);
  hide_keyboard();
  const bool started = client.login(std::move(user), std::move(pass));
  lv_textarea_set_text(password, "");
  if (!started) {
    if (status) lv_label_set_text(status, "Не удалось начать вход");
    return;
  }
  if (status) lv_label_set_text(status, "Подключение к Filmix…");
}
inline void browse_clicked(lv_event_t *event) {
  const bool series = reinterpret_cast<intptr_t>(lv_event_get_user_data(event)) != 0;
  hide_keyboard();
  if (client.browse(series) && status) lv_label_set_text(status, series ? "Загружаем сериалы…" : "Загружаем фильмы…");
}
inline lv_obj_t *category_button(lv_obj_t *parent, const char *caption, int x, int y, int width, bool series) {
  auto *b = lv_button_create(parent);
  lv_obj_set_pos(b, x, y); lv_obj_set_size(b, width, 42);
  lv_obj_set_style_bg_color(b, theme::color(theme::ACCENT), 0);
  lv_obj_add_event_cb(b, browse_clicked, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(series ? 1 : 0)));
  auto *t = lv_label_create(b); lv_label_set_text(t, caption); lv_obj_center(t); return b;
}
inline void search_clicked(lv_event_t *) {
  if (!query) return;
  hide_keyboard();
  const std::string text = lv_textarea_get_text(query);
  if (!client.search(text)) {
    if (status) lv_label_set_text(status, "Введите запрос или проверьте сессию");
    return;
  }
  search_pending = true;
  if (status) lv_label_set_text(status, "Ищем на Filmix…");
}
inline void close_clicked(lv_event_t *) { clear_page(); }
inline void logout_clicked(lv_event_t *) {
  client.logout();
  search_pending = false;
  render_login();
}
inline void render_login() {
  make_root();
  const int w = lv_display_get_horizontal_resolution(lv_display_get_default());
  label(root, "Filmix", 20, 18, w - 120, 42);
  button(root, "×", w - 72, 12, 52, 44, close_clicked);
  label(root, "Вход в аккаунт", 20, 62, w - 40, 28);
  username = lv_textarea_create(root);
  lv_obj_set_pos(username, 20, 112);
  lv_obj_set_size(username, w - 40, 52);
  lv_textarea_set_one_line(username, true);
  if (font) lv_obj_set_style_text_font(username, font, LV_PART_MAIN);
  lv_textarea_set_placeholder_text(username, "Логин Filmix");
  lv_obj_add_event_cb(username, show_keyboard, LV_EVENT_FOCUSED, nullptr);
  password = lv_textarea_create(root);
  lv_obj_set_pos(password, 20, 174);
  lv_obj_set_size(password, w - 40, 52);
  lv_textarea_set_one_line(password, true);
  if (font) lv_obj_set_style_text_font(password, font, LV_PART_MAIN);
  lv_textarea_set_password_mode(password, true);
  lv_textarea_set_placeholder_text(password, "Пароль Filmix");
  lv_obj_add_event_cb(password, show_keyboard, LV_EVENT_FOCUSED, nullptr);
  button(root, "Войти", 20, 242, w - 40, 54, login_clicked);
  status = label(root, "Пароль используется только для входа и не сохраняется", 20, 310, w - 40, 60);
  keyboard = lv_keyboard_create(root);
  lv_obj_set_size(keyboard, w, 270);
  lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
  lv_keyboard_set_mode(keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
  if (font) lv_obj_set_style_text_font(keyboard, font, LV_PART_ITEMS);
}
inline void render_catalog() {
  make_root();
  const int w = lv_display_get_horizontal_resolution(lv_display_get_default());
  const int h = lv_display_get_vertical_resolution(lv_display_get_default());
  label(root, "Каталог Filmix", 16, 12, w - 120, 38);
  button(root, "×", w - 68, 8, 52, 42, close_clicked);
  query = lv_textarea_create(root);
  lv_obj_set_pos(query, 16, 58);
  lv_obj_set_size(query, w - 112, 50);
  lv_textarea_set_one_line(query, true);
  if (font) lv_obj_set_style_text_font(query, font, LV_PART_MAIN);
  lv_textarea_set_placeholder_text(query, "Название фильма или сериала");
  lv_obj_add_event_cb(query, show_keyboard, LV_EVENT_FOCUSED, nullptr);
  button(root, "Найти", w - 88, 58, 72, 50, search_clicked);
  category_button(root, "Фильмы", 16, 116, 94, false);
  category_button(root, "Сериалы", 118, 116, 94, true);
  button(root, "Выйти", w - 92, 116, 76, 42, logout_clicked);
  status = label(root, "Выберите раздел или введите запрос", 16, 164, w - 32, 34);
  results = lv_obj_create(root);
  lv_obj_set_pos(results, 12, 202);
  lv_obj_set_size(results, w - 24, h - 214);
  lv_obj_set_style_bg_opa(results, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(results, 0, 0);
  lv_obj_set_style_pad_all(results, 4, 0);
  lv_obj_set_flex_flow(results, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(results, 8, 0);
  lv_obj_add_flag(results, LV_OBJ_FLAG_SCROLLABLE);
  keyboard = lv_keyboard_create(root);
  lv_obj_set_size(keyboard, w, 270);
  lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
  lv_keyboard_set_map(keyboard, LV_KEYBOARD_MODE_USER_1, RU_KEYMAP, RU_KEYCTRL);
  lv_keyboard_set_mode(keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
  language_button = lv_button_create(root);
  lv_obj_set_size(language_button, 54, 30);
  lv_obj_align(language_button, LV_ALIGN_BOTTOM_LEFT, 12, -274);
  lv_obj_add_event_cb(language_button, toggle_language, LV_EVENT_CLICKED, nullptr);
  auto *language_label = lv_label_create(language_button);
  lv_label_set_text(language_label, "RU");
  lv_obj_center(language_label);
  lv_obj_add_flag(language_button, LV_OBJ_FLAG_HIDDEN);
}
inline void update_results() {
  if (!results) return;
  lv_obj_clean(results);
  const auto &items = client.results();
  for (const auto &item : items) {
    auto *row = lv_obj_create(results);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, 58);
    lv_obj_set_style_bg_color(row, theme::color(theme::CARD), 0);
    lv_obj_set_style_border_color(row, theme::color(theme::LINE), 0);
    auto *name = lv_label_create(row);
    std::string title = item.title + (item.series ? "  ·  Сериал" : "  ·  Фильм");
    lv_label_set_text(name, title.c_str());
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_set_width(name, lv_pct(94));
    lv_obj_center(name);
  }
  last_result_count = items.size();
  if (status) {
    if (items.empty()) lv_label_set_text(status, "Ничего не найдено");
    else {
      std::string msg = "Найдено: " + std::to_string(items.size());
      lv_label_set_text(status, msg.c_str());
    }
  }
}
inline void tick(uint32_t) {
  const auto before = client.state();
  client.poll();
  const auto after = client.state();
  if (!root) return;
  if (after == filmix::WebsiteClient::State::READY && before == filmix::WebsiteClient::State::AUTHENTICATING) {
    search_pending = false;
    render_catalog();
    client.browse(false);
    if (status) lv_label_set_text(status, "Загружаем фильмы…");
  } else if (after == filmix::WebsiteClient::State::READY && before == filmix::WebsiteClient::State::SEARCHING) {
    search_pending = false;
    update_results();
  } else if (after == filmix::WebsiteClient::State::ERROR && status) {
    lv_label_set_text(status, client.error().c_str());
  }
  last_state = after;
}
inline void open() {
  if (client.authorized()) {
    render_catalog();
    if (client.results().empty() && !client.busy()) { client.browse(false); if (status) lv_label_set_text(status, "Загружаем фильмы…"); }
    else if (!client.results().empty()) update_results();
  }
  else {
    render_login();
    if (client.busy() && status) lv_label_set_text(status, "Подключение к Filmix…");
  }
}
inline bool away() { return root != nullptr; }
inline bool keeps_settings_closed() { return root != nullptr; }

}  // namespace filmix_screen
#endif
