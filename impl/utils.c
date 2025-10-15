#include "../include/types/d_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <ncurses.h>
#include <signal.h>

extern volatile sig_atomic_t paused;

void loading(long total_received, size_t total_size) {
    float progress = (float)total_received / (float)total_size;
    int bar_length = 50;
    int filled_length = (int)(bar_length * progress);

    int y = LINES / 2;
    int x = (COLS - bar_length - 10) / 2;

    mvprintw(y - 1, x , "Receiving file...");
    mvprintw(y + 1, x, "[");
    mvprintw(y + 1, x + bar_length + 1, "]");

    for (int i = 0; i < bar_length; ++i) {
        if (i < filled_length)
            mvaddch(y + 1, x + 1 + i, '=');
        else
            mvaddch(y + 1, x + 1 + i, ' ');
    }

    mvprintw(y + 3, x, "Progress: %.2f%%", progress * 100);
    mvprintw(y + 3, x + 27, "Press P/R for pause/resume");

    refresh();
}


char* choose_file() {
    static char filename[1024];
    FILE *fp = popen("dialog --stdout --title 'Choose File' --fselect / 20 60", "r");
    if (!fp) {
        perror("popen");
        return NULL;
    }

    if (fgets(filename, sizeof(filename), fp) == NULL) {
        pclose(fp);
        return NULL;
    }

    pclose(fp);

    size_t len = strlen(filename);
    if (len > 0 && filename[len - 1] == '\n') filename[len - 1] = '\0';

    return filename;
}

ssize_t send_all(int sock, const void *buf, size_t len) {
    size_t total = 0;
    const char *p = buf;

    while (total < len) {
        ssize_t n = send(sock, p + total, len - total, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;           // signal interrupted
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                // wait until socket is writable (simple blocking select with timeout)
                fd_set wfds;
                struct timeval tv;
                FD_ZERO(&wfds);
                FD_SET(sock, &wfds);
                tv.tv_sec = 5; tv.tv_usec = 0; // wait up to 5s for writability
                int rv = select(sock + 1, NULL, &wfds, NULL, &tv);
                if (rv > 0) continue; // try send again
                if (rv == 0) {
                    // timeout waiting for writability
                    errno = EAGAIN;
                    return (ssize_t)total;
                }
                // rv < 0 -> fallthrough to error handling
            }
            perror("send");
            return -1;
        }
        if (n == 0) {
            // unlikely, but break to avoid infinite loop
            break;
        }
        total += (size_t)n;
    }
    return (ssize_t)total;
}

ssize_t recv_all(int tcp_sock, void *buf, size_t len) {
    size_t total = 0;
    char *p = buf;  // pointer arithmetic

    while (total < len) {
        ssize_t n = recv(tcp_sock, p + total, len - total, 0);
        if (n < 0) {
            if (errno == EINTR) continue;           // interrupted by signal
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                // socket non-blocking and no data available
                return (ssize_t)total;
            }
            return -1; // real error
        }
        if (n == 0) {
            // peer closed connection
            break;
        }
        total += (size_t)n;
    }
    return (ssize_t)total;
}

int __wait_for_ack_with_timeout(int tcp_sock, int timeout_seconds) {
    packet pk;
    fd_set rfds;
    struct timeval tv;

    FD_ZERO(&rfds);
    FD_SET(tcp_sock, &rfds);

    tv.tv_sec = timeout_seconds;
    tv.tv_usec = 0;

    int rv = select(tcp_sock + 1, &rfds, NULL, NULL, &tv);
    if (rv == 0) {
        // timeout
        return 1;
    } else if (rv < 0) {
        if (errno == EINTR) return 1; // treat as temporary
        perror("select");
        return -1;
    }

    // socket readable -> read full header
    ssize_t n = recv_all(tcp_sock, &pk.hdr, sizeof(pk.hdr));
    if (n <= 0) {
        // connection closed or error
        return -1;
    }

    return (pk.hdr.type == PK_ACK || pk.hdr.type == OK) ? 0 : 1;
}

in_addr_t __get_my_ip() {
    struct ifaddrs *ifaddr, *ifa;
    in_addr_t my_ip = 0;

    if (getifaddrs(&ifaddr) == -1) {
        perror("getifaddrs");
        return 0;
    }

    for (ifa = ifaddr; ifa != NULL; ifa = ifa->ifa_next) {
        if (ifa->ifa_addr && ifa->ifa_addr->sa_family == AF_INET) {
            struct sockaddr_in *sa = (struct sockaddr_in *)ifa->ifa_addr;
            if (strcmp(ifa->ifa_name, "lo") != 0) { 
                my_ip = sa->sin_addr.s_addr;
                break;
            }
        }
    }

    freeifaddrs(ifaddr);
    return my_ip;
}

void handle_pause(int sig) {
    paused = 1;
    mvprintw(LINES / 2, COLS / 2, "\n[SENDER] Paused\n");
}

void handle_resume(int sig) {
    paused = 0;
    mvprintw(LINES / 2, COLS / 2,"\n[SENDER] Resumed\n");
}

void handle_key_input() {
    nodelay(stdscr, TRUE);
    int ch = getch();
    if (ch == 'p' || ch == 'P') {
        paused = 1;
    } else if (ch == 'r' || ch == 'R') {
        paused = 0;
    }
}

long __get_file_size(const char *filename) {
    FILE *fp = fopen(filename, "rb");
    if (!fp) return -1;

    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fclose(fp);
    return size;
}