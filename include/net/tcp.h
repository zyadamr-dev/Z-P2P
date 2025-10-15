#ifndef TCP_H
#define TCP_H

#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <stdio.h>
#include "../types/d_types.h"

int est_tcp_sock(const int port);
int accept_receiver(int tcp_sock, int ctrl);
int connect_receiver(const int port, const char *server_ip);

int snd_prtcl_msg(int tcp_conn, packet_type pt);          
int recv_prtcl_msg(int tcp_conn);
int snd_data(int tcp_sock, size_t buf_size, const char* filename);
int recv_data(int tcp_sock, FILE *received_file);

#endif
