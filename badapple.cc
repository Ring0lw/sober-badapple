// badapple.cc
// Made by Ring0 at 2026-12-22
// Updated at 2026-12-22

#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <poll.h>
#include <string>
#include <string_view>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

static constexpr std::string_view RAMP = " .:+#@";
static constexpr int MAX_MESSAGE = 16384; // f9 cuts anything longer

static pid_t unleash(std::vector<std::string> args, int output) {
    const pid_t pid = fork();
    if (pid != 0) return pid;
    const int null = open("/dev/null", O_RDWR);
    dup2(null, STDIN_FILENO);
    dup2(output < 0 ? null : output, STDOUT_FILENO);
    std::vector<char*> argv;
    for (std::string& arg : args) argv.push_back(arg.data());
    argv.push_back(nullptr);
    execvp(argv[0], argv.data());
    _exit(127);
}

static bool waitforcave() {
    if (std::fputc('\f', stdout) == EOF || std::fflush(stdout) != 0) return false;
    int unread = 0;
    while (ioctl(STDOUT_FILENO, FIONREAD, &unread) == 0 && unread > 0) {
        pollfd reader{ STDOUT_FILENO, 0, 0 };
        if (poll(&reader, 1, 5) > 0) return false;
    }
    return true;
}

static std::string paintframe(const std::vector<uint8_t>& pixels, size_t width, size_t rows) {
    const size_t spare = rows - pixels.size() / width;
    std::string frame(spare / 2, '\n');
    for (size_t row = 0; row < pixels.size(); row += width) {
        std::string line;
        for (size_t x = 0; x < width; ++x) line += RAMP[pixels[row + x] * RAMP.size() / 256];
        line.erase(line.find_last_not_of(' ') + 1);
        frame += '\n' + line;
    }
    return frame + std::string(spare - spare / 2, '\n') + '\f';
}

int main(int argc, char** argv) {
    const int fps = argc > 2 ? std::atoi(argv[2]) : 12;
    int width = argc > 3 ? std::atoi(argv[3]) : 208;
    const int rows = argc > 4 ? std::atoi(argv[4]) : 85;
    if (argc < 2 || access(argv[1], R_OK) != 0 || fps < 1 || width < 8 || width > 400 || rows < 3 || rows > 400) {
        std::fprintf(stderr, "[!] badapple <video> [fps] [width] [rows]\n");
        return 1;
    }
    std::signal(SIGPIPE, SIG_IGN);

    const std::string video = argv[1];
    while (width * 3 / 8 > rows || width * (width * 3 / 8) + rows > MAX_MESSAGE) --width;
    const int height = width * 3 / 8;
    int pipes[2];
    if (pipe2(pipes, O_CLOEXEC) != 0) return 1;
    const std::string filter = "fps=" + std::to_string(fps) + ",scale=" + std::to_string(width) + ":" + std::to_string(height) + ":flags=area,format=gray";
    const pid_t decoder = unleash({ "ffmpeg", "-loglevel", "error", "-i", video, "-an", "-vf", filter, "-f", "rawvideo", "-" }, pipes[1]);
    close(pipes[1]);
    FILE* raw = fdopen(pipes[0], "rb");

    std::vector<uint8_t> pixels(static_cast<size_t>(width * height));
    pid_t speaker = 0;
    std::chrono::steady_clock::time_point start;
    const std::chrono::nanoseconds step = std::chrono::nanoseconds(std::chrono::seconds(1)) / fps;
    bool heard = true;
    for (int64_t index = 0; heard && std::fread(pixels.data(), 1, pixels.size(), raw) == pixels.size(); ++index) {
        if (!speaker) {
            if (!(heard = waitforcave())) break;
            speaker = unleash({ "ffplay", "-nodisp", "-autoexit", "-loglevel", "quiet", video }, -1);
            start = std::chrono::steady_clock::now();
        }
        const auto due = start + step * index;
        if (std::chrono::steady_clock::now() > due + step) continue;
        std::this_thread::sleep_until(due);
        const std::string frame = paintframe(pixels, static_cast<size_t>(width), static_cast<size_t>(rows));
        heard = std::fwrite(frame.data(), 1, frame.size(), stdout) == frame.size() && std::fflush(stdout) == 0;
    }
    std::fclose(raw);
    if (!heard && speaker) kill(speaker, SIGTERM);
    waitpid(decoder, nullptr, 0);
    if (speaker) waitpid(speaker, nullptr, 0);
    return 0;
}
