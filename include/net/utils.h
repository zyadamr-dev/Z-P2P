#ifndef UTILS_H
#define UTILS_H

#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <stdio.h>
#include "../types/d_types.h"

char* choose_file();
in_addr_t __get_my_ip();
int __wait_for_ack(int tcp_conn);                     
long __get_file_size(const char *filename);

void handle_pause(int sig);
void handle_resume(int sig);

ssize_t send_all(int sock, const void *buf, size_t len);
ssize_t recv_all(int tcp_sock, void *buf, size_t len);
int __wait_for_ack_with_timeout(int tcp_sock, int timeout_seconds);
void loading(long received, size_t total_size);
void handle_key_input();

#endif