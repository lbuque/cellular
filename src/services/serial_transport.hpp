#ifndef LILYGO_UI_CELLULAR_SERIAL_TRANSPORT_HPP
#define LILYGO_UI_CELLULAR_SERIAL_TRANSPORT_HPP
#include <atomic>
#include <string>

class SerialTransport {
public:
    explicit SerialTransport(std::atomic<bool>& stopped) : stopped_(stopped)
    {
    }
    ~SerialTransport();
    SerialTransport(const SerialTransport&)            = delete;
    SerialTransport& operator=(const SerialTransport&) = delete;
    bool open(const std::string& path, std::string& error);
    void close() noexcept;
    bool is_open() const noexcept
    {
        return fd_ >= 0;
    }
    bool write_all(const std::string& bytes, int timeout_ms, std::string& error);
    bool exchange(const std::string& command, std::string& response, int timeout_ms, std::string& error);
    std::string read_available(int timeout_ms, std::string& error);

private:
    std::atomic<bool>& stopped_;
    int fd_      = -1;
    int lock_fd_ = -1;
};
#endif
