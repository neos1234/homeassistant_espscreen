// Pure tests for the Filmix website player payload parser.
#include "../tessera-plugins/filmix/components/filmix/filmix_protocol.h"
#include <cassert>
#include <string>

static std::string b64(const std::string &s) {
  static const char *a="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string o; unsigned v=0; int bits=-6;
  for(unsigned char c:s){v=(v<<8)|c;bits+=8;while(bits>=0){o.push_back(a[(v>>bits)&63]);bits-=6;}}
  if(bits>-6)o.push_back(a[((v<<8)>>(bits+8))&63]);
  while(o.size()%4)o.push_back('=');
  return o;
}
int main() {
  using namespace filmix;
  const auto links=parse_quality_links("[480p]https://cdn.example/a.mp4,[1080p]https://cdn.example/b.mp4,[4K]https://cdn.example/c.mp4");
  assert(links.size()==3 && links[0].height==480 && links[1].height==1080 && links[2].height==2160);
  assert(parse_quality_links("[1080p]javascript:alert(1)").empty());
  assert(parse_quality_links("[720p]https://bad host/a").empty());
  assert(detail::same_origin("https://filmix.gg/watch/1", "https://filmix.gg/api/player"));
  assert(detail::same_origin("https://filmix.gg/watch/1", "https://FILMIX.GG:443/api/player"));
  assert(!detail::same_origin("https://filmix.gg/watch/1", "http://filmix.gg/api/player"));
  assert(!detail::same_origin("https://filmix.gg/watch/1", "https://cdn.example/video"));
  assert(!detail::same_origin("https://filmix.gg/watch/1", "javascript:alert(1)"));
  std::string encoded="#2"+b64("https://cdn.example/movie.mp4");
  for(const char *g:detail::GARBAGE) encoded += g;
  std::string decoded,error;
  assert(decode_hash2(encoded,decoded,error));
  assert(decoded=="https://cdn.example/movie.mp4");
  assert(!decode_hash2("#2not-valid",decoded,error));
  assert(!decode_hash2("plain",decoded,error));
  CookieJar jar;
  assert(jar.store_set_cookie("PHPSESSID=abc123; Path=/; HttpOnly; Secure"));
  assert(jar.store_set_cookie("user=logged; Path=/"));
  assert(jar.store_set_cookie("PHPSESSID=def456; Path=/"));
  assert(jar.header()=="PHPSESSID=def456; user=logged");
  assert(!jar.store_set_cookie("bad cookie"));
  assert(form_encode("login name+1")=="login+name%2B1");
  PlayerInfo player;
  const std::string player_json = R"({"type":"success","message":{"translations":{"lv":false,"video":{"Дубляж":"#2payloadA","Оригинал":"#2payloadB"},"trailers":[]}}})";
  assert(parse_player_data(player_json, player));
  assert(!player.locked && player.translations.size() == 2);
  assert(player.translations[0].name == "Дубляж");
  assert(player.translations[1].encoded == "#2payloadB");
  assert(parse_player_data(R"({"type":"success","message":{"translations":{"lv":true,"video":[]}}})", player));
  assert(player.locked && player.translations.empty());
  std::vector<PlaylistEntry> entries;
  bool is_series = false;
  assert(parse_manifest(R"([{"title":"Фильм","id":"m1","file":"[720p]https://cdn.example/movie.mp4,[1080p]https://cdn.example/movie1080.mp4"}])", entries, is_series));
  assert(!is_series && entries.size() == 1 && entries[0].qualities.size() == 2);
  assert(entries[0].qualities[1].height == 1080);
  assert(parse_manifest(R"([{"title":"Сезон 1","folder":[{"title":"Серия 1","id":"s1e1","file":"[480p]https://cdn.example/e1.mp4"},{"title":"Серия 2","id":"s1e2","file":"[720p]https://cdn.example/e2.mp4"}]}])", entries, is_series));
  assert(is_series && entries.size() == 2 && entries[1].title == "Серия 2");
  jar.clear();
  assert(jar.empty());
  return 0;
}
