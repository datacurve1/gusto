#include "gusto/client/rof2/crosstalk.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <utility>

namespace gusto::client::rof2 {
namespace {

std::thread g_worker;
std::atomic<bool> g_started{false};
std::mutex g_queueMutex;
std::queue<std::string> g_sendQueue;
std::queue<std::string> g_recvQueue;

bool SendAll(SOCKET sock, const std::string& data) {
  std::size_t sent = 0;
  while (sent < data.size()) {
    const int n = send(sock, data.data() + sent, static_cast<int>(data.size() - sent), 0);
    if (n <= 0) return false;
    sent += static_cast<std::size_t>(n);
  }
  return true;
}

void SleepWhileStarted(int millis) {
  for (int waited = 0; waited < millis && g_started.load(); waited += 100)
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
}

void WorkerMain(std::string hostPort, std::string helloLine) {
  WSAData wsa{};
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return;
  while (g_started.load()) {
    const std::size_t colon = hostPort.rfind(':');
    if (colon == std::string::npos || colon == 0 || colon + 1 >= hostPort.size()) {
      SleepWhileStarted(5000); // malformed relay setting; retry in case it is fixed
      continue;
    }
    const std::string host = hostPort.substr(0, colon);
    const std::string port = hostPort.substr(colon + 1);
    addrinfo hints{};
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_UNSPEC;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0 || !res) {
      SleepWhileStarted(5000);
      continue;
    }
    SOCKET sock = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    bool connected = sock != INVALID_SOCKET &&
                     connect(sock, res->ai_addr, static_cast<int>(res->ai_addrlen)) == 0;
    freeaddrinfo(res);
    if (!connected) {
      if (sock != INVALID_SOCKET) closesocket(sock);
      SleepWhileStarted(5000);
      continue;
    }
    if (!helloLine.empty()) connected = SendAll(sock, helloLine + "\n");
    std::string buffer;
    while (connected && g_started.load()) {
      fd_set rfds{};
      FD_ZERO(&rfds);
      FD_SET(sock, &rfds);
      timeval tv{};
      tv.tv_sec = 0;
      tv.tv_usec = 200000;
      const int selected = select(0, &rfds, nullptr, nullptr, &tv);
      if (selected < 0) break;
      if (selected > 0 && FD_ISSET(sock, &rfds)) {
        char tmp[4096]{};
        const int n = recv(sock, tmp, static_cast<int>(sizeof(tmp)), 0);
        if (n <= 0) break;
        buffer.append(tmp, static_cast<std::size_t>(n));
        std::size_t pos = 0;
        while ((pos = buffer.find('\n')) != std::string::npos) {
          std::string line = buffer.substr(0, pos);
          buffer.erase(0, pos + 1);
          if (!line.empty() && line.back() == '\r') line.pop_back();
          if (!line.empty()) {
            std::lock_guard<std::mutex> lock(g_queueMutex);
            if (g_recvQueue.size() < 256) g_recvQueue.push(std::move(line));
          }
        }
        if (buffer.size() > 65536) buffer.clear(); // peer ignoring the line protocol
      }
      for (;;) {
        std::string line;
        {
          std::lock_guard<std::mutex> lock(g_queueMutex);
          if (g_sendQueue.empty()) break;
          line = std::move(g_sendQueue.front());
          g_sendQueue.pop();
        }
        if (!SendAll(sock, line + "\n")) { connected = false; break; }
      }
    }
    closesocket(sock);
    SleepWhileStarted(3000); // reconnect delay (also re-sends the hello line)
  }
  WSACleanup();
}

} // namespace

void CrosstalkStart(const std::string& hostPort, const std::string& helloLine) {
  CrosstalkStop();
  {
    std::lock_guard<std::mutex> lock(g_queueMutex);
    std::queue<std::string>().swap(g_sendQueue);
    std::queue<std::string>().swap(g_recvQueue);
  }
  g_started.store(true);
  g_worker = std::thread(WorkerMain, hostPort, helloLine);
}

void CrosstalkStop() {
  if (!g_started.exchange(false)) return;
  if (g_worker.joinable()) g_worker.join();
}

bool CrosstalkRunning() { return g_started.load(); }

void CrosstalkSendLine(const std::string& line) {
  std::lock_guard<std::mutex> lock(g_queueMutex);
  if (g_sendQueue.size() < 128) g_sendQueue.push(line);
}

bool CrosstalkPopReceived(std::string& line) {
  std::lock_guard<std::mutex> lock(g_queueMutex);
  if (g_recvQueue.empty()) return false;
  line = std::move(g_recvQueue.front());
  g_recvQueue.pop();
  return true;
}

} // namespace gusto::client::rof2
