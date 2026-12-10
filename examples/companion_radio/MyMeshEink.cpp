// The e-reader page (/eink) for FARSCAPE_WEB builds: the device's message history drawn by
// helpers/web/EinkPage. Everything here runs on the main loop: FarscapeWeb hands requests over.

#if defined(FARSCAPE_WEB)

#include "MyMesh.h"

#include <esp_heap_caps.h>
#include <helpers/web/EinkPage.h>

namespace {

// Direct conversations (contacts and room servers) the page lists, newest first.
constexpr int kMaxDirectTracks = 32;

// The history as the page sees it. Conversations are worked out once per request: every channel, and
// the contacts that have messages in the history.
class HistorySource : public eink::Source {
public:
  explicit HistorySource(MyMesh& mesh) : _mesh(mesh), _mem(nullptr) {}
  ~HistorySource() { release(); }

  bool build() {
    release();
    FarscapeWeb& web = _mesh.farscape;
    const int capacity = web.historyCapacity() > 0 ? web.historyCapacity() : 1;
    const size_t bytes = sizeof(eink::Track) * (MAX_GROUP_CHANNELS + kMaxDirectTracks) +
                         PUB_KEY_SIZE * kMaxDirectTracks + sizeof(int16_t) * capacity;
    _mem = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (_mem == nullptr) _mem = heap_caps_malloc(bytes, MALLOC_CAP_8BIT);
    if (_mem == nullptr) return false;
    _tracks = static_cast<eink::Track*>(_mem);
    _keys = reinterpret_cast<uint8_t(*)[PUB_KEY_SIZE]>(_tracks + MAX_GROUP_CHANNELS + kMaxDirectTracks);
    _entryTrack = reinterpret_cast<int16_t*>(_keys + kMaxDirectTracks);
    _trackCount = 0;
    _directCount = 0;

    int16_t channelTrack[MAX_GROUP_CHANNELS];
    for (int i = 0; i < MAX_GROUP_CHANNELS; i++) {
      channelTrack[i] = -1;
      ChannelDetails ch;
      if (!_mesh.getChannel(i, ch) || ch.name[0] == 0) continue;
      eink::Track& t = _tracks[_trackCount];
      t.kind = eink::kChannel;
      snprintf(t.id, sizeof(t.id), "c%d", i);
      StrHelper::strncpy(t.name, ch.name, sizeof(t.name));
      channelTrack[i] = _trackCount++;
    }
    _firstDirect = _trackCount;

    // Newest first, so the conversations listed are the most recent ones.
    _count = web.historyCount();
    for (int i = _count - 1; i >= 0; i--) {
      const FarscapeMsg* m = web.historyAt(i);
      _entryTrack[i] = -1;
      if (m->kind == FarscapeMsg::CHANNEL) {
        if (m->channel < MAX_GROUP_CHANNELS) _entryTrack[i] = channelTrack[m->channel];
      } else if (m->kind == FarscapeMsg::DIRECT) {
        _entryTrack[i] = directTrack(m);
      }
    }
    return true;
  }

  // The full key of a direct conversation, for sending.
  const uint8_t* keyOf(int track) const {
    return track >= _firstDirect && track < _trackCount ? _keys[track - _firstDirect] : nullptr;
  }

  int entryCount() const override { return _count; }

  bool entryAt(int i, eink::Entry& e) const override {
    const FarscapeMsg* m = _mesh.farscape.historyAt(i);
    if (m == nullptr || m->kind == FarscapeMsg::DELETED) return false;
    e.id = m->seq;
    e.time = m->ts;
    e.track = _entryTrack[i];
    e.out = m->out != 0;
    e.problem = m->status == FarscapeMsg::FAILED        ? eink::kFailed
                : m->status == FarscapeMsg::UNCONFIRMED ? eink::kUnconfirmed
                                                        : eink::kNoProblem;
    e.author = m->name;
    e.text = m->text;
    return true;
  }

  int trackCount() const override { return _trackCount; }
  const eink::Track* trackAt(int i) const override { return &_tracks[i]; }

private:
  int16_t directTrack(const FarscapeMsg* m) {
    for (int k = 0; k < _directCount; k++) {
      if (memcmp(_keys[k], m->peer, PUB_KEY_SIZE) == 0) return _firstDirect + k;
    }
    if (_directCount >= kMaxDirectTracks) return -1;
    eink::Track& t = _tracks[_trackCount];
    ContactInfo* c = _mesh.lookupContactByPubKey(m->peer, PUB_KEY_SIZE);
    t.kind = c != nullptr && c->type == ADV_TYPE_ROOM ? eink::kRoom : eink::kDm;
    t.id[0] = 'd';
    mesh::Utils::toHex(&t.id[1], m->peer, 8);
    StrHelper::strncpy(t.name, c != nullptr ? c->name : m->name, sizeof(t.name));
    memcpy(_keys[_directCount++], m->peer, PUB_KEY_SIZE);
    return _trackCount++;
  }

  void release() {
    if (_mem != nullptr) heap_caps_free(_mem);
    _mem = nullptr;
  }

  MyMesh& _mesh;
  void* _mem;
  eink::Track* _tracks;
  uint8_t (*_keys)[PUB_KEY_SIZE];
  int16_t* _entryTrack;
  int _trackCount = 0;
  int _firstDirect = 0;
  int _directCount = 0;
  int _count = 0;
};

}  // namespace

bool MyMesh::handleEink(int what, const char* query, const char* body, const char* token, char* reply,
                        size_t reply_size, int* status) {
  *status = 200;
  HistorySource src(*this);
  if (!src.build()) {
    *status = 503;
    snprintf(reply, reply_size, "Out of memory, try again");
    return true;
  }
  eink::Context ctx;
  ctx.now = getRTCClock()->getCurrentTime();
  ctx.tz_minutes = farscape.tzMinutes();
  ctx.device = _prefs.node_name;
  ctx.token = token;
  ctx.channel_limit = MAX_TEXT_LEN - (int)strlen(_prefs.node_name) - 2;
  ctx.direct_limit = MAX_TEXT_LEN;

  if (what == WebPanelCommandRunner::EinkPage) {
    eink::renderPage(src, ctx, query, reply, reply_size);
    return true;
  }
  if (what == WebPanelCommandRunner::EinkStamp) {
    eink::renderStamp(src, ctx, query, reply, reply_size);
    return true;
  }
  if (what != WebPanelCommandRunner::EinkPost) {
    return false;
  }

  // A reply or new message from the form: to=<track id>, msg=<message replied to>, back=1, text=...
  char to[24], v[16];
  char text[2 * MAX_TEXT_LEN + 1];  // room to say it's too long rather than cut it short
  if (!eink::formValue(body, "to", to, sizeof(to))) {
    *status = 303;
    eink::backLink(nullptr, false, reply, reply_size);
    return true;
  }
  const uint32_t msg = eink::formValue(body, "msg", v, sizeof(v)) ? strtoul(v, nullptr, 10) : 0;
  const bool filtered = eink::formValue(body, "back", v, sizeof(v)) && strcmp(v, "1") == 0;
  const int track = eink::findTrack(src, to);
  if (track < 0) {  // the conversation went away
    *status = 303;
    eink::backLink(nullptr, false, reply, reply_size);
    return true;
  }
  const char* why = nullptr;
  size_t len = 0;
  if (!eink::formValue(body, "text", text, sizeof(text))) {
    why = "too long for one message";
    text[0] = 0;
  } else {
    // Text boxes send line breaks as CR LF; the mesh only needs LF.
    for (size_t i = 0; text[i] != 0; i++) {
      if (text[i] != '\r') text[len++] = text[i];
    }
    text[len] = 0;
    while (len > 0 && (text[len - 1] == ' ' || text[len - 1] == '\n')) text[--len] = 0;
    if (len == 0) why = "write something first";
  }
  if (why == nullptr) {
    char dest[2 * PUB_KEY_SIZE + 2];
    const uint8_t* key = src.keyOf(track);
    if (key != nullptr) {
      dest[0] = 'd';
      mesh::Utils::toHex(&dest[1], key, PUB_KEY_SIZE);
    } else {
      StrHelper::strncpy(dest, to, sizeof(dest));
    }
    int send_status;
    why = webSend(dest, text, len, &send_status);
    if (why == nullptr) {
      *status = 303;
      eink::backLink(to, filtered, reply, reply_size);
      return true;
    }
    if (!src.build()) {  // a failed direct message was added to the history
      *status = 503;
      snprintf(reply, reply_size, "Not sent: %s", why);
      return true;
    }
  }
  if (eink::renderForm(src, ctx, to, msg, filtered, text, why, reply, reply_size) == 0) {
    *status = 303;
    eink::backLink(nullptr, false, reply, reply_size);
  }
  return true;
}

#endif
