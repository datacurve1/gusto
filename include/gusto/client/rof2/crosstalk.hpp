#pragma once

#include <string>

namespace gusto::client::rof2 {

// Crosstalk relay client: a background thread keeps a TCP connection to the
// relay (tools/crosstalk_relay.py) in "host:port" form, (re)sending the
// hello line on every connect and forwarding queued outbound lines. Inbound
// relay lines are queued for the render/main thread to drain via
// CrosstalkPopReceived (no game state is touched from the worker thread).
void CrosstalkStart(const std::string& hostPort, const std::string& helloLine);
void CrosstalkStop();
bool CrosstalkRunning();
void CrosstalkSendLine(const std::string& line); // line without trailing newline
bool CrosstalkPopReceived(std::string& line);

} // namespace gusto::client::rof2
