#include "channel_codec.h"

#include <cstring>
#include <utility>

namespace rc627 {
namespace codec {
namespace {

struct Node {
    std::u16string tag, text;
    std::vector<std::pair<std::u16string, std::u16string>> attrs;  // insertion ordered, unique keys
    std::vector<Node> children;
};

struct Err {
    const char* message;
};

uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

struct Reader {
    const uint8_t* d;
    size_t n;
    size_t off = 0;

    uint32_t number() {
        if (n - off < 4) throw Err{"binary XML number exceeds input"};
        uint32_t v = rd32(d + off);
        off += 4;
        return v;
    }
    std::u16string string() {
        uint64_t len = number();
        uint64_t end = off + len * 2;
        if (end > n) throw Err{"String exceeds input"};
        std::u16string s((size_t)len, u'\0');
        if (len) memcpy(&s[0], d + off, (size_t)len * 2);
        off = (size_t)end;
        return s;
    }
    static bool tag_char(char16_t c) {
        return (c >= u'0' && c <= u'9') || (c >= u'A' && c <= u'Z') || (c >= u'a' && c <= u'z') || c == u'_' ||
               c == u'.' || c == u':' || c == u'-' || c >= 0x80;
    }
    Node node(int depth) {
        if (depth > 64) throw Err{"Tree too deep"};
        Node r;
        r.tag = string();
        if (r.tag.empty()) throw Err{"Invalid tag"};
        for (char16_t c : r.tag)
            if (!tag_char(c)) throw Err{"Invalid tag"};
        r.text = string();
        uint32_t na = number();
        if (na > (n - off) / 8) throw Err{"Invalid attribute count"};
        for (uint32_t i = 0; i < na; i++) {
            std::u16string k = string(), v = string();
            bool found = false;
            for (auto& a : r.attrs)
                if (a.first == k) { a.second = v; found = true; break; }  // dict(): later wins, first position stays
            if (!found) r.attrs.emplace_back(std::move(k), std::move(v));
        }
        uint32_t nc = number();
        if (nc > (n - off) / 16) throw Err{"Invalid child count"};
        for (uint32_t i = 0; i < nc; i++) r.children.push_back(node(depth + 1));
        return r;
    }
};

void put32(std::vector<uint8_t>& o, uint32_t v) {
    for (int i = 0; i < 4; i++) o.push_back((uint8_t)(v >> (8 * i)));
}
void put_string(std::vector<uint8_t>& o, const std::u16string& s) {
    put32(o, (uint32_t)s.size());
    for (char16_t c : s) { o.push_back((uint8_t)(c & 0xFF)); o.push_back((uint8_t)(c >> 8)); }
}
void encode(std::vector<uint8_t>& o, const Node& nd) {
    put_string(o, nd.tag);
    put_string(o, nd.text);
    put32(o, (uint32_t)nd.attrs.size());
    for (auto& a : nd.attrs) { put_string(o, a.first); put_string(o, a.second); }
    put32(o, (uint32_t)nd.children.size());
    for (auto& c : nd.children) encode(o, c);
}

}  // namespace

uint32_t adler32_start0(const uint8_t* data, size_t n) {
    uint32_t a = 0, b = 0;
    const uint32_t mod = 65521;
    for (size_t i = 0; i < n; i++) {
        a = (a + data[i]) % mod;
        b = (b + a) % mod;
    }
    return (b << 16) | a;
}

bool wrapper_parse(const uint8_t* d, size_t n, WrapperView& out, std::string& err) {
    if (n < 6 || d[0] != 0x53 || d[1] > 3) { err = "Unknown compression wrapper"; return false; }
    if (d[1] != 1) { err = "Unexpected native channel list"; return false; }  // Python: mode != 1
    if (n < 10) { err = "Truncated wrapper header"; return false; }
    out.checksum = rd32(d + 2);
    out.plain_size = rd32(d + 6);
    if (out.plain_size > 64u * 1024 * 1024) { err = "Declared decoded size exceeds 64 MiB"; return false; }
    out.deflated = d + 10;
    out.deflated_size = n - 10;
    return true;
}

std::vector<uint8_t> wrapper_build(uint32_t checksum, uint32_t plain_size, const uint8_t* deflated, size_t n) {
    std::vector<uint8_t> o;
    o.reserve(10 + n);
    o.push_back(0x53);
    o.push_back(0x01);
    put32(o, checksum);
    put32(o, plain_size);
    o.insert(o.end(), deflated, deflated + n);
    return o;
}

bool channel_add_time_environment(const uint8_t* payload, size_t n, int phase, std::vector<uint8_t>& out,
                                  std::string& err) {
    if (phase < 1 || phase > 4) { err = "Invalid channel time phase"; return false; }
    try {
        Reader r{payload, n};
        Node root = r.node(0);
        if (r.off != n || root.tag != u"serverlist") throw Err{"Unexpected native channel list"};
        const std::u16string key = u"timeEnvironment";
        const std::u16string value(1, (char16_t)(u'0' + phase));
        int channels = 0;
        for (Node& server : root.children) {
            if (server.tag != u"server") continue;
            for (Node& channel : server.children) {
                if (channel.tag != u"channel") continue;
                channels++;
                bool found = false;
                for (auto& a : channel.attrs)
                    if (a.first == key) { a.second = value; found = true; break; }
                if (!found) channel.attrs.emplace_back(key, value);
            }
        }
        if (!channels) throw Err{"Unexpected native channel list"};
        out.clear();
        encode(out, root);
        return true;
    } catch (const Err& e) {
        err = e.message;
        return false;
    }
}

}  // namespace codec
}  // namespace rc627
