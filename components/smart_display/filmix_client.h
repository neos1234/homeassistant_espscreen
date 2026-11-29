#pragma once
// Panel-local Filmix website login and catalogue. No Filmix traffic is delegated to Home Assistant.
#ifdef USE_ESP32
#include "filmix_http.h"
#include "filmix_protocol.h"

#include <algorithm>
#include <cctype>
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
  enum class State { LOGGED_OUT, PRIMING, AUTHENTICATING, READY, SEARCHING, ERROR };
  State state() const { return state_; }
  bool busy() const { return transport_.busy(); }
  bool authorized() const { return state_ == State::READY || state_ == State::SEARCHING; }
  const std::string &error() const { return error_; }
  const std::vector<SearchItem> &results() const { return results_; }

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
    req.url = base_ + "/";
    req.accept = "text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8";
    req.user_agent = user_agent_;
    req.referer = base_ + "/";
    if (!transport_.begin(req)) { wipe_credentials(); fail("Не удалось начать соединение с Filmix"); return false; }
    state_ = State::PRIMING;
    return true;
  }

  bool search(const std::string &query) {
    if (!authorized() || busy() || query.empty() || query.size() > 160) return false;
    search_query_ = query;
    redirects_ = 0;
    results_.clear();
    HttpRequest req;
    req.url = base_ + "/";
    req.method = "POST";
    req.body = "do=search&subaction=search&story=" + form_encode(query);
    req.cookie = cookies_.header();
    req.referer = base_ + "/";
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
    req.url = base_ + (series ? "/seria/" : "/film/");
    req.cookie = cookies_.header();
    req.referer = base_ + "/";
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
    if (!response.error.empty()) { wipe_credentials(); fail(response.error); return; }
    store_cookies(response);
    if (response.status >= 300 && response.status < 400 && (state_ == State::PRIMING || state_ == State::SEARCHING)) {
      std::string location;
      for (const auto &header : response.headers) if (header.first == "location") { location = header.second; break; }
      if (location.empty() || ++redirects_ > 3) { fail("Filmix перенаправил запрос слишком много раз"); return; }
      if (location[0] == '/') location = std::string(base_) + location;
      if (!detail::same_origin(base_, location)) { fail("Отклонено перенаправление на другой сайт"); return; }
      HttpRequest follow;
      follow.url = location;
      follow.cookie = cookies_.header();
      follow.referer = base_ + "/";
      follow.user_agent = user_agent_;
      follow.accept = "text/html,application/xhtml+xml";
      const bool started = transport_.begin(follow);
      wipe(follow.cookie);
      if (!started) { fail("Не удалось продолжить запрос Filmix"); return; }
      return;
    }
    if (state_ == State::PRIMING) {
      HttpRequest req;
      req.url = base_ + "/engine/ajax/user_auth.php";
      req.method = "POST";
      req.body = "login_name=";
    form_encode_into(req.body, username_);
    req.body += "&login_password=";
    form_encode_into(req.body, password_);
    req.body += "&login_not_save=1&login=submit";
      req.cookie = cookies_.header();
      req.referer = base_ + "/";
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
        fail("Filmix отклонил логин или пароль");
        return;
      }
      state_ = State::READY;
      error_.clear();
      return;
    }
    if (state_ == State::SEARCHING) {
      if (response.status < 200 || response.status >= 300) { error_ = "Filmix вернул ошибку поиска"; state_ = State::READY; return; }
      parse_search_results(response.body);
      state_ = State::READY;
      error_.clear();
    }
  }

  void logout() { clear_session(); state_ = State::LOGGED_OUT; error_.clear(); results_.clear(); }

 private:
  static constexpr const char *base_ = "https://filmix.gg";
  static constexpr const char *user_agent_ =
      "Mozilla/5.0 (Linux; Android 13) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/121.0.0.0 Mobile Safari/537.36";
  HttpTransport transport_;
  CookieJar cookies_;
  State state_ = State::LOGGED_OUT;
  std::string username_, password_, error_, search_query_;
  std::vector<SearchItem> results_;
  unsigned redirects_ = 0;

  static void wipe(std::string &v) {
    if (!v.empty()) { volatile char *p = &v[0]; for (size_t i=0;i<v.size();++i) p[i]=0; }
    v.clear();
  }
  void wipe_credentials() { wipe(username_); wipe(password_); }
  void clear_session() { cookies_.clear(); wipe_credentials(); }
  void fail(const std::string &why) { error_ = why; state_ = State::ERROR; }
  void store_cookies(HttpResponse &r) {
    for (auto &h : r.headers) if (h.first == "set-cookie") { cookies_.store_set_cookie(h.second); wipe(h.second); }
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
      const bool film=url.find("/film/")!=std::string::npos, series=url.find("/seria/")!=std::string::npos;
      if(!film && !series) continue;
      const size_t slash=url.find_last_of('/');
      if(slash==std::string::npos) continue;
      SearchItem item; item.id=number_after(url,slash+1); item.series=series; item.url=url;
      if(item.id==0) continue;
      size_t tag_end=html.find('>',end); if(tag_end==std::string::npos) continue;
      size_t close=html.find("</a",tag_end); if(close==std::string::npos) continue;
      item.title=strip_tags(html.substr(tag_end+1,close-tag_end-1));
      if(item.title.empty() || item.title.size()>180) continue;
      if(std::any_of(results_.begin(),results_.end(),[&](const SearchItem &x){return x.id==item.id;})) continue;
      results_.push_back(std::move(item));
    }
  }
};
}  // namespace filmix
#endif
