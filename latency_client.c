#include <arpa/inet.h>
#include <errno.h>
#include <math.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define SERVER_PORT 8080
#define SERVER_IP "127.0.0.1"
#define DEFAULT_PROBES 1000
#define PAYLOAD_SIZE 64

static int send_all(int sockfd, const char *buf, size_t len) {
    size_t sent = 0;
    // guarantee full payload delivery for each probe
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

static int recv_all(int sockfd, char *buf, size_t len) {
    size_t total = 0;
    // read until we get the full echoed payload
    while (total < len) {
        ssize_t n = recv(sockfd, buf + total, len - total, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            return -1;
        }
        total += (size_t)n;
    }
    return 0;
}

static double diff_ms(const struct timespec *start, const struct timespec *end) {
    double sec = (double)(end->tv_sec - start->tv_sec);
    double nsec = (double)(end->tv_nsec - start->tv_nsec);
    return sec * 1000.0 + nsec / 1000000.0;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    if (da < db) return -1;
    if (da > db) return 1;
    return 0;
}

static double percentile(const double *sorted, int count, double p) {
    if (count <= 0) {
        return 0.0;
    }
    if (p <= 0.0) {
        return sorted[0];
    }
    if (p >= 100.0) {
        return sorted[count - 1];
    }

    double rank = (p / 100.0) * (double)(count - 1);
    int low = (int)floor(rank);
    int high = (int)ceil(rank);
    double frac = rank - (double)low;
    return sorted[low] + (sorted[high] - sorted[low]) * frac;
}

int main(int argc, char **argv) {
    int probes = DEFAULT_PROBES;
    if (argc > 1) {
        probes = atoi(argv[1]);
        if (probes <= 0) {
            fprintf(stderr, "Invalid probe count: %s\n", argv[1]);
            return EXIT_FAILURE;
        }
    }

    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(SERVER_PORT);
    if (inet_pton(AF_INET, SERVER_IP, &server_addr.sin_addr) <= 0) {
        perror("inet_pton");
        close(sockfd);
        return EXIT_FAILURE;
    }

    if (connect(sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("connect");
        close(sockfd);
        return EXIT_FAILURE;
    }

    double *rtts_ms = (double *)malloc((size_t)probes * sizeof(double));
    double *sorted_ms = (double *)malloc((size_t)probes * sizeof(double));
    if (rtts_ms == NULL || sorted_ms == NULL) {
        fprintf(stderr, "Failed to allocate memory for RTT samples\n");
        free(rtts_ms);
        free(sorted_ms);
        close(sockfd);
        return EXIT_FAILURE;
    }

    char send_buf[PAYLOAD_SIZE];
    char recv_buf[PAYLOAD_SIZE];

    for (int i = 0; i < probes; i++) {
        struct timespec start_ts;
        struct timespec end_ts;
        if (clock_gettime(CLOCK_MONOTONIC, &start_ts) != 0) {
            perror("clock_gettime");
            free(rtts_ms);
            free(sorted_ms);
            close(sockfd);
            return EXIT_FAILURE;
        }

        memset(send_buf, 0, sizeof(send_buf));
        // embed sequence + timestamp marker in the payload
        int n = snprintf(send_buf, sizeof(send_buf), "seq=%d sec=%ld nsec=%ld",
                         i + 1, (long)start_ts.tv_sec, start_ts.tv_nsec);
        if (n < 0) {
            fprintf(stderr, "snprintf failed\n");
            free(rtts_ms);
            free(sorted_ms);
            close(sockfd);
            return EXIT_FAILURE;
        }

        if (send_all(sockfd, send_buf, sizeof(send_buf)) != 0) {
            perror("send");
            free(rtts_ms);
            free(sorted_ms);
            close(sockfd);
            return EXIT_FAILURE;
        }

        if (recv_all(sockfd, recv_buf, sizeof(recv_buf)) != 0) {
            perror("recv");
            free(rtts_ms);
            free(sorted_ms);
            close(sockfd);
            return EXIT_FAILURE;
        }

        if (clock_gettime(CLOCK_MONOTONIC, &end_ts) != 0) {
            perror("clock_gettime");
            free(rtts_ms);
            free(sorted_ms);
            close(sockfd);
            return EXIT_FAILURE;
        }

        double rtt = diff_ms(&start_ts, &end_ts);
        rtts_ms[i] = rtt;
        printf("RTT: %.3f ms\n", rtt);
    }

    double min = rtts_ms[0];
    double max = rtts_ms[0];
    double sum = 0.0;
    for (int i = 0; i < probes; i++) {
        if (rtts_ms[i] < min) min = rtts_ms[i];
        if (rtts_ms[i] > max) max = rtts_ms[i];
        sum += rtts_ms[i];
        sorted_ms[i] = rtts_ms[i];
    }

    qsort(sorted_ms, (size_t)probes, sizeof(double), cmp_double);

    // percentile interpolation on sorted samples
    double avg = sum / (double)probes;
    double p50 = percentile(sorted_ms, probes, 50.0);
    double p90 = percentile(sorted_ms, probes, 90.0);
    double p99 = percentile(sorted_ms, probes, 99.0);

    printf("\nAverage: %.3f ms\n", avg);
    printf("Min: %.3f ms\n", min);
    printf("Max: %.3f ms\n", max);
    printf("p50: %.3f ms\n", p50);
    printf("p90: %.3f ms\n", p90);
    printf("p99: %.3f ms\n", p99);

    free(rtts_ms);
    free(sorted_ms);
    close(sockfd);
    return EXIT_SUCCESS;
}
