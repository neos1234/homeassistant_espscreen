#pragma once
// Panel-local Filmix website login and catalogue. No Filmix traffic is delegated to Home Assistant.
#ifdef USE_ESP32
#include "filmix_http.h"
#include "filmix_protocol.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <string>
#include <vector>

namespace filmix {
struct SearchItem {
  int id = 0;
  int year = 0;
  bool series = false;
  std::string title;
  std::string url;
};

class WebsiteClient {
 public:
  enum class State { LOGGED_OUT, PRIMING, AUTHENTICATING, READY, SEARCHING, WARMING, PLAYER_DATA, DETAIL, MANIFEST, PLAYABLE, ERROR };
  State state() const { return state_; }
  bool busy() const { return transport_.busy(); }
  bool authorized() const { return session_ready_ && state_ != State::LOGGED_OUT && state_ != State::PRIMING && state_ != State::AUTHENTICATING && state_ != State::ERROR; }
  const std::string &error() const { return error_; }
  const std::vector<SearchItem> &results() const { return results_; }
  const SearchItem &selected_item() const { return selected_item_; }
  const PlayerInfo &player_info() const { return player_info_; }
  const std::vector<PlaylistEntry> &playlist() const { return playlist_; }
  size_t selected_entry() const { return selected_entry_; }
  const std::string &stream_url() const { return stream_url_; }
  bool open_item(const SearchItem &item) {
    if (!authorized() || busy() || item.id <= 0) return false;
    selected_item_ = item; player_info_ = PlayerInfo{}; playlist_.clear(); stream_url_.clear();
    selected_entry_ = 0; redirects_ = 0;
    current_url_ = item.url;
    if (current_url_.empty()) current_url_ = std::string(base_) + "/play/" + std::to_string(item.id);
    else if (current_url_[0] == '/') current_url_ = std::string(base_) + current_url_;
    if (!detail::same_origin(base_, current_url_)) { error_ = "Недопустимая ссылка фильма"; return false; }
    HttpRequest req; req.url = current_url_; req.cookie = cookies_.header();
    req.referer = std::string(base_) + "/"; req.user_agent = user_agent_; req.accept = "text/html,application/xhtml+xml";
    const bool started = transport_.begin(req); wipe(req.cookie);
    if (!started) { error_ = "Не удалось открыть карточку"; return false; }
    state_ = State::WARMING; error_.clear(); return true;
  }
  void return_to_detail() {
    if (session_ready_) state_ = State::DETAIL;
    playlist_.clear(); stream_url_.clear(); selected_entry_ = 0; error_.clear();
  }
  void return_to_catalog() {
    if (session_ready_) state_ = State::READY;
    player_info_ = PlayerInfo{}; playlist_.clear(); selected_item_ = SearchItem{};
    stream_url_.clear(); selected_entry_ = 0; error_.clear();
  }
  bool select_translation(size_t index) {
    if (state_ != State::DETAIL || busy() || index >= player_info_.translations.size()) return false;
    std::string decoded, why;
    if (!decode_hash2(player_info_.translations[index].encoded, decoded, why)) { error_ = why; state_ = State::DETAIL; return false; }
    playlist_.clear(); stream_url_.clear(); selected_entry_ = 0;
    if (!decoded.empty() && decoded[0] == '[') {
      PlaylistEntry entry; entry.title = selected_item_.title; entry.qualities = parse_quality_links(decoded);
      if (entry.qualities.empty()) { error_ = "В ссылке нет доступных качеств"; return false; }
      playlist_.push_back(std::move(entry)); state_ = State::PLAYABLE; error_.clear(); return true;
    }
    if (!manifest_url_allowed(decoded)) { error_ = "Получен недопустимый адрес плейлиста"; return false; }
    HttpRequest req; req.url = decoded; req.user_agent = user_agent_; req.accept = "*/*";
    current_url_ = decoded; redirects_ = 0;
    if (!transport_.begin(req)) { error_ = "Не удалось загрузить плейлист"; return false; }
    state_ = State::MANIFEST; error_.clear(); return true;
  }
  bool select_entry(size_t index) {
    if (state_ != State::PLAYABLE || index >= playlist_.size()) return false;
    selected_entry_ = index; stream_url_.clear(); return true;
  }
  bool select_quality(size_t index) {
    if (state_ != State::PLAYABLE || selected_entry_ >= playlist_.size() ||
        index >= playlist_[selected_entry_].qualities.size()) return false;
    stream_url_ = playlist_[selected_entry_].qualities[index].url; return true;
  }

  // Credentials are accepted only for the duration of this call/worker; no NVS or logs.
  bool login(std::string username, std::string password) {
    if (busy() || username.empty() || password.empty() || username.size() > 128 || password.size() > 256) {
      wipe(username); wipe(password); return false;
    }
    clear_session();
    redirects_ = 0;
    username_ = std::move(username);
    password_ = std::move(password);
    HttpRequest req;
    req.url = std::string(base_) + "/";
    current_url_ = req.url;
    req.accept = "text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8";
    req.user_agent = user_agent_;
    req.referer = std::string(base_) + "/";
    if (!transport_.begin(req)) { wipe_credentials(); fail("Не удалось начать соединение с Filmix"); return false; }
    state_ = State::PRIMING;
    return true;
  }

  bool search(const std::string &query) {
    if (!authorized() || busy() || query.empty() || query.size() > 160) return false;
    search_query_ = query;
    error_.clear();
    redirects_ = 0;
    results_.clear();
    HttpRequest req;
    req.url = std::string(base_) + "/";
    current_url_ = req.url;
    req.method = "POST";
    req.body = "do=search&simple=1&subaction=search&story=" + form_encode(query);
    req.cookie = cookies_.header();
    req.referer = std::string(base_) + "/";
    req.origin = base_;
    req.user_agent = user_agent_;
    req.accept = "text/html,application/xhtml+xml";
    req.x_requested_with = "XMLHttpRequest";
    req.content_type = "application/x-www-form-urlencoded";
    const bool started = transport_.begin(req);
    wipe(req.cookie);
    if (!started) { fail("Не удалось запустить поиск"); return false; }
    state_ = State::SEARCHING;
    return true;
  }

  bool browse(bool series) {
    if (!authorized() || busy()) return false;
    results_.clear();
    redirects_ = 0;
    HttpRequest req;
    req.url = std::string(base_) + (series ? "/seria/" : "/film/");
    current_url_ = req.url;
    req.cookie = cookies_.header();
    req.referer = std::string(base_) + "/";
    req.user_agent = user_agent_;
    req.accept = "text/html,application/xhtml+xml";
    const bool started = transport_.begin(req);
    wipe(req.cookie);
    if (!started) { error_ = "Не удалось открыть каталог"; return false; }
    state_ = State::SEARCHING;
    return true;
  }

  // Call from the panel's regular UI tick; never blocks on DNS/TLS/HTTP.
  void poll() {
    HttpResponse response;
    if (!transport_.take(response)) return;
    if (!response.error.empty()) { wipe_credentials(); if (state_ == State::PRIMING || state_ == State::AUTHENTICATING) clear_session(); fail(response.error); return; }
    store_cookies(response);
    if (response.status >= 300 && response.status < 400 && (state_ == State::PRIMING || state_ == State::SEARCHING || state_ == State::WARMING || state_ == State::MANIFEST)) {
      std::string location;
      for (const auto &header : response.headers) if (header.first == "location") { location = header.second; break; }
      if (location.empty() || ++redirects_ > 3) { fail("Слишком много перенаправлений"); return; }
      if (location[0] == '/') location = detail::origin(current_url_) + location;
      if (!detail::same_origin(current_url_, location)) { fail("Отклонено перенаправление на другой сайт"); return; }
      HttpRequest follow;
      follow.url = location;
      if (state_ != State::MANIFEST) follow.cookie = cookies_.header();
      follow.referer = state_ == State::MANIFEST ? "" : std::string(base_) + "/";
      follow.user_agent = user_agent_;
      follow.accept = "text/html,application/xhtml+xml";
      current_url_ = location;
      const bool started = transport_.begin(follow);
      wipe(follow.cookie);
      if (!started) { fail("Не удалось продолжить запрос Filmix"); return; }
      return;
    }
    if (state_ == State::PRIMING) {
      HttpRequest req;
      req.url = std::string(base_) + "/engine/ajax/user_auth.php";
      current_url_ = req.url;
      req.method = "POST";
      req.body = "login_name=";
    form_encode_into(req.body, username_);
    req.body += "&login_password=";
    form_encode_into(req.body, password_);
    req.body += "&login_not_save=1&login=submit";
      req.cookie = cookies_.header();
      req.referer = std::string(base_) + "/";
      req.origin = base_;
      req.user_agent = user_agent_;
      req.accept = "application/json, text/plain, */*";
      req.x_requested_with = "XMLHttpRequest";
      req.content_type = "application/x-www-form-urlencoded";
      wipe_credentials();
      // The form body now owns the password and is erased by HttpTransport after completion.
      const bool started = transport_.begin(req);
      wipe(req.body);
      wipe(req.cookie);
      if (!started) { fail("Не удалось отправить форму входа"); return; }
      state_ = State::AUTHENTICATING;
      return;
    }
    if (state_ == State::AUTHENTICATING) {
      if (response.status < 200 || response.status >= 300 || response.body.find("AUTHORIZED") == std::string::npos) {
        clear_session();
        fail("Неверный логин или пароль Filmix");
        return;
      }
      session_ready_ = true;
      state_ = State::READY;
      error_.clear();
      return;
    }
    if (state_ == State::WARMING) {
      if (response.status < 200 || response.status >= 300) { fail("Не удалось открыть страницу фильма"); return; }
      page_url_ = current_url_;
      HttpRequest req;
      req.url = std::string(base_) + "/api/movies/player-data?t=" + std::to_string(static_cast<long long>(std::time(nullptr)) * 1000LL);
      req.method = "POST"; req.body = "post_id=" + std::to_string(selected_item_.id) + "&showfull=true";
      req.cookie = cookies_.header(); req.referer = page_url_; req.origin = base_;
      req.user_agent = user_agent_; req.accept = "application/json, text/plain, */*";
      req.x_requested_with = "XMLHttpRequest"; req.content_type = "application/x-www-form-urlencoded; charset=UTF-8";
      current_url_ = req.url;
      const bool started = transport_.begin(req); wipe(req.cookie); wipe(req.body);
      if (!started) { fail("Не удалось запросить озвучки"); return; }
      state_ = State::PLAYER_DATA; return;
    }
    if (state_ == State::PLAYER_DATA) {
      if (response.status != 200 || !parse_player_data(response.body, player_info_)) { fail("Сайт не вернул данные плеера"); return; }
      if (player_info_.locked) { fail("Просмотр этого материала заблокирован"); return; }
      if (player_info_.translations.empty()) { fail("Нет доступных озвучек"); return; }
      state_ = State::DETAIL; error_.clear(); return;
    }
    if (state_ == State::MANIFEST) {
      if (response.status != 200) { fail("Не удалось получить плейлист"); return; }
      std::string decoded, why;
      if (!decode_hash2(response.body, decoded, why) || !parse_manifest(decoded, playlist_, selected_item_.series)) {
        fail(why.empty() ? "Не удалось разобрать плейлист" : why); return;
      }
      selected_entry_ = 0; state_ = State::PLAYABLE; error_.clear(); return;
    }
    if (state_ == State::SEARCHING) {
      if (response.status < 200 || response.status >= 300) { error_ = "Ошибка поиска на Filmix"; state_ = State::READY; return; }
      parse_search_results(response.body);
      state_ = State::READY;
      error_.clear();
    }
  }

  void logout() { clear_session(); state_ = State::LOGGED_OUT; error_.clear(); results_.clear(); playlist_.clear(); player_info_ = PlayerInfo{}; stream_url_.clear(); }

 private:
  static constexpr const char *base_ = "https://filmix.gg";
  static constexpr const char *user_agent_ =
      "Mozilla/5.0 (Linux; Android 13) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/121.0.0.0 Mobile Safari/537.36";
  HttpTransport transport_;
  CookieJar cookies_;
  State state_ = State::LOGGED_OUT;
  std::string username_, password_, error_, search_query_;
  std::vector<SearchItem> results_;
  SearchItem selected_item_;
  PlayerInfo player_info_;
  std::vector<PlaylistEntry> playlist_;
  size_t selected_entry_ = 0;
  std::string current_url_, page_url_, stream_url_;
  bool session_ready_ = false;
  unsigned redirects_ = 0;

  static bool manifest_url_allowed(const std::string &url) {
    if (url.rfind("https://", 0) != 0 || !detail::http_url(url)) return false;
    const auto host_start = url.find("://") + 3;
    const auto host_end = url.find_first_of("/:?#", host_start);
    std::string host = url.substr(host_start, host_end == std::string::npos ? std::string::npos : host_end - host_start);
    std::transform(host.begin(), host.end(), host.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
    return host == "filmix.gg" || host == "filmix.my" ||
           (host.size() > 10 && host.compare(host.size() - 10, 10, ".filmix.my") == 0) ||
           (host.size() > 10 && host.compare(host.size() - 10, 10, ".filmix.gg") == 0);
  }

  static void wipe(std::string &v) {
    if (!v.empty()) { volatile char *p = &v[0]; for (size_t i=0;i<v.size();++i) p[i]=0; }
    v.clear();
  }
  void wipe_credentials() { wipe(username_); wipe(password_); }
  void clear_session() { cookies_.clear(); wipe_credentials(); current_url_.clear(); page_url_.clear(); session_ready_ = false; }
  void fail(const std::string &why) { error_ = why; state_ = session_ready_ ? (player_info_.translations.empty() ? State::READY : State::DETAIL) : State::ERROR; }
  void store_cookies(HttpResponse &r) {
    for (auto &h : r.headers) if (h.first == "set-cookie") { if (detail::same_origin(base_, current_url_)) cookies_.store_set_cookie(h.second); wipe(h.second); }
  }
  static std::string strip_tags(const std::string &s) {
    std::string out; bool tag=false;
    for(char c:s){ if(c=='<') tag=true; else if(c=='>') tag=false; else if(!tag) out.push_back(c); }
    for(const auto &e : std::vector<std::pair<std::string,std::string>>{{"&amp;","&"},{"&quot;","\""},{"&#39;","'"},{"&lt;","<"},{"&gt;",">"}}) {
      size_t p=0; while((p=out.find(e.first,p))!=std::string::npos){out.replace(p,e.first.size(),e.second);p+=e.second.size();}
    }
    return out;
  }
  static int number_after(const std::string &s, size_t p) {
    int n=0; bool found=false;
    while(p<s.size() && std::isdigit(static_cast<unsigned char>(s[p]))) {found=true;n=n*10+s[p++]-'0';if(n>99999999)return 0;}
    return found?n:0;
  }
  void parse_search_results(const std::string &html) {
    size_t p=0;
    while((p=html.find("href=",p))!=std::string::npos && results_.size()<30) {
      ++p; if(p>=html.size()) break;
      const char quote=html[p++]; if(quote!='\'' && quote!='"') continue;
      const size_t end=html.find(quote,p); if(end==std::string::npos) break;
      const std::string url=html.substr(p,end-p); p=end+1;
      const bool film = url.find("/film/") != std::string::npos || url.find("/multfilm/") != std::string::npos;
      const bool series = url.find("/seria/") != std::string::npos || url.find("/multser/") != std::string::npos;
      if (!film && !series) continue;
      const size_t slash=url.find_last_of('/');
      if(slash==std::string::npos) continue;
      // Filmix post URLs end in /<numeric-id>-<slug>.html; the ID is not a bare final path segment.
      const size_t path_end=url.find_first_of("?#", slash + 1);
      const std::string tail=url.substr(slash + 1, path_end == std::string::npos ? std::string::npos : path_end - slash - 1);
      SearchItem item; item.id=number_after(tail, 0); item.series=series; item.url=url;
      if(item.id==0) continue;
      size_t tag_end=html.find('>',end); if(tag_end==std::string::npos) continue;
      size_t close=html.find("</a",tag_end); if(close==std::string::npos) continue;
      item.title=strip_tags(html.substr(tag_end+1,close-tag_end-1));
      // The first link in a Filmix card may be the generic "Смотреть онлайн" action.
      // Look for the same post URL's title anchor before falling back to the URL slug.
      if(item.title == "Смотреть онлайн" || item.title == "Смотреть") {
        size_t next=html.find("href=", close);
        while(next!=std::string::npos && next < close + 4096) {
          size_t q=next+5; if(q>=html.size()) break;
          const char quote=html[q++]; if(quote!='\'' && quote!='\"') { next=html.find("href=",q); continue; }
          size_t qend=html.find(quote,q); if(qend==std::string::npos) break;
          const std::string candidate=html.substr(q,qend-q);
          size_t candidate_end=html.find('>',qend); if(candidate_end==std::string::npos) break;
          size_t candidate_close=html.find("</a",candidate_end); if(candidate_close==std::string::npos) break;
          if(candidate==url) {
            std::string title=strip_tags(html.substr(candidate_end+1,candidate_close-candidate_end-1));
            if(!title.empty() && title!="Смотреть онлайн" && title!="Смотреть" && title.size()<=180) { item.title=title; break; }
          }
          next=html.find("href=",qend+1);
        }
      }
      if(item.title == "Смотреть онлайн" || item.title == "Смотреть" || item.title.empty()) {
        std::string slug=tail.substr(tail.find('-')==std::string::npos?0:tail.find('-')+1);
        for(char &ch:slug) if(ch=='-') ch=' ';
        const size_t dot=slug.find(".html"); if(dot!=std::string::npos) slug.resize(dot);
        item.title=slug;
      }
      if(item.title.empty() || item.title.size()>180) continue;
      if(std::any_of(results_.begin(),results_.end(),[&](const SearchItem &x){return x.id==item.id;})) continue;
      results_.push_back(std::move(item));
    }
  }
};
}  // namespace filmix
#endif
