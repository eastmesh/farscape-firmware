// JSON API behind the Farscape web interface (FARSCAPE_WEB builds). Every function here
// runs on the main loop: FarscapeWeb hands web requests over from the server task.

#if defined(FARSCAPE_WEB)

#include "MyMesh.h"

#include <WiFi.h>
#include <helpers/TxtDataHelpers.h>

namespace {

constexpr uint32_t kMinSaneEpoch = 1735689600;  // 2025-01-01

// Appends JSON into a fixed buffer. Once something does not fit, `full` is set and
// nothing more is written; callers commit whole items with mark()/rewind().
class Json {
public:
  Json(char* buf, size_t cap) : _buf(buf), _cap(cap), _len(0), full(false) { if (cap) buf[0] = 0; }

  void raw(const char* s) { put(s, strlen(s)); }
  void chr(char c) { put(&c, 1); }
  void str(const char* s, size_t max_len = (size_t)-1) {
    chr('"');
    for (size_t i = 0; i < max_len && s[i] != 0; i++) {
      unsigned char c = static_cast<unsigned char>(s[i]);
      if (c == '"' || c == '\\') {
        char e[2] = {'\\', static_cast<char>(c)};
        put(e, 2);
      } else if (c < 0x20) {
        char e[8];
        snprintf(e, sizeof(e), "\\u%04x", c);
        raw(e);
      } else {
        chr(static_cast<char>(c));
      }
    }
    chr('"');
  }
  void key(const char* k) { str(k); chr(':'); }
  void u32(uint32_t v) { char t[12]; snprintf(t, sizeof(t), "%lu", static_cast<unsigned long>(v)); raw(t); }
  void i32(int32_t v) { char t[12]; snprintf(t, sizeof(t), "%ld", static_cast<long>(v)); raw(t); }
  void f(double v, int places) { char t[24]; snprintf(t, sizeof(t), "%.*f", places, v); raw(t); }
  void boolean(bool v) { raw(v ? "true" : "false"); }
  void hex(const uint8_t* b, size_t n) {
    char t[2 * PUB_KEY_SIZE + 1];
    if (n > PUB_KEY_SIZE) n = PUB_KEY_SIZE;
    mesh::Utils::toHex(t, b, n);
    str(t);
  }

  size_t mark() const { return _len; }
  void rewind(size_t m) { _len = m; full = false; if (_cap) _buf[_len] = 0; }
  // Room left, keeping `reserve` bytes for closing brackets.
  bool roomFor(size_t n, size_t reserve) const { return !full && _len + n + reserve < _cap; }

  bool full;

private:
  void put(const char* s, size_t n) {
    if (full || _len + n + 1 > _cap) { full = true; return; }
    memcpy(&_buf[_len], s, n);
    _len += n;
    _buf[_len] = 0;
  }
  char* _buf;
  size_t _cap;
  size_t _len;
};

bool queryValue(const char* query, const char* key, char* out, size_t out_size) {
  return query != nullptr && httpd_query_key_value(query, key, out, out_size) == ESP_OK;
}

void error(Json& j, int* status, int code, const char* message) {
  j.rewind(0);
  j.raw("{");
  j.key("error");
  j.str(message);
  j.raw("}");
  *status = code;
}

// True when the `len` bytes of `s` are whole UTF-8 characters with no NUL.
bool isValidUtf8(const char* s, size_t len) {
  size_t i = 0;
  while (i < len) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    size_t extra;
    if (c == 0) return false;
    if (c < 0x80) extra = 0;
    else if ((c >> 5) == 0x6) extra = 1;
    else if ((c >> 4) == 0xE) extra = 2;
    else if ((c >> 3) == 0x1E) extra = 3;
    else return false;
    if (extra > 0 && i + extra >= len) return false;  // cut short
    for (size_t k = 1; k <= extra; k++) {
      if ((static_cast<unsigned char>(s[i + k]) >> 6) != 0x2) return false;
    }
    i += extra + 1;
  }
  return true;
}

const char* statusName(uint8_t st) {
  switch (st) {
    case FarscapeMsg::PENDING: return "pending";
    case FarscapeMsg::DELIVERED: return "delivered";
    case FarscapeMsg::UNCONFIRMED: return "unconfirmed";
    case FarscapeMsg::FAILED: return "failed";
    default: return "";
  }
}

}  // namespace

void MyMesh::runCli(const char* command, char* reply, size_t reply_size) {
  char cmd[sizeof(cli_command) + 64];
  char out[192];
  out[0] = 0;
  StrHelper::strncpy(cmd, command, sizeof(cmd));
  if (!handleCommand(cmd, 0, out)) {
    StrHelper::strncpy(out, "Unknown command", sizeof(out));
  }
  StrHelper::strncpy(reply, out, reply_size);
}

bool MyMesh::handleWebApi(bool is_post, const char* op, const char* query, const char* body, size_t body_len,
                          char* reply, size_t reply_size, int* status) {
  Json j(reply, reply_size);
  *status = 200;

  if (!is_post && strcmp(op, "state") == 0) {
    j.raw("{");
    j.key("boot"); j.u32(farscape.bootId());
    j.raw(","); j.key("rev"); j.u32(farscape.latestRev());
    j.raw(","); j.key("name"); j.str(_prefs.node_name);
    j.raw(","); j.key("key"); j.hex(self_id.pub_key, PUB_KEY_SIZE);
    j.raw(","); j.key("time"); j.u32(getRTCClock()->getCurrentTime());
    j.raw(","); j.key("version"); j.str(FIRMWARE_VERSION);
    j.raw(","); j.key("radio"); j.raw("{");
    j.key("freq"); j.f(_prefs.freq, 3);
    j.raw(","); j.key("bw"); j.f(_prefs.bw, 1);
    j.raw(","); j.key("sf"); j.u32(_prefs.sf);
    j.raw(","); j.key("cr"); j.u32(_prefs.cr);
    j.raw(","); j.key("tx"); j.i32(_prefs.tx_power_dbm);
    j.raw("}");
    NetworkService& net = farscape.network();
    j.raw(","); j.key("wifi"); j.raw("{");
    j.key("ssid"); j.str(net.getWifiSSID());
    j.raw(","); j.key("connected"); j.boolean(net.isWifiConnected());
    j.raw(","); j.key("ip"); j.str(net.isWifiConnected() ? WiFi.localIP().toString().c_str() : "");
    j.raw(","); j.key("setupNetwork"); j.boolean(net.isSetupApActive());
    j.raw(","); j.key("setupNetworkAllowed"); j.boolean(net.isSetupApEnabled());
    j.raw("}");
    j.raw(","); j.key("defaultPassword"); j.boolean(farscape.isDefaultPassword());
    j.raw(","); j.key("historySize"); j.u32(farscape.historyCapacity());
    j.raw(","); j.key("limits"); j.raw("{");
    j.key("direct"); j.u32(MAX_TEXT_LEN);
    j.raw(","); j.key("channel"); j.i32(MAX_TEXT_LEN - (int)strlen(_prefs.node_name) - 2);
    j.raw("}");
    j.raw(","); j.key("contacts"); j.i32(getNumContacts());
    j.raw(","); j.key("channels"); j.raw("[");
    bool first = true;
    for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
      ChannelDetails ch;
      if (!getChannel(i, ch) || ch.name[0] == 0) continue;
      if (!first) j.raw(",");
      first = false;
      j.raw("{"); j.key("i"); j.i32(i); j.raw(","); j.key("name"); j.str(ch.name, sizeof(ch.name)); j.raw("}");
    }
    j.raw("]}");
    if (j.full) error(j, status, 500, "reply too large");
    return true;
  }

  if (!is_post && strcmp(op, "contacts") == 0) {
    char v[12];
    int offset = queryValue(query, "offset", v, sizeof(v)) ? atoi(v) : 0;
    int total = getNumContacts();
    if (offset < 0) offset = 0;
    j.raw("{"); j.key("total"); j.i32(total); j.raw(","); j.key("items"); j.raw("[");
    int idx = offset;
    for (; idx < total; idx++) {
      ContactInfo c;
      if (!getContactByIdx(idx, c)) continue;
      size_t m = j.mark();
      if (idx != offset) j.raw(",");
      j.raw("{"); j.key("key"); j.hex(c.id.pub_key, PUB_KEY_SIZE);
      j.raw(","); j.key("name"); j.str(c.name, sizeof(c.name));
      j.raw(","); j.key("type"); j.u32(c.type);
      j.raw(","); j.key("heard"); j.u32(c.last_advert_timestamp);
      j.raw(","); j.key("direct"); j.boolean(c.out_path_len != OUT_PATH_UNKNOWN);
      j.raw(","); j.key("fav"); j.boolean(c.isFav());
      j.raw("}");
      if (!j.roomFor(0, 32)) { j.rewind(m); break; }
    }
    j.raw("],"); j.key("next");
    if (idx < total) j.i32(idx); else j.raw("null");
    j.raw("}");
    return true;
  }

  if (!is_post && strcmp(op, "messages") == 0) {
    char v[12];
    uint32_t since = queryValue(query, "since", v, sizeof(v)) ? strtoul(v, nullptr, 10) : 0;
    j.raw("{"); j.key("boot"); j.u32(farscape.bootId());
    j.raw(","); j.key("rev"); j.u32(farscape.latestRev());
    j.raw(","); j.key("items"); j.raw("[");
    bool more = false;
    bool first = true;
    uint32_t cursor = since;
    const int n = farscape.historyCount();
    while (true) {
      // next message changed after `cursor`, in change order
      const FarscapeMsg* next = nullptr;
      for (int i = 0; i < n; i++) {
        const FarscapeMsg* m = farscape.historyAt(i);
        if (m->rev > cursor && (next == nullptr || m->rev < next->rev)) next = m;
      }
      if (next == nullptr) break;
      size_t mk = j.mark();
      if (!first) j.raw(",");
      j.raw("{"); j.key("seq"); j.u32(next->seq);
      j.raw(","); j.key("rev"); j.u32(next->rev);
      j.raw(","); j.key("ts"); j.u32(next->ts);
      j.raw(","); j.key("out"); j.boolean(next->out != 0);
      if (next->status != FarscapeMsg::NONE) { j.raw(","); j.key("st"); j.str(statusName(next->status)); }
      if (next->kind == FarscapeMsg::CHANNEL) {
        j.raw(","); j.key("ch"); j.u32(next->channel);
      } else {
        j.raw(","); j.key("peer"); j.hex(next->peer, PUB_KEY_SIZE);
      }
      j.raw(","); j.key("name"); j.str(next->name, sizeof(next->name));
      j.raw(","); j.key("text"); j.str(next->text, sizeof(next->text));
      j.raw("}");
      if (!j.roomFor(0, 32)) { j.rewind(mk); more = true; break; }
      first = false;
      cursor = next->rev;
    }
    j.raw("],"); j.key("cursor"); j.u32(cursor);
    j.raw(","); j.key("more"); j.boolean(more);
    j.raw("}");
    return true;
  }

  if (!is_post) {
    return false;
  }

  if (strcmp(op, "send") == 0) {
    char to[72];
    if (!queryValue(query, "to", to, sizeof(to)) || body_len == 0) {
      error(j, status, 400, "missing destination or text");
      return true;
    }
    if (!isValidUtf8(body, body_len)) {
      error(j, status, 400, "text is not valid UTF-8");
      return true;
    }
    char text[MAX_TEXT_LEN + 1];
    const uint32_t ts = getRTCClock()->getCurrentTimeUnique();
    if (to[0] == 'c') {
      int idx = atoi(&to[1]);
      ChannelDetails ch;
      if (!getChannel(idx, ch) || ch.name[0] == 0) {
        error(j, status, 404, "no such channel");
        return true;
      }
      int limit = MAX_TEXT_LEN - (int)strlen(_prefs.node_name) - 2;
      if ((int)body_len > limit) {
        error(j, status, 400, "text too long for one channel message");
        return true;
      }
      memcpy(text, body, body_len);
      text[body_len] = 0;
      if (!sendGroupMessage(ts, ch.channel, _prefs.node_name, text, body_len)) {
        error(j, status, 503, "radio busy, try again");
        return true;
      }
      farscape.recordOutgoingChannel(idx, _prefs.node_name, ts, text);
    } else if (to[0] == 'd' && strlen(&to[1]) == 2 * PUB_KEY_SIZE) {
      uint8_t key[PUB_KEY_SIZE];
      if (!mesh::Utils::fromHex(key, PUB_KEY_SIZE, &to[1])) {
        error(j, status, 400, "bad contact key");
        return true;
      }
      ContactInfo* c = lookupContactByPubKey(key, PUB_KEY_SIZE);
      if (c == NULL) {
        error(j, status, 404, "no such contact");
        return true;
      }
      if (body_len > MAX_TEXT_LEN) {
        error(j, status, 400, "text too long for one message");
        return true;
      }
      memcpy(text, body, body_len);
      text[body_len] = 0;
      uint32_t expected_ack = 0, est_timeout = 0;
      int result = sendMessage(*c, ts, 0, text, expected_ack, est_timeout);
      farscape.recordOutgoingDirect(c->id.pub_key, c->name, ts, text, result == MSG_SEND_FAILED ? 0 : expected_ack,
                                    est_timeout, result == MSG_SEND_FAILED);
      if (result == MSG_SEND_FAILED) {
        error(j, status, 503, "could not send, try again");
        return true;
      }
    } else {
      error(j, status, 400, "bad destination");
      return true;
    }
    j.raw("{\"ok\":true}");
    return true;
  }

  if (strcmp(op, "channel-add") == 0) {
    // body: "<name>" for a #hashtag channel, or "<name>\n<32 hex digit secret>"
    char line[96];
    size_t n = body_len < sizeof(line) - 1 ? body_len : sizeof(line) - 1;
    memcpy(line, body, n);
    line[n] = 0;
    char* secret_hex = strchr(line, '\n');
    if (secret_hex != nullptr) *secret_hex++ = 0;
    ChannelDetails ch;
    memset(&ch, 0, sizeof(ch));
    if (line[0] == 0 || strlen(line) >= sizeof(ch.name)) {
      error(j, status, 400, "channel name must be 1 to 31 bytes");
      return true;
    }
    StrHelper::strncpy(ch.name, line, sizeof(ch.name));
    if (secret_hex != nullptr && secret_hex[0] != 0) {
      if (strlen(secret_hex) != 32 || !mesh::Utils::fromHex(ch.channel.secret, 16, secret_hex)) {
        error(j, status, 400, "secret must be 32 hex digits");
        return true;
      }
    } else if (line[0] == '#') {
      uint8_t hash[32];
      mesh::Utils::sha256(hash, sizeof(hash), reinterpret_cast<const uint8_t*>(line), strlen(line));
      memcpy(ch.channel.secret, hash, 16);
    } else {
      error(j, status, 400, "private channels need a secret; hashtag channels start with #");
      return true;
    }
    int free_idx = -1;
    for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
      ChannelDetails existing;
      if (!getChannel(i, existing)) continue;
      if (existing.name[0] == 0) {
        if (free_idx < 0) free_idx = i;
      } else if (memcmp(existing.channel.secret, ch.channel.secret, 16) == 0) {
        error(j, status, 409, "that channel is already added");
        return true;
      }
    }
    if (free_idx < 0 || !setChannel(free_idx, ch)) {
      error(j, status, 409, "no free channel slots");
      return true;
    }
    saveChannels();
    j.raw("{\"ok\":true,\"i\":"); j.i32(free_idx); j.raw("}");
    return true;
  }

  if (strcmp(op, "channel-remove") == 0) {
    char v[8];
    int idx = queryValue(query, "i", v, sizeof(v)) ? atoi(v) : -1;
    ChannelDetails ch;
    if (idx < 0 || !getChannel(idx, ch) || ch.name[0] == 0) {
      error(j, status, 404, "no such channel");
      return true;
    }
    memset(&ch, 0, sizeof(ch));
    setChannel(idx, ch);
    saveChannels();
    j.raw("{\"ok\":true}");
    return true;
  }

  if (strcmp(op, "advert") == 0) {
    char v[4];
    bool flood = queryValue(query, "flood", v, sizeof(v)) && v[0] == '1';
    mesh::Packet* pkt = _prefs.advert_loc_policy == ADVERT_LOC_NONE
                            ? createSelfAdvert(_prefs.node_name)
                            : createSelfAdvert(_prefs.node_name, sensors.node_lat, sensors.node_lon);
    if (pkt == NULL) {
      error(j, status, 503, "radio busy, try again");
      return true;
    }
    if (flood) {
      TransportKey default_scope;
      memcpy(&default_scope.key, _prefs.default_scope_key, sizeof(default_scope.key));
      sendFloodScoped(default_scope, pkt, 0);
    } else {
      sendZeroHop(pkt);
    }
    j.raw("{\"ok\":true}");
    return true;
  }

  if (strcmp(op, "clock") == 0) {
    // the browser's clock, used when the device has no network time (e.g. on the setup network)
    char v[16];
    uint32_t t = queryValue(query, "t", v, sizeof(v)) ? strtoul(v, nullptr, 10) : 0;
    if (t < kMinSaneEpoch) {
      error(j, status, 400, "bad time");
      return true;
    }
    if (farscape.network().hasTimeSync()) {
      j.raw("{\"ok\":true,\"ignored\":true}");  // network time wins
      return true;
    }
    getRTCClock()->setCurrentTime(t);
    j.raw("{\"ok\":true}");
    return true;
  }

  return false;
}

#endif
