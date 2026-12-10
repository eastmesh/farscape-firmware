#include <gtest/gtest.h>

#include <helpers/web/CaptivePortal.h>

#include <string.h>
#include <vector>

namespace {

const uint8_t kAp[4] = {192, 168, 4, 1};

uint32_t apIp() {
  uint32_t ip;
  memcpy(&ip, kAp, 4);
  return ip;
}

// A query for `name` with the given type, as a phone's resolver sends it (with an EDNS record).
std::vector<uint8_t> query(const char* name, uint16_t type, bool edns = true) {
  std::vector<uint8_t> q = {0x12, 0x34, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, static_cast<uint8_t>(edns ? 1 : 0)};
  const char* p = name;
  while (*p) {
    const char* dot = strchr(p, '.');
    const size_t n = dot ? static_cast<size_t>(dot - p) : strlen(p);
    q.push_back(static_cast<uint8_t>(n));
    q.insert(q.end(), p, p + n);
    p += n + (dot ? 1 : 0);
  }
  q.push_back(0);
  q.push_back(static_cast<uint8_t>(type >> 8));
  q.push_back(static_cast<uint8_t>(type));
  q.push_back(0);
  q.push_back(1);
  if (edns) {
    const uint8_t opt[] = {0, 0, 41, 0x10, 0, 0, 0, 0, 0, 0, 0};
    q.insert(q.end(), opt, opt + sizeof(opt));
  }
  return q;
}

}  // namespace

TEST(CaptivePortalDns, AnswersAQueriesWithTheDevice) {
  auto q = query("captive.apple.com", 1);
  uint8_t r[512];
  const size_t len = CaptivePortal::buildDnsReply(q.data(), q.size(), apIp(), r, sizeof(r));
  const size_t question_end = q.size() - 11;
  ASSERT_EQ(len, question_end + 16);
  EXPECT_EQ(r[0], 0x12);
  EXPECT_EQ(r[1], 0x34);
  EXPECT_EQ(r[2], 0x85);  // response, authoritative, recursion desired kept
  EXPECT_EQ(r[3], 0x00);
  EXPECT_EQ(r[7], 1);   // one answer
  EXPECT_EQ(r[11], 0);  // the EDNS record isn't echoed
  EXPECT_EQ(0, memcmp(r + 12, q.data() + 12, question_end - 12));
  const uint8_t* a = r + question_end;
  EXPECT_EQ(a[0], 0xC0);
  EXPECT_EQ(a[1], 0x0C);
  EXPECT_EQ(a[3], 1);   // type A
  EXPECT_EQ(a[11], 4);  // four bytes of address
  EXPECT_EQ(0, memcmp(a + 12, kAp, 4));
}

TEST(CaptivePortalDns, OtherTypesGetNoAnswer) {
  auto q = query("connectivitycheck.gstatic.com", 28, false);  // AAAA
  uint8_t r[512];
  const size_t len = CaptivePortal::buildDnsReply(q.data(), q.size(), apIp(), r, sizeof(r));
  ASSERT_EQ(len, q.size());
  EXPECT_EQ(r[3], 0);  // no error: the phone then asks for A
  EXPECT_EQ(r[7], 0);
}

TEST(CaptivePortalDns, IgnoresWhatIsNotAPlainQuery) {
  uint8_t r[512];
  auto reply = query("a.b", 1);
  reply[2] |= 0x80;
  EXPECT_EQ(0u, CaptivePortal::buildDnsReply(reply.data(), reply.size(), apIp(), r, sizeof(r)));
  auto update = query("a.b", 1);
  update[2] = 0x28;  // opcode 5
  EXPECT_EQ(0u, CaptivePortal::buildDnsReply(update.data(), update.size(), apIp(), r, sizeof(r)));
  auto two = query("a.b", 1);
  two[5] = 2;
  EXPECT_EQ(0u, CaptivePortal::buildDnsReply(two.data(), two.size(), apIp(), r, sizeof(r)));
  EXPECT_EQ(0u, CaptivePortal::buildDnsReply(r, 5, apIp(), r, sizeof(r)));
}

TEST(CaptivePortalDns, RejectsBrokenNames) {
  uint8_t r[512];
  auto q = query("example.com", 1, false);
  for (size_t cut = 12; cut < q.size(); cut++) {  // every truncation
    EXPECT_EQ(0u, CaptivePortal::buildDnsReply(q.data(), cut, apIp(), r, sizeof(r))) << cut;
  }
  auto ptr = query("example.com", 1, false);
  ptr[12] = 0xC0;  // a pointer in the question
  EXPECT_EQ(0u, CaptivePortal::buildDnsReply(ptr.data(), ptr.size(), apIp(), r, sizeof(r)));
  auto long_label = query("example.com", 1, false);
  long_label[12] = 200;  // runs off the end
  EXPECT_EQ(0u, CaptivePortal::buildDnsReply(long_label.data(), long_label.size(), apIp(), r, sizeof(r)));
}

TEST(CaptivePortalDns, NeedsRoomForTheReply) {
  auto q = query("example.com", 1, false);
  uint8_t r[512];
  EXPECT_EQ(0u, CaptivePortal::buildDnsReply(q.data(), q.size(), apIp(), r, q.size() + 15));
  EXPECT_EQ(q.size() + 16, CaptivePortal::buildDnsReply(q.data(), q.size(), apIp(), r, q.size() + 16));
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
