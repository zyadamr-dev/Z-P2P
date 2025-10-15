#include "../include/net/utils.h"
#include "../include/types/d_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ncurses.h>
#include <unistd.h>
#include <errno.h>
#include <arpa/inet.h>
#include <sys/socket.h>

int opn_snd_udp_sock() {
    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) { perror("socket"); return -1; }

    int broadcast = 1;
    if (setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast)) < 0) {
        perror("setsockopt SO_BROADCAST");
        close(sock);
        return -1;
    }

    return sock;
}

int opn_recv_udp_sock(int port) {
    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) { perror("socket"); return -1; }

    int reuse = 1;
    if (setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
        perror("setsockopt SO_REUSEADDR");
        close(sock);
        return -1;
    }

    #ifdef SO_REUSEPORT
    int reuseport = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEPORT, &reuseport, sizeof(reuseport));
    #endif

    struct sockaddr_in local_addr;
    memset(&local_addr, 0, sizeof(local_addr));
    local_addr.sin_family = AF_INET;
    local_addr.sin_port = htons(port);
    local_addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(sock, (struct sockaddr*)&local_addr, sizeof(local_addr)) < 0) {
        perror("bind");
        close(sock);
        return -1;
    }

    return sock;
}

int udp_discovery(int udp_sock, int port, char *msg) {
    srand(time(NULL));

    char passkey[7];
    for(int i = 0; i < 6; ++i) passkey[i] = '0' + (rand() % 10);
    passkey[6] = '\0';

    char full_msg[64];
    snprintf(full_msg, sizeof(full_msg), "%s|%s", msg, passkey);
    mvprintw(LINES / 2 - 3, COLS / 2 - 7, "Generated passkey: %s", passkey);

    struct sockaddr_in bcast_addr;
    memset(&bcast_addr, 0, sizeof(bcast_addr));
    bcast_addr.sin_family = AF_INET;
    bcast_addr.sin_port = htons(port);
    bcast_addr.sin_addr.s_addr = htonl(INADDR_BROADCAST);

    ssize_t n = sendto(udp_sock, full_msg, strlen(full_msg), 0,
                      (struct sockaddr*)&bcast_addr, sizeof(bcast_addr));
    if (n < 0) {
        perror("sendto");
        return -1;
    }

    return 0;
}


int udp_listen(int udp_sock, struct sockaddr_in *sender_addr, char *msg_buf, size_t buf_size) {
    socklen_t addr_len = sizeof(*sender_addr);

    ssize_t n = recvfrom(udp_sock, msg_buf, buf_size - 1, 0,
                         (struct sockaddr*)sender_addr, &addr_len);
    if (n < 0) {
        perror("recvfrom");
        return -1;
    }

    msg_buf[n] = '\0';

    in_addr_t my_ip = __get_my_ip();

    if (sender_addr->sin_addr.s_addr == my_ip && ntohs(sender_addr->sin_port) == 7777) {
        // printf("Ignored my own broadcast\n");
        return -1;
    }

    return 0;
}

int udp_reply(int udp_sock, struct sockaddr_in *receiver_addr, const char *reply) {
    socklen_t addr_len = sizeof(*receiver_addr);

    ssize_t n = sendto(udp_sock, reply, strlen(reply), 0,
                       (struct sockaddr*)receiver_addr, addr_len);
    if (n < 0) {
        perror("sendto");
        return -1;
    }

    return 0;
}

