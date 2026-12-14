// vhid-bridge: one virtual HID keyboard (Karabiner DriverKit) driven by text lines on 127.0.0.1:8767.
//   "down <usage>" / "up <usage>" / "reset"   (usage = HID keyboard/keypad usage, e.g. 89 = keypad 1)
// Run as root (the driver's socket is root-only). All keys are released when a client disconnects.
#include <arpa/inet.h>
#include <atomic>
#include <csignal>
#include <iostream>
#include <mutex>
#include <netinet/in.h>
#include <pqrs/karabiner/driverkit/virtual_hid_device_driver.hpp>
#include <pqrs/karabiner/driverkit/virtual_hid_device_service.hpp>
#include <pqrs/osx/autorelease_pool.hpp>
#include <set>
#include <sstream>
#include <sys/socket.h>
#include <unistd.h>

namespace hr = pqrs::karabiner::driverkit::virtual_hid_device_driver::hid_report;
namespace svc = pqrs::karabiner::driverkit::virtual_hid_device_service;

static std::atomic<bool> ready(false);
static std::mutex mtx;
static std::set<uint16_t> held;
static std::unique_ptr<svc::client> client;

static void post() {  // caller holds mtx
  hr::keyboard_input report;
  for (auto u : held) report.keys.insert(u);
  if (client) client->async_post_report(report);
}

static void handle(const std::string& line) {
  std::istringstream in(line);
  std::string cmd;
  int usage = -1;
  in >> cmd >> usage;
  std::lock_guard<std::mutex> lock(mtx);
  if (cmd == "down" && usage > 0) held.insert(usage);
  else if (cmd == "up" && usage > 0) held.erase(usage);
  else if (cmd == "reset") held.clear();
  else { std::cout << "ignored: " << line << std::endl; return; }
  post();
  std::cout << line << "  -> held " << held.size() << (ready ? "" : "  (keyboard NOT ready)") << std::endl;
}

int main() {
  std::signal(SIGPIPE, SIG_IGN);
  pqrs::dispatcher::extra::initialize_shared_dispatcher(pqrs::osx::autorelease_pool::execute_with_autorelease_pool);
  client = std::make_unique<svc::client>();
  auto conn = client->connect({
      .warning_reported = [](auto&& m) { std::cout << "warning: " << m << std::endl; },
      .connected = [] {
        std::cout << "connected to daemon" << std::endl;
        svc::virtual_hid_keyboard_parameters p;
        p.set_country_code(pqrs::hid::country_code::us);
        client->async_virtual_hid_keyboard_initialize(p);
      },
      .connect_failed = [](auto&& e) { std::cout << "connect_failed " << e << " (is the daemon running?)" << std::endl; },
      .closed = [] { std::cout << "daemon connection closed" << std::endl; ready = false; },
      .error_occurred = [](auto&& e) { std::cout << "error " << e << std::endl; },
      .driver_activated = [](auto&& v) { static std::optional<bool> p; if (p != v) { std::cout << "driver_activated " << v << std::endl; p = v; } },
      .driver_connected = [](auto&& v) { static std::optional<bool> p; if (p != v) { std::cout << "driver_connected " << v << std::endl; p = v; } },
      .driver_version_mismatched = [](auto&& v) { static std::optional<bool> p; if (p != v) { std::cout << "driver_version_mismatched " << v << std::endl; p = v; } },
      .virtual_hid_keyboard_ready = [](auto&& r) { if (ready != r) std::cout << "virtual_hid_keyboard_ready " << r << std::endl; ready = r; },
  });
  client->async_start();

  int srv = socket(AF_INET, SOCK_STREAM, 0);
  int one = 1;
  setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(8767);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (bind(srv, (sockaddr*)&a, sizeof a) || listen(srv, 1)) { perror("bind/listen 127.0.0.1:8767"); return 1; }
  std::cout << "listening on 127.0.0.1:8767" << std::endl;

  for (;;) {
    int c = accept(srv, nullptr, nullptr);
    if (c < 0) continue;
    std::cout << "client connected" << std::endl;
    std::string buf;
    char tmp[512];
    ssize_t n;
    while ((n = read(c, tmp, sizeof tmp)) > 0) {
      buf.append(tmp, n);
      size_t pos;
      while ((pos = buf.find('\n')) != std::string::npos) {
        std::string line = buf.substr(0, pos);
        buf.erase(0, pos + 1);
        if (!line.empty()) handle(line);
        write(c, "ok\n", 3);
      }
    }
    close(c);
    handle("reset");
    std::cout << "client disconnected (all keys released)" << std::endl;
  }
}
