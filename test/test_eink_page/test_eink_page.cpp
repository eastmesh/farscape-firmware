#include <gtest/gtest.h>

#include <helpers/web/EinkPage.h>

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

namespace {

struct Msg {
  uint32_t id, time;
  int track;
  bool out;
  uint8_t problem;
  std::string author, text;
};

class FakeSource : public eink::Source {
public:
  FakeSource() {
    add(eink::kChannel, "c0", "Public");
    add(eink::kDm, "d0011223344556677", "Maya");
    add(eink::kRoom, "d8899aabbccddeeff", "Cafe <Room>");
  }
  void add(uint8_t kind, const char* id, const char* name) {
    eink::Track t{};
    t.kind = kind;
    snprintf(t.id, sizeof(t.id), "%s", id);
    snprintf(t.name, sizeof(t.name), "%s", name);
    tracks.push_back(t);
  }
  int entryCount() const override { return (int)msgs.size(); }
  bool entryAt(int i, eink::Entry& e) const override {
    const Msg& m = msgs[i];
    if (m.id == 0) return false;  // a cleared slot
    e = eink::Entry{m.id, m.time, m.track, m.out, m.problem, m.author.c_str(), m.text.c_str()};
    return true;
  }
  int trackCount() const override { return (int)tracks.size(); }
  const eink::Track* trackAt(int i) const override { return &tracks[i]; }
  std::vector<eink::Track> tracks;
  std::vector<Msg> msgs;
};

const uint32_t kNow = 1765360800;  // 2025-12-10 10:00 UTC, a Wednesday

eink::Context ctx(int tz = 0) { return eink::Context{kNow, tz, "Test Radio", "TOKEN123", 140, 160}; }

std::string page(const FakeSource& s, const char* q, int tz = 0) {
  static char buf[16384];
  eink::Context c = ctx(tz);
  size_t n = eink::renderPage(s, c, q, buf, sizeof(buf));
  return std::string(buf, n);
}

// Message texts in page order.
std::vector<std::string> texts(const std::string& html) {
  std::vector<std::string> out;
  size_t at = 0;
  while ((at = html.find("<li class=\"msg", at)) != std::string::npos) {
    size_t b = html.find(":</b> ", at) + 6;
    out.push_back(html.substr(b, html.find('<', b) - b));
    at = b;
  }
  return out;
}

FakeSource twenty() {
  FakeSource s;
  for (uint32_t i = 0; i < 20; i++) s.msgs.push_back(Msg{i + 1, kNow - 2000 + i * 60, 0, false, 0, "Sam", "m" + std::to_string(i)});
  return s;
}

}  // namespace

TEST(EinkPage, LatestPageShowsNewestFirst) {
  FakeSource s = twenty();
  std::string html = page(s, "");
  std::vector<std::string> want;
  for (int i = 19; i >= 12; i--) want.push_back("m" + std::to_string(i));
  EXPECT_EQ(texts(html), want);
  EXPECT_NE(html.find("href=\"/eink?before=1765359520.13\">\xE2\x97\x80 Earlier</a>"), std::string::npos) << html;
  EXPECT_NE(html.find(">Refresh</a>"), std::string::npos);
  EXPECT_NE(html.find("<li class=\"day\">Today</li>"), std::string::npos);
}

TEST(EinkPage, PagesMoveThroughTimeInOrder) {
  FakeSource s = twenty();
  std::vector<std::string> want;
  for (int i = 11; i >= 4; i--) want.push_back("m" + std::to_string(i));
  std::string earlier = page(s, "before=1765359520.13");
  EXPECT_EQ(texts(earlier), want);
  EXPECT_NE(earlier.find(">Later \xE2\x96\xB6</a>"), std::string::npos);
  std::string first = page(s, "before=1765359040.5");
  EXPECT_EQ(texts(first).size(), 4u);
  EXPECT_NE(first.find("<span>\xE2\x97\x80 Earlier</span>"), std::string::npos);
  // Later from the oldest page; a short final page shows the latest full page instead.
  EXPECT_EQ(texts(page(s, "after=1765358980.4")), want);
  EXPECT_EQ(texts(page(s, "after=1765359640.15")), texts(page(s, "")));
  // Older pages don't watch for new messages, so the reader isn't moved.
  EXPECT_EQ(earlier.find("<script>"), std::string::npos);
  EXPECT_NE(page(s, "").find("<script>"), std::string::npos);
}

TEST(EinkPage, SameSecondMessagesOrderById) {
  FakeSource s;
  s.msgs.push_back(Msg{9, kNow, 0, false, 0, "A", "newer id"});
  s.msgs.push_back(Msg{3, kNow, 0, false, 0, "A", "older id"});
  EXPECT_EQ(texts(page(s, "")), (std::vector<std::string>{"newer id", "older id"}));
}

TEST(EinkPage, FilterEscapingAndReplies) {
  FakeSource s;
  s.msgs.push_back(Msg{1, kNow - 100, 0, false, 0, "Sam", "<script>x</script> & co"});
  s.msgs.push_back(Msg{2, kNow - 50, 1, false, 0, "Maya", "private"});
  s.msgs.push_back(Msg{0, kNow - 40, 1, false, 0, "", "cleared"});
  std::string all = page(s, "");
  EXPECT_NE(all.find("&lt;script&gt;x&lt;/script&gt; &amp; co"), std::string::npos);
  EXPECT_EQ(all.find("<script>x"), std::string::npos);
  EXPECT_EQ(all.find("cleared"), std::string::npos);
  EXPECT_NE(all.find("<span class=\"track dm\">DM \xC2\xB7 Maya</span>"), std::string::npos);
  EXPECT_NE(all.find("Room \xC2\xB7 Cafe &lt;Room&gt;"), std::string::npos);
  EXPECT_NE(all.find("<a class=\"reply\" href=\"/eink?reply=2\">Reply</a>"), std::string::npos);
  std::string dm = page(s, "c=d0011223344556677");
  EXPECT_EQ(texts(dm), std::vector<std::string>{"private"});
  EXPECT_NE(dm.find("Showing only <b>DM \xC2\xB7 Maya</b>"), std::string::npos);
  EXPECT_NE(dm.find("href=\"/eink?write=d0011223344556677\">Write a message</a>"), std::string::npos);
  EXPECT_NE(dm.find("href=\"/eink?reply=2&amp;back=1\""), std::string::npos);
  EXPECT_NE(dm.find("\"/eink/stamp?c=d0011223344556677\""), std::string::npos);
  EXPECT_EQ(texts(page(s, "c=nope")).size(), 2u);
}

TEST(EinkPage, ReplyFormQuotesAndMentions) {
  FakeSource s;
  s.msgs.push_back(Msg{7, kNow - 100, 0, false, 0, "Sam", "hello"});
  s.msgs.push_back(Msg{8, kNow - 50, 1, false, 0, "Maya", "hi"});
  std::string r = page(s, "reply=7");
  EXPECT_NE(r.find("<h1>Reply in Public</h1>"), std::string::npos) << r;
  EXPECT_NE(r.find(">@[Sam] </textarea>"), std::string::npos);
  EXPECT_NE(r.find("name=\"k\" value=\"TOKEN123\""), std::string::npos);
  EXPECT_NE(r.find("name=\"to\" value=\"c0\""), std::string::npos);
  EXPECT_NE(r.find("name=\"msg\" value=\"7\""), std::string::npos);
  EXPECT_NE(r.find("maxlength=\"140\""), std::string::npos);
  std::string dm = page(s, "reply=8");
  EXPECT_NE(dm.find("\" required></textarea>"), std::string::npos) << "no mention in a DM";
  EXPECT_NE(dm.find("maxlength=\"160\""), std::string::npos);
  char buf[8192];
  size_t n = eink::renderForm(s, ctx(), "c0", 7, false, "my <draft>", "radio busy", buf, sizeof(buf));
  std::string again(buf, n);
  EXPECT_NE(again.find("<p class=\"error\">Not sent: radio busy</p>"), std::string::npos);
  EXPECT_NE(again.find(">my &lt;draft&gt;</textarea>"), std::string::npos);
  EXPECT_EQ(eink::renderForm(s, ctx(), "c9", 0, false, "", "x", buf, sizeof(buf)), 0u);
  std::string w = page(s, "write=c0");
  EXPECT_NE(w.find("<h1>Write in Public</h1>"), std::string::npos);
  EXPECT_NE(w.find("name=\"back\" value=\"1\""), std::string::npos);
}

TEST(EinkPage, QuietGapsAndDays) {
  FakeSource s;
  s.msgs.push_back(Msg{1, kNow - 86400 - 7500, 0, false, 0, "A", "a"});
  s.msgs.push_back(Msg{2, kNow - 86400, 0, false, 0, "A", "b"});
  s.msgs.push_back(Msg{3, kNow, 0, false, 0, "A", "c"});
  std::string html = page(s, "");
  EXPECT_NE(html.find("2 h 5 min with no messages"), std::string::npos) << html;
  EXPECT_NE(html.find("<li class=\"day\">Yesterday</li>"), std::string::npos);
  EXPECT_NE(html.find("1 d 0 h with no messages"), std::string::npos);
}

TEST(EinkPage, TimeZoneMovesClockAndDay) {
  FakeSource s;
  s.msgs.push_back(Msg{1, kNow, 0, false, 0, "A", "x"});
  EXPECT_NE(page(s, "").find("<time>10:00</time>"), std::string::npos);
  std::string east = page(s, "", 14 * 60);
  EXPECT_NE(east.find("<time>00:00</time>"), std::string::npos);
  EXPECT_NE(east.find("Times are UTC+14;"), std::string::npos);
  EXPECT_NE(page(s, "", -(5 * 60 + 30)).find("UTC\xE2\x88\x92" "5:30"), std::string::npos);
}

TEST(EinkPage, StampChangesOnlyWithWhatThePageShows) {
  FakeSource s = twenty();
  char a[64], b[64];
  eink::Context c = ctx();
  eink::renderStamp(s, c, "", a, sizeof(a));
  s.msgs.push_back(Msg{21, 10, 0, false, 0, "late", "old timestamp"});
  eink::renderStamp(s, c, "", b, sizeof(b));
  EXPECT_STRNE(a, b);
  eink::renderStamp(s, c, "c=d0011223344556677", a, sizeof(a));
  s.msgs.push_back(Msg{22, kNow, 0, false, 0, "x", "channel only"});
  eink::renderStamp(s, c, "c=d0011223344556677", b, sizeof(b));
  EXPECT_STREQ(a, b);
  s.msgs.push_back(Msg{23, kNow, 1, true, 0, "", "dm"});
  eink::renderStamp(s, c, "c=d0011223344556677", a, sizeof(a));
  s.msgs.back().problem = eink::kFailed;
  eink::renderStamp(s, c, "c=d0011223344556677", b, sizeof(b));
  EXPECT_STRNE(a, b);
  c.now += 86400;
  eink::renderStamp(s, c, "c=d0011223344556677", a, sizeof(a));
  EXPECT_STRNE(a, b);
  for (const char* p = a; *p; p++) EXPECT_TRUE(isalnum((unsigned char)*p) || *p == '.' || *p == '-');
}

TEST(EinkPage, AutoUpdateToggleKeepsPosition) {
  FakeSource s = twenty();
  std::string html = page(s, "c=c0&before=1765359520.13");
  EXPECT_NE(html.find("href=\"/eink?c=c0&amp;before=1765359520.13&amp;auto=0\">on"), std::string::npos) << html;
  std::string off = page(s, "c=c0&auto=0");
  EXPECT_NE(off.find("href=\"/eink?c=c0\">off"), std::string::npos);
  EXPECT_EQ(off.find("<script>"), std::string::npos);
  EXPECT_EQ(off.find("http-equiv"), std::string::npos);
}

TEST(EinkPage, NeverOverrunsASmallBuffer) {
  FakeSource s;
  std::string big(150, '&');
  for (uint32_t i = 1; i <= 30; i++) s.msgs.push_back(Msg{i, kNow - 100 + i, 0, false, 0, "Sam", big});
  for (int i = 0; i < 40; i++) {
    char id[8];
    snprintf(id, sizeof(id), "c%d", i + 1);
    s.add(eink::kChannel, id, "a channel with a long name");
  }
  char buf[6000];
  size_t n = eink::renderPage(s, ctx(), "", buf, sizeof(buf));
  ASSERT_LT(n, sizeof(buf));
  std::string html(buf, n);
  EXPECT_NE(html.find("</html>"), std::string::npos) << "the page always closes";
  EXPECT_GT(texts(html).size(), 0u);
}

TEST(EinkPage, FormValuesAreDecoded) {
  char v[32];
  EXPECT_TRUE(eink::formValue("k=AB&text=hi+there%21%C3%A9&to=c1", "text", v, sizeof(v)));
  EXPECT_STREQ(v, "hi there!\xC3\xA9");
  EXPECT_TRUE(eink::formValue("ktext=1&text=", "text", v, sizeof(v)));
  EXPECT_STREQ(v, "");
  EXPECT_FALSE(eink::formValue("a=1", "text", v, sizeof(v)));
  EXPECT_FALSE(eink::formValue("text=%zz", "text", v, sizeof(v)));
  EXPECT_FALSE(eink::formValue("text=0123456789012345678901234567890123", "text", v, sizeof(v)));
}

TEST(EinkPage, CivilDates) {
  eink::Civil c = eink::civil(0, 0);
  EXPECT_EQ(c.year, 1970); EXPECT_EQ(c.month, 1); EXPECT_EQ(c.day, 1); EXPECT_EQ(c.weekday, 4);
  c = eink::civil(1709208000, 0);  // 2024-02-29 12:00 UTC, a Thursday
  EXPECT_EQ(c.month, 2); EXPECT_EQ(c.day, 29); EXPECT_EQ(c.weekday, 4); EXPECT_EQ(c.hour, 12);
  c = eink::civil(0, -60);
  EXPECT_EQ(c.year, 1969); EXPECT_EQ(c.day, 31); EXPECT_EQ(c.hour, 23); EXPECT_EQ(c.weekday, 3);
}

TEST(EinkPage, SignInAndBackLinks) {
  char buf[4096];
  size_t n = eink::renderSignIn("Wrong password", buf, sizeof(buf));
  std::string html(buf, n);
  EXPECT_NE(html.find("<p class=\"error\">Wrong password</p>"), std::string::npos);
  EXPECT_NE(html.find("name=\"a\" value=\"login\""), std::string::npos);
  eink::backLink("d00aa\"<", true, buf, sizeof(buf));
  EXPECT_STREQ(buf, "/eink?c=d00aa");
  eink::backLink("c1", false, buf, sizeof(buf));
  EXPECT_STREQ(buf, "/eink");
}
int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
