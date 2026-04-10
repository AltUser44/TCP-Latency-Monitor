#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define SERVER_PORT 8080
#define BACKLOG 8
#define BUFFER_SIZE 4096

static volatile sig_atomic_t g_keep_running = 1;

static void handle_signal(int signo) {
    (void)signo;
    g_keep_running = 0;
}

static int send_all(int sockfd, const char *buf, size_t len) {
    size_t sent = 0;
    // keep sending until the full chunk is echoed back
    while (sent < len) {
        ssize_t n = send(sockfd, buf + sent, len - sent, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            return -1;
        }
        sent += (size_t)n;
    }
    return 0;
}

int main(void) {
    int listen_fd = -1;
    struct sockaddr_in server_addr;

    signal(SIGINT, handle_signal);
    signal(SIGTERM, handle_signal);

    listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    int optval = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval)) < 0) {
        perror("setsockopt(SO_REUSEADDR)");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(SERVER_PORT);
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(listen_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    if (listen(listen_fd, BACKLOG) < 0) {
        perror("listen");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    printf("TCP echo server listening on port %d\n", SERVER_PORT);

    // single-threaded: one client at a time, stable and simple
    while (g_keep_running) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_fd = accept(listen_fd, (struct sockaddr *)&client_addr, &client_len);
        if (client_fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("accept");
            break;
        }

        char client_ip[INET_ADDRSTRLEN] = {0};
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, sizeof(client_ip));
        printf("Client connected: %s:%d\n", client_ip, ntohs(client_addr.sin_port));

        char buffer[BUFFER_SIZE];
        while (g_keep_running) {
            ssize_t received = recv(client_fd, buffer, sizeof(buffer), 0);
            if (received < 0) {
                if (errno == EINTR) {
                    continue;
                }
                perror("recv");
                break;
            }
            if (received == 0) {
                break;
            }

            // echo the exact bytes we got, even on partial sends
            if (send_all(client_fd, buffer, (size_t)received) != 0) {
                perror("send");
                break;
            }
        }

        close(client_fd);
        printf("Client disconnected\n");
    }

    close(listen_fd);
    printf("Server shutting down\n");
    return EXIT_SUCCESS;
}
