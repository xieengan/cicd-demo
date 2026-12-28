#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <iostream>
#include <string>

namespace {

constexpr int kPort = 8080;
volatile sig_atomic_t g_running = 1;

void handle_signal(int) {
    g_running = 0;
}

}  // namespace

int main() {
    // 收到 SIGTERM / SIGINT 时优雅退出（docker stop 发送的是 SIGTERM）
    struct sigaction sa {};
    sa.sa_handler = handle_signal;
    if (::sigemptyset(&sa.sa_mask) != 0) {
        std::perror("sigemptyset");
        return 1;
    }
    sa.sa_flags = 0;  // 不设置 SA_RESTART，让阻塞的 accept 可以被信号打断
    if (::sigaction(SIGTERM, &sa, nullptr) != 0 ||
        ::sigaction(SIGINT, &sa, nullptr) != 0) {
        std::perror("sigaction");
        return 1;
    }
    ::signal(SIGPIPE, SIG_IGN);

    const int server_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        std::perror("socket");
        return 1;
    }

    int reuse = 1;
    if (::setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
        std::perror("setsockopt");
        ::close(server_fd);
        return 1;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(kPort);

    if (::bind(server_fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
        std::perror("bind");
        ::close(server_fd);
        return 1;
    }

    if (::listen(server_fd, 16) < 0) {
        std::perror("listen");
        ::close(server_fd);
        return 1;
    }

    std::cout << "Listening on http://0.0.0.0:" << kPort << std::endl;

    while (g_running) {
        sockaddr_in client{};
        socklen_t client_len = sizeof(client);
        const int client_fd = ::accept(server_fd, reinterpret_cast<sockaddr*>(&client), &client_len);
        if (client_fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            std::perror("accept");
            break;
        }

        char buffer[2048];
        const ssize_t received = ::recv(client_fd, buffer, sizeof(buffer), 0);
        if (received > 0) {
            // 这里只处理最简单的 HTTP 请求，足以验证容器运行和端口映射
            const std::string body = "<h1>Hello Docker from C++!</h1>\n";
            const std::string response =
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: text/html; charset=utf-8\r\n"
                "Content-Length: " + std::to_string(body.size()) + "\r\n"
                "Connection: close\r\n"
                "\r\n" + body;
            ::send(client_fd, response.data(), response.size(), 0);
        }

        ::close(client_fd);
    }

    ::close(server_fd);
    return 0;
}
