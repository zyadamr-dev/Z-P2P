#include "../include/net/utils.h"
#include "../include/types/d_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <openssl/sha.h>
#include <signal.h>
#include <ncurses.h>

#define MAX_RETRIES 5
extern volatile sig_atomic_t paused;

int est_tcp_sock(const int port) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) { perror("socket"); return -1; }

    int reuse = 1;
    if (setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
        perror("setsockopt SO_REUSEADDR");
        close(sock);
        return -1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(sock);
        return -1;
    }

    if (listen(sock, 5) < 0) {
        perror("listen");
        close(sock);
        return -1;
    }

    return sock;
}

int accept_receiver(int tcp_sock, int ctrl) {
    int sock = accept(tcp_sock, NULL, NULL);
    if (sock < 0) {
        perror("accept");
        return -1;
    }

    // disable Nagle on accepted socket to make control messages low-latency
    if (ctrl) {
        int one = 1;
        setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    }

    return sock;
}

int connect_receiver(const int port, const char *server_ip) {
    int sock;
    struct sockaddr_in serv_addr;

    int retries = 0;
    while (retries < MAX_RETRIES) {
        sock = socket(AF_INET, SOCK_STREAM, 0);
        if (sock < 0) {
            perror("socket");
            return -1;
        }

        memset(&serv_addr, 0, sizeof(serv_addr));
        serv_addr.sin_family = AF_INET;
        serv_addr.sin_port = htons(port);

        if (inet_pton(AF_INET, server_ip, &serv_addr.sin_addr) <= 0) {
            perror("Invalid address");
            close(sock);
            return -1;
        }

        if (connect(sock, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) == 0) {
            return sock;
        }
        retries++;
        close(sock);
        sleep(0.3);
    }

    perror("connect failed, retrying...");
    return -1;
}

int snd_prtcl_msg(int tcp_conn, packet_type pt) {
    // JUST SENDING HEADER;
    packet pk;
    memset(&pk, 0, sizeof(pk.hdr));

    pk.hdr.seq = htonl(0);
    pk.hdr.len = htons(0);
    memset(pk.hdr.checksum, 0, sizeof(pk.hdr.checksum));
    pk.hdr.type = pt;

    ssize_t n = send_all(tcp_conn, &pk.hdr, sizeof(pk.hdr));
    if (n < 0 || (size_t)n != sizeof(pk.hdr)) {
        perror("[TCP] send_all protocol");
        return -1;
    }

    return 0;
}

int recv_prtcl_msg(int tcp_conn) {
    packet pk;

    ssize_t n = recv_all(tcp_conn, &pk.hdr, sizeof(pk.hdr));
    if (n < 0) {
        perror("[TCP] recv protocol");
        return -1;
    }
    if ((size_t)n != sizeof(pk.hdr)) {
        // printf("[TCP] Incomplete protocol header: %zd/%zu\n", n, sizeof(pk.hdr));
        return -1;
    }

    return 0;
}

int snd_data(int tcp_sock, size_t buf_size, const char* filename) {
    FILE *file = fopen(filename, "rb");
    if (!file) { perror("fopen"); return -1; }

    if (buf_size > sizeof(((packet*)0)->payload))
        buf_size = sizeof(((packet*)0)->payload);

    packet pk;
    uint32_t seq = 1;

    long file_size = __get_file_size(filename);
    long total_sent = 0;

    size_t n;
    while (1) {
        memset(&pk, 0, sizeof(pk));
        n = fread(pk.payload, 1, buf_size, file);
        if (n == 0) break;

        // Pause - Resume
        handle_key_input();
        if (paused) {
            long offset = ftell(file);

            while(paused) {
                nodelay(stdscr, TRUE); // so i can listen to keyboard interrupts
                int ch = getch();
                if (ch == 'r' || ch == 'R') paused = 0;
                usleep(500000);
            }

            fseek(file, offset, SEEK_SET);
        }

        pk.hdr.type = PK_DATA;
        pk.hdr.seq = htonl(seq);
        pk.hdr.len = htons((uint16_t)n);

        unsigned char hash[32];
        SHA256(pk.payload, n, hash);
        memcpy(pk.hdr.checksum, hash, 32);

        size_t total_size = sizeof(pk.hdr) + n;

        // send packet (header + payload) reliably
        ssize_t sent = send_all(tcp_sock, &pk, total_size);
        if (sent < 0 || (size_t)sent != total_size) {
            perror("[TCP] send packet");
            fclose(file);
            return -1;
        }

        total_sent += n;
        loading(total_sent, file_size);

        int retries = 0;
        int ack_ok = 0;
        while (retries < MAX_RETRIES) {
            int w = __wait_for_ack_with_timeout(tcp_sock, 2); 
            if (w == 0) { ack_ok = 1; break; }     
            if (w < 0) { 
                fclose(file);
                return -1;
            }

            retries++;
            ssize_t resent = send_all(tcp_sock, &pk, total_size);
            if (resent < 0 || (size_t)resent != total_size) {
                perror("[TCP] resend packet");
                fclose(file);
                return -1;
            }
        }
        if (!ack_ok) {
            fprintf(stderr, "[SENDER] max retries reached, aborting\n");
            fclose(file);
            return -1;
        }

        seq++;
    }

    // send end packet
    packet end_pkt;
    memset(&end_pkt, 0, sizeof(end_pkt.hdr));
    end_pkt.hdr.type = PK_DATA;
    end_pkt.hdr.seq = htonl(seq);
    end_pkt.hdr.len = htons(0);
    if (send_all(tcp_sock, &end_pkt.hdr, sizeof(end_pkt.hdr)) < 0) {
        perror("[TCP] send end");
        fclose(file);
        return -1;
    }

    mvprintw(LINES / 2 + 5, COLS / 2, "File transferred successfully\n");

    fclose(file);
    return 0;
}

int recv_data(int tcp_sock, FILE *received_file) {
    static uint32_t prev_seq = 0;
    packet pk;

    while (1) {
        size_t received = 0;
        while (received < sizeof(pk.hdr)) {
            ssize_t n = recv_all(tcp_sock, ((char*)&pk.hdr) + received, sizeof(pk.hdr) - received);
            if (n <= 0) {
                mvprintw(LINES / 2 + 5, COLS / 2, "Connection closed during header reception");
                return -1;
            }
            received += (size_t)n;
        }

        uint32_t seq = ntohl(pk.hdr.seq);
        size_t payload_len = ntohs(pk.hdr.len);

        if (payload_len == 0) {
            mvprintw(LINES / 2 + 25, COLS / 2, "Download completed successfully\n");
            snd_prtcl_msg(tcp_sock, PK_ACK);
            break;
        }

        received = 0;
        while (received < payload_len) {
            ssize_t n = recv_all(tcp_sock, pk.payload + received, payload_len - received);
            if (n <= 0) {
                return -1;
            }
            received += (size_t)n;
        }

        if (seq != prev_seq + 1) {
            printf("[TCP] Sequence mismatch: expected %u got %u\n", prev_seq + 1, seq);
            return -1;
        }
        prev_seq = seq;

        unsigned char hash[32];
        SHA256(pk.payload, payload_len, hash);

        if (pk.hdr.type == PK_DATA) {
            if (memcmp(pk.hdr.checksum, hash, 32) == 0) {
                size_t written = fwrite(pk.payload, 1, payload_len, received_file);
                if (written != payload_len) {
                    perror("fwrite");
                    return -1;
                }

                fflush(received_file);

                snd_prtcl_msg(tcp_sock, PK_ACK);
            } else {
                return 1;
            }
        }
    }
    prev_seq = 0;
    return 0;
}