#pragma once
#include "model.hpp"
#include <memory>
#include <net-snmp/net-snmp-config.h>
#include <net-snmp/net-snmp-includes.h>
#include <stdexcept>

namespace watch {
class Client {
  void *handle;
  std::vector<std::vector<oid>> ids;

public:
  Client(unsigned port, unsigned index, unsigned timeout, std::string community)
      : ids{{1, 3, 6, 1, 2, 1, 1, 3, 0},
            {1, 3, 6, 1, 2, 1, 2, 2, 1, 8, index},
            {1, 3, 6, 1, 2, 1, 31, 1, 1, 1, 6, index},
            {1, 3, 6, 1, 2, 1, 31, 1, 1, 1, 10, index},
            {1, 3, 6, 1, 2, 1, 2, 2, 1, 14, index},
            {1, 3, 6, 1, 2, 1, 31, 1, 1, 1, 19, index}} {
    auto peer = "udp:127.0.0.1:" + std::to_string(port);
    netsnmp_session session;
    snmp_sess_init(&session);
    session.peername = peer.data();
    session.version = SNMP_VERSION_2c;
    session.community = reinterpret_cast<u_char *>(community.data());
    session.community_len = community.size();
    session.timeout = timeout * 1000L;
    session.retries = 0;
    handle = snmp_sess_open(&session);
    if (!handle)
      throw std::runtime_error("session initialization failed");
  }
  Client(const Client &) = delete;
  ~Client() { snmp_sess_close(handle); }
  Reading poll() {
    using Pdu = std::unique_ptr<netsnmp_pdu, decltype(&snmp_free_pdu)>;
    Pdu request(snmp_pdu_create(SNMP_MSG_GET), snmp_free_pdu);
    if (!request)
      throw std::bad_alloc();
    for (auto &id : ids)
      if (!snmp_add_null_var(request.get(), id.data(), id.size()))
        throw std::bad_alloc();
    netsnmp_pdu *raw = nullptr;
    // Net-SNMP takes ownership of the request even on failure.
    int result = snmp_sess_synch_response(handle, request.release(), &raw);
    Pdu reply(raw, snmp_free_pdu);
    if (result == STAT_TIMEOUT)
      return {{}, "TIMEOUT"};
    if (result != STAT_SUCCESS || !reply || reply->errstat != SNMP_ERR_NOERROR)
      return {{}, "SNMP_ERROR"};
    auto *v = reply->variables;
    const int types[] = {ASN_TIMETICKS, ASN_INTEGER, ASN_COUNTER64,
                         ASN_COUNTER64, ASN_COUNTER, ASN_TIMETICKS};
    uint64_t fields[6]{};
    for (size_t i = 0; i < ids.size(); ++i) {
      if (!v || v->type != types[i] || !v->val.string ||
          snmp_oid_compare(v->name, v->name_length, ids[i].data(),
                           ids[i].size()))
        return {{}, "BAD_DATA"};
      if (v->type == ASN_COUNTER64)
        fields[i] =
            (uint64_t(v->val.counter64->high) << 32) | v->val.counter64->low;
      else
        fields[i] = static_cast<uint32_t>(*v->val.integer);
      v = v->next_variable;
    }
    if (v || fields[1] < 1 || fields[1] > 7)
      return {{}, "BAD_DATA"};
    return {Sample{fields[0], fields[1], fields[2], fields[3], fields[4],
                   fields[5]},
            {}};
  }
};
} // namespace watch
