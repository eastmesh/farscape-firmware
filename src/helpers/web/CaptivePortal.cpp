#include "CaptivePortal.h"

#include <string.h>

#if defined(ESP_PLATFORM)
  #include <Arduino.h>
  #include <fcntl.h>
  #include <lwip/sockets.h>
#endif

namespace {
constexpr size_t kDnsHeaderSize = 12;
constexpr uint16_t kTypeA = 1;
constexpr uint16_t kTypeAny = 255;
constexpr uint16_t kClassIn = 1;
constexpr uint32_t kAnswerTtl = 30;  // seconds; short, as the answer is only true on this network

uint16_t get16(const uint8_t* p) {
  return static_cast<uint16_t>((p[0] << 8) | p[1]);
}

void put16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v >> 8);
  p[1] = static_cast<uint8_t>(v);
}
}  // namespace

size_t CaptivePortal::buildDnsReply(const uint8_t* query, size_t query_len, uint32_t ap_ip, uint8_t* reply,
                                    size_t reply_size) {
  if (query == nullptr || reply == nullptr || query_len < kDnsHeaderSize) {
    return 0;
  }
  const uint8_t flags = query[2];
  if ((flags & 0x80) != 0 || (flags & 0x78) != 0) {  // a reply, or not a standard query
    return 0;
  }
  if (get16(&query[4]) != 1) {  // exactly one question, as every resolver sends
    return 0;
  }

  // The question: a name of labels, then type and class.
  size_t pos = kDnsHeaderSize;
  while (true) {
    if (pos >= query_len) {
      return 0;
    }
    const uint8_t label = query[pos];
    if (label == 0) {
      pos++;
      break;
    }
    if (label > 63) {  // compression pointers have no place in a question
      return 0;
    }
    pos += 1 + label;
  }
  if (pos + 4 > query_len) {
    return 0;
  }
  const uint16_t qtype = get16(&query[pos]);
  const uint16_t qclass = get16(&query[pos + 2]);
  const size_t question_end = pos + 4;

  const bool answer = ap_ip != 0 && (qtype == kTypeA || qtype == kTypeAny) && qclass == kClassIn;
  const size_t len = question_end + (answer ? 16 : 0);
  if (len > reply_size) {
    return 0;
  }

  memcpy(reply, query, question_end);
  reply[2] = static_cast<uint8_t>(0x84 | (flags & 0x01));  // response, authoritative, keep "recursion desired"
  reply[3] = 0;                                             // no error
  put16(&reply[6], answer ? 1 : 0);
  put16(&reply[8], 0);
  put16(&reply[10], 0);  // drop any EDNS record of the query
  if (answer) {
    uint8_t* a = &reply[question_end];
    put16(&a[0], 0xC00C);  // the name: a pointer to the question's
    put16(&a[2], kTypeA);
    put16(&a[4], kClassIn);
    a[6] = static_cast<uint8_t>(kAnswerTtl >> 24);
    a[7] = static_cast<uint8_t>(kAnswerTtl >> 16);
    a[8] = static_cast<uint8_t>(kAnswerTtl >> 8);
    a[9] = static_cast<uint8_t>(kAnswerTtl);
    put16(&a[10], 4);
    memcpy(&a[12], &ap_ip, 4);  // already in network byte order
  }
  return len;
}

#if defined(ESP_PLATFORM)

CaptivePortal::CaptivePortal()
    : _sock(-1), _active(false), _ap_ip(0), _done{0}, _done_next(0), _mux(portMUX_INITIALIZER_UNLOCKED) {
}

void CaptivePortal::update(bool active, uint32_t ap_ip) {
  if (!active || ap_ip == 0) {
    if (_active.load() || _sock >= 0) {
      _active.store(false);
      closeSocket();
      portENTER_CRITICAL(&_mux);
      memset(_done, 0, sizeof(_done));
      _done_next = 0;
      portEXIT_CRITICAL(&_mux);
    }
    return;
  }
  if (_sock < 0 || _ap_ip.load() != ap_ip) {
    closeSocket();
    openSocket(ap_ip);
  }
  _ap_ip.store(ap_ip);
  _active.store(true);
  serveDns();
}

bool CaptivePortal::isActive() const {
  return _active.load();
}

uint32_t CaptivePortal::apIp() const {
  return _ap_ip.load();
}

void CaptivePortal::markDone(uint32_t client_ip) {
  if (client_ip == 0 || isDone(client_ip)) {
    return;
  }
  portENTER_CRITICAL(&_mux);
  _done[_done_next] = client_ip;
  _done_next = static_cast<uint8_t>((_done_next + 1) % kMaxDone);
  portEXIT_CRITICAL(&_mux);
}

bool CaptivePortal::isDone(uint32_t client_ip) const {
  bool found = false;
  portENTER_CRITICAL(&_mux);
  for (int i = 0; i < kMaxDone && !found; i++) {
    found = client_ip != 0 && _done[i] == client_ip;
  }
  portEXIT_CRITICAL(&_mux);
  return found;
}

void CaptivePortal::openSocket(uint32_t ap_ip) {
  int sock = lwip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (sock < 0) {
    return;
  }
  // Bound to the setup network's address only, so nothing on the home Wi-Fi gets these answers.
  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_port = htons(53);
  addr.sin_addr.s_addr = ap_ip;
  if (lwip_bind(sock, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) != 0) {
    lwip_close(sock);
    return;
  }
  lwip_fcntl(sock, F_SETFL, lwip_fcntl(sock, F_GETFL, 0) | O_NONBLOCK);
  _sock = sock;
  Serial.printf("[WEB] captive portal dns up\n");
}

void CaptivePortal::closeSocket() {
  if (_sock >= 0) {
    lwip_close(_sock);
    _sock = -1;
    Serial.printf("[WEB] captive portal dns down\n");
  }
}

void CaptivePortal::serveDns() {
  if (_sock < 0) {
    return;
  }
  uint8_t query[512];
  uint8_t reply[512];
  for (int i = 0; i < 8; i++) {  // a few per loop, so a burst of lookups can't hold up the mesh
    struct sockaddr_in from;
    socklen_t from_len = sizeof(from);
    const int n = lwip_recvfrom(_sock, query, sizeof(query), 0, reinterpret_cast<struct sockaddr*>(&from), &from_len);
    if (n <= 0) {
      return;
    }
    const size_t len = buildDnsReply(query, static_cast<size_t>(n), _ap_ip.load(), reply, sizeof(reply));
    if (len > 0) {
      lwip_sendto(_sock, reply, len, 0, reinterpret_cast<struct sockaddr*>(&from), from_len);
    }
  }
}

#else

CaptivePortal::CaptivePortal() {
}

void CaptivePortal::update(bool, uint32_t) {
}

bool CaptivePortal::isActive() const {
  return false;
}

uint32_t CaptivePortal::apIp() const {
  return 0;
}

void CaptivePortal::markDone(uint32_t) {
}

bool CaptivePortal::isDone(uint32_t) const {
  return false;
}

#endif
