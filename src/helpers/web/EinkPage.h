#pragma once

// The e-reader page at /eink: the timeline for e-ink readers and old browsers (Kindle, PSP and
// similar), with replies, as in the Farscape app's /eink page.
//
// Rendered on the device as plain HTML with no animation and no colour, so it works in old browsers
// and doesn't make e-ink flash. Newest messages appear first, eight to a page, with large Earlier /
// Later links. The latest page updates itself: a few lines of old-browser script ask for a short
// stamp of what it shows (/eink/stamp) and reload only when it changes; without script, it refreshes
// once a minute. Replying needs no script: each message links to a reply form that posts to /eink.
//
// Plain C++ with no Arduino dependencies, so the native tests can check it.

#include <stddef.h>
#include <stdint.h>

namespace eink {

constexpr int kPageSize = 8;
constexpr uint32_t kQuietGap = 30 * 60;   // messages further apart get a "quiet" marker
constexpr int kWatchSecs = 10;            // how often the latest page checks for changes
constexpr int kAutoRefreshSecs = 60;      // refresh for browsers without script

enum Kind : uint8_t { kChannel = 0, kDm = 1, kRoom = 2 };
enum Problem : uint8_t { kNoProblem = 0, kUnconfirmed = 1, kFailed = 2 };

// A conversation. `id` goes in addresses: "c<slot>" for a channel, "d<16 hex digits>" for a contact.
struct Track {
  uint8_t kind;
  char id[20];
  char name[33];
};

struct Entry {
  uint32_t id;     // stable message id (increases with each message)
  uint32_t time;   // Unix seconds
  int track;       // index into the source's tracks, or -1
  bool out;        // we sent it
  uint8_t problem; // Problem, for messages we sent
  const char* author;
  const char* text;
};

class Source {
public:
  virtual ~Source() {}
  virtual int entryCount() const = 0;
  // False for a slot that holds no message.
  virtual bool entryAt(int i, Entry& out) const = 0;
  virtual int trackCount() const = 0;
  virtual const Track* trackAt(int i) const = 0;
  // Whether the conversation list offers this track (channels always, others once they have messages).
  virtual bool listed(int track) const { (void)track; return true; }
};

struct Context {
  uint32_t now;         // Unix seconds
  int tz_minutes;       // local time = UTC + this
  const char* device;   // shown in the header
  const char* token;    // session token, posted back with forms
  int channel_limit;    // longest channel message, in bytes
  int direct_limit;     // longest direct message, in bytes
};

// Appends to a fixed buffer. Once something doesn't fit, `full` is set and nothing more is written;
// callers keep whole pieces with mark()/rewind().
class Writer {
public:
  Writer(char* buf, size_t cap);
  void raw(const char* s);
  void raw(const char* s, size_t n);
  void esc(const char* s, size_t max_len = (size_t)-1);  // HTML-escaped
  void num(long v);
  void two(int v);  // two digits
  size_t len() const { return _len; }
  size_t mark() const { return _len; }
  void rewind(size_t m);
  bool roomFor(size_t n) const { return !full && _len + n < _cap; }
  bool full;

private:
  char* _buf;
  size_t _cap;
  size_t _len;
};

// The style sheet every page links to (/eink.css).
extern const char kStyle[];

// The page for `query` (/eink?...): the timeline, a reply form (reply=<message id>) or a new
// message form (write=<track id>). Returns the length written.
size_t renderPage(const Source& src, const Context& ctx, const char* query, char* buf, size_t cap);

// The form again after sending failed, with what was typed and why. `to` is the track id, `msg` the
// message replied to (0 for none), `filtered` whether it returns to that conversation's page.
// Returns 0 when that conversation is unknown.
size_t renderForm(const Source& src, const Context& ctx, const char* to, uint32_t msg, bool filtered,
                  const char* draft, const char* error, char* buf, size_t cap);

// Short summary of what the latest page for `query` shows (/eink/stamp). Plain ASCII.
size_t renderStamp(const Source& src, const Context& ctx, const char* query, char* buf, size_t cap);

// The sign-in form, with an error when the last try failed (nullptr for none).
size_t renderSignIn(const char* error, char* buf, size_t cap);

// Address to return to after sending into track `to`: the latest page of that conversation when the
// form came from it (`filtered`), else the latest page of everything.
size_t backLink(const char* to, bool filtered, char* buf, size_t cap);

// Finds `key` in a form body or query (a=1&b=2) and URL-decodes its value. False when missing or too long.
bool formValue(const char* form, const char* key, char* out, size_t out_size);

// Track index for an id ("c3", "d0123..."), or -1.
int findTrack(const Source& src, const char* id);

// Local date and time for Unix seconds plus an offset.
struct Civil {
  int year, month, day, hour, minute, weekday;  // weekday 0 = Sunday
};
Civil civil(uint32_t t, int tz_minutes);

}  // namespace eink
