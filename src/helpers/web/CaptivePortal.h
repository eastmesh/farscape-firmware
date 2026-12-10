#pragma once

#include <stddef.h>
#include <stdint.h>

#if defined(ESP_PLATFORM)
  #include <freertos/FreeRTOS.h>

  #include <atomic>
#endif

// Captive portal for the open setup network: a DNS responder that answers every name
// with the device's address, so a phone's "is there internet?" check reaches the web
// server, which then shows the landing page (/portal). A phone that presses Done there
// is remembered (by its address) and gets the answer its check expects from then on,
// so it stays on the network without asking again.
//
// update() runs on the main loop; the rest is also called from the httpd task.
class CaptivePortal {
public:
  CaptivePortal();

  // ap_ip in network byte order (as lwIP and IPAddress hold it); 0 stops the portal.
  void update(bool active, uint32_t ap_ip);
  bool isActive() const;
  uint32_t apIp() const;
  void markDone(uint32_t client_ip);
  bool isDone(uint32_t client_ip) const;

  // A DNS reply for one query: every A question gets ap_ip, anything else no answer.
  // Returns the reply length, or 0 to send nothing. Plain code, for the native tests.
  static size_t buildDnsReply(const uint8_t* query, size_t query_len, uint32_t ap_ip, uint8_t* reply,
                              size_t reply_size);

private:
#if defined(ESP_PLATFORM)
  static constexpr int kMaxDone = 8;  // the setup network takes at most a few phones at once

  void openSocket(uint32_t ap_ip);
  void closeSocket();
  void serveDns();

  int _sock;
  std::atomic<bool> _active;
  std::atomic<uint32_t> _ap_ip;
  uint32_t _done[kMaxDone];
  uint8_t _done_next;
  mutable portMUX_TYPE _mux;
#endif
};
