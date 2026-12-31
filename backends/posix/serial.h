// Web2Native — puerto serie con termios (macOS). Un hilo lee y otro escribe.
#pragma once
#ifndef _WIN32
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#if defined(__APPLE__) && __has_include(<IOKit/serial/ioss.h>)  // iOS no la trae
#include <IOKit/serial/ioss.h>
#endif
namespace w2n {
class SerialPort {
public:
    static std::shared_ptr<SerialPort> open(const std::string& path, int baud, int bits, int stop, const std::string& parity, bool flow, std::function<void(std::string)> data, std::function<void()> gone, std::string& err) {
        int fd = ::open(path.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK); if (fd < 0) { err = "no se pudo abrir " + path + ": " + strerror(errno); return nullptr; } ioctl(fd, TIOCEXCL); termios t; if (tcgetattr(fd, &t)) { err = strerror(errno); ::close(fd); return nullptr; }
        cfmakeraw(&t); t.c_cflag |= CLOCAL | CREAD; t.c_cflag &= ~(CSIZE | CSTOPB | PARENB | PARODD | CRTSCTS); t.c_cflag |= bits == 7 ? CS7 : CS8; if (stop == 2) t.c_cflag |= CSTOPB; if (parity == "even") t.c_cflag |= PARENB; if (parity == "odd") t.c_cflag |= PARENB | PARODD; if (flow) t.c_cflag |= CRTSCTS; t.c_cc[VMIN] = 0; t.c_cc[VTIME] = 0;
        static const std::pair<int, speed_t> std_[] = {{300, B300}, {1200, B1200}, {2400, B2400}, {4800, B4800}, {9600, B9600}, {19200, B19200}, {38400, B38400}, {57600, B57600}, {115200, B115200}, {230400, B230400}}; speed_t sp = B9600; bool known = false; for (auto& x : std_) if (x.first == baud) { sp = x.second; known = true; } cfsetispeed(&t, sp); cfsetospeed(&t, sp); if (tcsetattr(fd, TCSANOW, &t)) { err = strerror(errno); ::close(fd); return nullptr; }
#ifdef IOSSIOSPEED
        if (!known) { speed_t v = (speed_t)baud; if (ioctl(fd, IOSSIOSPEED, &v) == -1) { err = "velocidad no admitida: " + std::to_string(baud); ::close(fd); return nullptr; } }
#else
        if (!known) { err = "velocidad no admitida: " + std::to_string(baud); ::close(fd); return nullptr; }
#endif
        tcflush(fd, TCIOFLUSH); auto p = std::shared_ptr<SerialPort>(new SerialPort); p->s_->fd = fd; auto s = p->s_; std::thread([s, data = std::move(data), gone = std::move(gone)] { char b[4096]; while (!s->stop) { pollfd f{s->fd, POLLIN, 0}; int r = poll(&f, 1, 100); if (s->stop) break; if (r <= 0) continue; ssize_t n = ::read(s->fd, b, sizeof b); if (n > 0) data(std::string(b, n)); else if (n == 0 || (errno != EAGAIN && errno != EINTR)) { if (!s->stop) gone(); break; } } std::lock_guard<std::mutex> l(s->m); s->reader = false; if (!s->writer) ::close(s->fd); }).detach();
        std::thread([s] { for (;;) { Job j; { std::unique_lock<std::mutex> l(s->m); s->cv.wait(l, [&] { return s->stop || !s->q.empty(); }); if (s->q.empty() || s->stop) break; j = std::move(s->q.front()); s->q.pop_front(); } size_t at = 0; bool ok = true; while (at < j.d.size() && !s->stop) { ssize_t n = ::write(s->fd, j.d.data() + at, j.d.size() - at); if (n > 0) { at += n; continue; } if (n < 0 && errno != EAGAIN && errno != EINTR) { ok = false; break; } pollfd f{s->fd, POLLOUT, 0}; poll(&f, 1, 100); } j.done(ok && at == j.d.size()); } std::lock_guard<std::mutex> l(s->m); s->writer = false; if (!s->reader) ::close(s->fd); }).detach(); return p;
    }
    ~SerialPort() { { std::lock_guard<std::mutex> l(s_->m); s_->stop = true; } s_->cv.notify_all(); }
    void write(std::string d, std::function<void(bool)> done) { { std::lock_guard<std::mutex> l(s_->m); s_->q.push_back({std::move(d), std::move(done)}); } s_->cv.notify_all(); }
    void signals(int dtr, int rts, int brk) { auto set = [&](int bit, int v) { if (v >= 0) ioctl(s_->fd, v ? TIOCMBIS : TIOCMBIC, &bit); }; set(TIOCM_DTR, dtr); set(TIOCM_RTS, rts); if (brk >= 0) ioctl(s_->fd, brk ? TIOCSBRK : TIOCCBRK, 0); }
    int lines() { int v = 0; ioctl(s_->fd, TIOCMGET, &v); return (v & TIOCM_CTS ? 1 : 0) | (v & TIOCM_CAR ? 2 : 0) | (v & TIOCM_DSR ? 4 : 0) | (v & TIOCM_RI ? 8 : 0); }
private:
    struct Job { std::string d; std::function<void(bool)> done; }; struct State { int fd = -1; std::mutex m; std::condition_variable cv; std::deque<Job> q; std::atomic<bool> stop{false}; bool reader = true, writer = true; }; std::shared_ptr<State> s_ = std::make_shared<State>();
};
}  // namespace w2n
#endif
