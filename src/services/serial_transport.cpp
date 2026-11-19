#include "services/serial_transport.hpp"
#include "platform_paths.hpp"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <functional>
#include <poll.h>
#include <sys/file.h>
#include <termios.h>
#include <unistd.h>

namespace {
using Clock = std::chrono::steady_clock;
std::string failure(const char* action)
{
    return std::string(action) + ": " + std::strerror(errno);
}
bool terminal(const std::string& response, const char* token)
{
    const auto padded = "\n" + response;
    const auto pos    = padded.find(std::string("\n") + token);
    if (pos == std::string::npos) return false;
    const auto end = pos + 1 + std::strlen(token);
    return end == padded.size() || padded[end] == '\r' || padded[end] == '\n';
}
}  // namespace
SerialTransport::~SerialTransport()
{
    close();
}
void SerialTransport::close() noexcept
{
    if (fd_ >= 0) ::close(fd_);
    if (lock_fd_ >= 0) {
        flock(lock_fd_, LOCK_UN);
        ::close(lock_fd_);
    }
    fd_ = lock_fd_ = -1;
}
bool SerialTransport::open(const std::string& path, std::string& error)
{
    if (fd_ >= 0) return true;
    const auto lock = path == LILYGO_UI_DEFAULT_MODEM_PATH
                          ? "/tmp/lilygo_nrf9151_uart.lock"
                          : "/tmp/lilygo-cellular-" + std::to_string(std::hash<std::string>{}(path)) + ".lock";
    lock_fd_        = ::open(lock.c_str(), O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (lock_fd_ < 0) {
        error = failure("Cannot open UART lock");
        return false;
    }
    if (flock(lock_fd_, LOCK_EX | LOCK_NB) != 0) {
        error = "UART is busy in another application";
        close();
        return false;
    }
    fd_ = ::open(path.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd_ < 0) {
        error = failure(("Cannot open " + path).c_str());
        close();
        return false;
    }
    termios options{};
    if (tcgetattr(fd_, &options) != 0) {
        error = failure("Cannot read serial settings");
        close();
        return false;
    }
    cfmakeraw(&options);
    cfsetispeed(&options, B115200);
    cfsetospeed(&options, B115200);
    options.c_cflag |= CLOCAL | CREAD;
    options.c_cflag &= ~(PARENB | CSTOPB | CSIZE);
    options.c_cflag |= CS8;
#ifdef CRTSCTS
    options.c_cflag &= ~CRTSCTS;
#endif
    options.c_cc[VMIN]  = 0;
    options.c_cc[VTIME] = 0;
    if (tcsetattr(fd_, TCSANOW, &options) != 0) {
        error = failure("Cannot set serial settings");
        close();
        return false;
    }
    tcflush(fd_, TCIFLUSH);
    return true;
}
bool SerialTransport::write_all(const std::string& bytes, int timeout_ms, std::string& error)
{
    if (fd_ < 0) {
        error = "UART is not open";
        return false;
    }
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    std::size_t sent    = 0;
    while (sent < bytes.size() && !stopped_) {
        if (Clock::now() >= deadline) {
            error = "UART write timed out";
            return false;
        }
        pollfd item{fd_, POLLOUT, 0};
        const int ready = ::poll(&item, 1, 50);
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0 || (item.revents & (POLLERR | POLLHUP | POLLNVAL))) {
            error = "UART disconnected";
            close();
            return false;
        }
        if (ready == 0) continue;
        const auto count = ::write(fd_, bytes.data() + sent, bytes.size() - sent);
        if (count < 0 && (errno == EAGAIN || errno == EINTR)) continue;
        if (count <= 0) {
            error = failure("UART write failed");
            close();
            return false;
        }
        sent += static_cast<std::size_t>(count);
    }
    if (stopped_) {
        error = "Cancelled";
        return false;
    }
    return true;
}
std::string SerialTransport::read_available(int timeout_ms, std::string& error)
{
    if (fd_ < 0 || stopped_) return {};
    pollfd item{fd_, POLLIN, 0};
    const int ready = ::poll(&item, 1, std::max(0, std::min(timeout_ms, 50)));
    if (ready < 0 && errno == EINTR) return {};
    if (ready < 0 || (item.revents & (POLLERR | POLLHUP | POLLNVAL))) {
        error = "UART disconnected";
        close();
        return {};
    }
    if (ready <= 0) return {};
    char bytes[2048];
    const auto count = ::read(fd_, bytes, sizeof(bytes));
    if (count < 0 && (errno == EAGAIN || errno == EINTR)) return {};
    if (count < 0) {
        error = failure("UART read failed");
        close();
        return {};
    }
    return count > 0 ? std::string(bytes, static_cast<std::size_t>(count)) : std::string{};
}
bool SerialTransport::exchange(const std::string& command, std::string& response, int timeout_ms, std::string& error)
{
    response.clear();
    if (!write_all(command + "\r\n", timeout_ms, error)) return false;
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    while (Clock::now() < deadline && !stopped_) {
        const auto bytes = read_available(50, error);
        if (!error.empty()) return false;
        response += bytes;
        if (response.size() > 32768) {
            error = "Modem response exceeds 32 KiB";
            return false;
        }
        if (terminal(response, "ERROR") || response.find("+CME ERROR:") != std::string::npos ||
            response.find("+CMS ERROR:") != std::string::npos) {
            error = "Modem rejected the command";
            return false;
        }
        if (terminal(response, "OK")) return true;
    }
    error = stopped_ ? "Cancelled" : "Modem response timed out";
    // A delayed terminator must never be mistaken for the next command's reply.
    close();
    return false;
}
