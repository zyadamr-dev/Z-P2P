#ifndef UDP_H
#define UDP_H

#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <stdio.h>
#include "../types/d_types.h"

int opn_snd_udp_sock();
int opn_recv_udp_sock(int port);
int udp_discovery(int udp_sock, int port, char *msg);
int udp_listen(int udp_sock, struct sockaddr_in *sender_addr, char *msg_buf, size_t buf_size);
int udp_reply(int udp_sock, struct sockaddr_in *receiver_addr, const char *reply);

#endif
