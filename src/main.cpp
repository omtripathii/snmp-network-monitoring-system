#include "client.hpp"
#include <charconv>
#include <csignal>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>
#include <thread>

using namespace watch;
namespace {
volatile std::sig_atomic_t stopping = 0;
void stop(int) { stopping = 1; }
unsigned number(std::string arg, unsigned low, unsigned high) {
  unsigned n{};
  auto end = arg.data() + arg.size();
  auto result = std::from_chars(arg.data(), end, n);
  if (result.ec != std::errc{} || result.ptr != end || n < low || n > high)
    throw std::invalid_argument("out of range: " + arg);
  return n;
}
struct Agent {
  std::string name;
  std::unique_ptr<Client> client;
  Monitor monitor;
};
std::vector<Agent> load(const std::string &path, unsigned timeout) {
  std::ifstream in(path);
  std::string line;
  std::vector<Agent> agents;
  std::set<std::string> names;
  const char *value = getenv("NETWATCH_COMMUNITY");
  std::string community = value ? value : "netwatch-lab";
  if (community.empty())
    throw std::runtime_error("empty community");
  while (std::getline(in, line)) {
    std::istringstream row(line.substr(0, line.find('#')));
    std::string name, port, index, extra;
    if (!(row >> name))
      continue;
    if (!(row >> port >> index) || row >> extra || name.size() > 16 ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTU"
                               "VWXYZ0123456789_-") != std::string::npos ||
        !names.insert(name).second || agents.size() >= 16)
      throw std::runtime_error("invalid config row: " + name);
    agents.push_back({name,
                      std::make_unique<Client>(number(port, 1, 65535),
                                               number(index, 1, 2147483647),
                                               timeout, community),
                      {}});
  }
  if (agents.empty())
    throw std::runtime_error("empty or missing config: " + path);
  return agents;
}
std::string decimal(double value) {
  std::ostringstream s;
  s << std::fixed << std::setprecision(2) << value;
  return s.str();
}
int run(int argc, char **argv) {
  if (argc > 7)
    throw std::invalid_argument("too many arguments");
  auto agents = load(argc > 1 ? argv[1] : "lab/nodes.conf",
                     argc > 4 ? number(argv[4], 10, 10000) : 250);
  unsigned rounds = argc > 2 ? number(argv[2], 0, 1000000) : 0;
  unsigned interval = argc > 3 ? number(argv[3], 20, 60000) : 1000;
  unsigned misses = argc > 5 ? number(argv[5], 1, 100) : 2;
  unsigned threshold = argc > 6 ? number(argv[6], 1, 1000000) : 5;
  std::signal(SIGINT, stop);
  std::signal(SIGTERM, stop);
  std::ofstream log("events.log", std::ios::app);
  if (!log)
    throw std::runtime_error("cannot open events.log");
  unsigned alarms = 0, clears = 0, failures = 0;
  auto start = Clock::now();
  for (unsigned round = 1; !stopping && (!rounds || round <= rounds); ++round) {
    auto next = Clock::now() + std::chrono::milliseconds(interval);
    std::vector<std::future<Reading>> futures;
    for (auto &a : agents)
      futures.push_back(
          std::async(std::launch::async, &Client::poll, a.client.get()));
    std::cout << "\nNETWATCH   /   poll " << round
              << "   /   SNMPv2c   /   loopback\n"
              << "NODE              STATE          UPTIME(s)    RX Mbps    TX "
                 "Mbps    ERRORS+\n";
    std::vector<std::string> events;
    for (size_t i = 0; i < agents.size(); ++i) {
      auto &a = agents[i];
      auto &m = a.monitor;
      auto reading = futures[i].get();
      if (!reading.sample)
        ++failures;
      for (auto &event : m.update(reading, misses, threshold)) {
        if (event.find("ALARM") == 0)
          ++alarms;
        else
          ++clears;
        events.push_back(a.name + " " + event);
      }
      std::cout << std::left << std::setw(18) << a.name << std::setw(14)
                << m.state << std::right << std::setw(10)
                << (m.last ? decimal(m.last->ticks / 100.0) : "-")
                << std::setw(11) << (m.rates ? decimal(m.rates->rx) : "-")
                << std::setw(11) << (m.rates ? decimal(m.rates->tx) : "-")
                << std::setw(11)
                << (m.rates ? std::to_string(m.rates->errors) : "-") << '\n';
    }
    for (auto &line : events) {
      std::cout << "  > " << line << '\n';
      auto now = std::time(nullptr);
      log << std::put_time(std::gmtime(&now), "%FT%TZ") << " poll=" << round
          << " " << line << std::endl;
      if (!log)
        throw std::runtime_error("event log write failed");
    }
    std::cout << std::flush;
    if (rounds && round == rounds)
      break;
    while (!stopping && Clock::now() < next)
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  std::cout << "SUMMARY alarms=" << alarms << " clears=" << clears
            << " unsuccessful_polls=" << failures << " elapsed_ms="
            << std::chrono::duration_cast<std::chrono::milliseconds>(
                   Clock::now() - start)
                   .count()
            << '\n';
  return 0;
}
} // namespace
int main(int argc, char **argv) {
  if (argc > 1 && std::string(argv[1]) == "--help") {
    std::cout << "netwatch [config [rounds [interval_ms [timeout_ms "
                 "[miss_limit [error_limit]]]]]]\n";
    return 0;
  }
  setenv("MIBS", "", 1);
  init_snmp("netwatch");
  int code = 1;
  try {
    code = run(argc, argv);
  } catch (const std::exception &e) {
    std::cerr << "netwatch: " << e.what() << '\n';
  }
  snmp_shutdown("netwatch");
  return code;
}
