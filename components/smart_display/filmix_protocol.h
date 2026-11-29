#pragma once
// Filmix website player payload helpers. Pure C++: no Home Assistant requests or UI dependencies; tests: tests/test_filmix_protocol.cpp.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace filmix {
struct QualityLink { int height = 0; std::string url; };

namespace detail {
inline constexpr const char *GARBAGE[] = {
  "MTluMWlLQnI4OXVic2tTNXpU", "Mm93S0RVb0d6c3VMTkV5aE54",
  "SURhQnQwOEM5V2Y3bFlyMGVI", "bE5qSTlWNVUxZ01uc3h0NFFy",
  "bzl3UHQwaWk0MkdXZVM3TDdB"
};
inline std::string trim(const std::string &v) {
  size_t a=0,b=v.size();
  while(a<b && std::isspace(static_cast<unsigned char>(v[a]))) ++a;
  while(b>a && std::isspace(static_cast<unsigned char>(v[b-1]))) --b;
  return v.substr(a,b-a);
}
inline bool remove_chunk(std::string &v,const std::string &chunk) {
  size_t p=v.find(chunk);
  if(p!=std::string::npos){v.erase(p,chunk.size());return true;}
  const size_t floor=std::max<size_t>(4,chunk.size()/4);
  for(size_t n=chunk.size()-1;n>=floor;--n){
    const auto left=chunk.substr(0,n),right=chunk.substr(n);
    p=v.find(left); if(p==std::string::npos) continue;
    const size_t q=v.find(right,p+n); if(q==std::string::npos) continue;
    v.erase(q,right.size());v.erase(p,n);return true;
  }
  return false;
}
inline bool b64(const std::string &in,std::string &out) {
  static constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  uint32_t acc=0; int bits=-8; out.clear(); out.reserve(in.size()*3/4);
  for(unsigned char c:in){
    if(c=='=') break;
    if(std::isspace(c)) continue;
    const char *p=std::find(std::begin(alphabet),std::end(alphabet)-1,c);
    if(p==std::end(alphabet)-1) return false;
    acc=(acc<<6)|int(p-alphabet);bits+=6;
    if(bits>=0){out.push_back(char((acc>>bits)&255));bits-=8;}
  }
  return !out.empty();
}
inline int height(const std::string &label) {
  std::string u=label;
  std::transform(u.begin(),u.end(),u.begin(),[](unsigned char c){return char(std::toupper(c));});
  if(u.find("4K")!=std::string::npos || u.find("UHD")!=std::string::npos) return 2160;
  for(size_t i=0;i<u.size();++i) if(std::isdigit(static_cast<unsigned char>(u[i]))){
    int n=0;while(i<u.size() && std::isdigit(static_cast<unsigned char>(u[i]))){n=n*10+(u[i++]-'0');if(n>10000)return 0;}return n;
  }
  return 0;
}
inline bool http_url(const std::string &u) {
  if(u.rfind("https://",0)!=0 && u.rfind("http://",0)!=0) return false;
  if(u.find_first_of("\r\n\\\\")!=std::string::npos) return false;
  const size_t start=u.find("://")+3, end=u.find('/',start);
  const std::string authority=u.substr(start,end==std::string::npos?std::string::npos:end-start);
  return !authority.empty() && authority.find_first_of(" @?#") == std::string::npos;
}
inline std::string origin(const std::string &url) {
  if (!http_url(url)) return {};
  const size_t start = url.find("://") + 3;
  const size_t end = url.find_first_of("/?#", start);
  std::string host = url.substr(start, end == std::string::npos ? std::string::npos : end - start);
  std::transform(host.begin(), host.end(), host.begin(),
                 [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
  if (url.compare(0, 8, "https://") == 0 && host.size() > 4 && host.compare(host.size() - 4, 4, ":443") == 0)
    host.resize(host.size() - 4);
  if (url.compare(0, 7, "http://") == 0 && host.size() > 3 && host.compare(host.size() - 3, 3, ":80") == 0)
    host.resize(host.size() - 3);
  return url.substr(0, url.find("://")) + "://" + host;
}
inline bool same_origin(const std::string &from, const std::string &to) {
  const std::string a = origin(from), b = origin(to);
  return !a.empty() && a == b;
}
} // namespace detail

inline bool decode_hash2(const std::string &encoded,std::string &decoded,std::string &error) {
  decoded.clear();error.clear();
  if(encoded.rfind("#2",0)!=0){error="not a Filmix #2 payload";return false;}
  std::string payload=encoded.substr(2);size_t p=0;
  while((p=payload.find(":<:",p))!=std::string::npos) payload.erase(p,3);
  p=0;while((p=payload.find(": <:",p))!=std::string::npos) payload.erase(p,4);
  for(const char *chunk:detail::GARBAGE) if(!detail::remove_chunk(payload,chunk)){
    error="Filmix player encoding changed; decoder update required";return false;
  }
  if(payload.size()%4==1){error="invalid Filmix base64 length";return false;}
  while(payload.size()%4) payload.push_back('=');
  if(!detail::b64(payload,decoded)){error="invalid Filmix base64 payload";decoded.clear();return false;}
  for(unsigned char c:decoded) if((c<0x20 && c!='\t' && c!='\n' && c!='\r') || c==0x7f){
    error="decoded Filmix payload contains control bytes";decoded.clear();return false;
  }
  return true;
}

inline std::vector<QualityLink> parse_quality_links(const std::string &field) {
  std::vector<QualityLink> out;size_t p=0;
  while((p=field.find('[',p))!=std::string::npos){
    const size_t e=field.find(']',p+1);if(e==std::string::npos)break;
    const size_t n=field.find('[',e+1),c=field.find(',',e+1);
    const size_t stop=std::min(n==std::string::npos?field.size():n,c==std::string::npos?field.size():c);
    const std::string label=detail::trim(field.substr(p+1,e-p-1));
    const std::string url=detail::trim(field.substr(e+1,stop-e-1));
    const int h=detail::height(label);
    if(h>0 && detail::http_url(url)){
      auto it=std::find_if(out.begin(),out.end(),[h](const QualityLink &x){return x.height==h;});
      if(it==out.end()) out.push_back({h,url}); else it->url=url;
    }
    p=stop;
  }
  std::sort(out.begin(),out.end(),[](const QualityLink&a,const QualityLink&b){return a.height<b.height;});
  return out;
}

/*
 * A deliberately small in-RAM cookie jar for the single Filmix website origin.
 * Cookies are never persisted and callers must never log this object or its header.
 */
class CookieJar {
 public:
  bool store_set_cookie(const std::string &line) {
    const size_t semi=line.find(';');
    const std::string pair=detail::trim(line.substr(0,semi));
    const size_t eq=pair.find('=');
    if(eq==std::string::npos || eq==0 || pair.size()>1024) return false;
    const std::string name=detail::trim(pair.substr(0,eq));
    const std::string value=detail::trim(pair.substr(eq+1));
    if(name.empty() || name.find_first_of(" \t\r\n;=,")!=std::string::npos ||
       value.find_first_of("\r\n;")!=std::string::npos) return false;
    for(auto &item:cookies_) if(item.first==name){ if(!item.second.empty()){ volatile char *p=&item.second[0]; for(size_t i=0;i<item.second.size();++i)p[i]=0; } item.second=value;return true; }
    if(cookies_.size()>=16) return false;
    cookies_.push_back({name,value});return true;
  }
  std::string header() const {
    std::string out;
    for(const auto &item:cookies_){if(!out.empty())out += "; ";out += item.first+"="+item.second;}
    return out;
  }
  void clear(){ for(auto &item:cookies_){ volatile char *p=item.second.empty()?nullptr:&item.second[0]; for(size_t i=0;p&&i<item.second.size();++i)p[i]=0; } cookies_.clear(); }
  bool empty() const{return cookies_.empty();}
 private:
  std::vector<std::pair<std::string,std::string>> cookies_;
};

inline void form_encode_into(std::string &out, const std::string &value) {
  static constexpr char hex[]="0123456789ABCDEF";
  for(unsigned char c:value) {
    if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='*') out.push_back(char(c));
    else if(c==' ') out.push_back('+');
    else {out.push_back('%');out.push_back(hex[c>>4]);out.push_back(hex[c&15]);}
  }
}
inline std::string form_encode(const std::string &value) {
  static constexpr char hex[]="0123456789ABCDEF";
  std::string out;out.reserve(value.size());
  for(unsigned char c:value) {
    if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='*') out.push_back(char(c));
    else if(c==' ') out.push_back('+');
    else {out.push_back('%');out.push_back(hex[c>>4]);out.push_back(hex[c&15]);}
  }
  return out;
}
} // namespace filmix
