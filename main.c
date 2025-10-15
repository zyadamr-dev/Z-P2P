#include <stdio.h>
#include <stdlib.h>
#include <ncurses.h>
#include <unistd.h>
#include <string.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <signal.h>
#include "./include/net/tcp.h"
#include "./include/net/udp.h"
#include "./include/net/utils.h"

#define BROAD_UDP 7777
#define REPLY_UDP 7778
#define CTRL_TCP 8888
#define DATA_TCP 8889
#define PACKET_SIZE_KiB 1024

// -- globs --
int tcp_ctrl_sock = -1;
int tcp_ctrl_conn = -1;
int tcp_data_sock = -1;
int tcp_data_conn = -1;
int snd_udp_sock = -1;
int rcv_udp_sock = -1;
struct sockaddr_in addr;
char buffer[1024];
volatile sig_atomic_t paused = 0;

void init_ui() {
    initscr();
    noecho();
    nodelay(stdscr, TRUE);
    curs_set(FALSE);
    keypad(stdscr, TRUE);
    clear();
}

int draw_menu() {
    int xcntr = LINES / 2;
    int ycntr = COLS / 2;

    char *choices[] = { "Sender", "Receiver" };
    int highlighted = 0;
    int choice = -1;

    while (choice == -1) {
        for (int i = 0; i < 2; ++i) {
            if (i == highlighted) attron(A_REVERSE);
            mvprintw(xcntr + 4, ycntr + (i == 0 ? -15 : 13), "%s", choices[i]);
            if (i == highlighted) attroff(A_REVERSE);
        }
        refresh();

        int c = getch();
        switch (c) {
            case KEY_LEFT: highlighted = 0; break;
            case KEY_RIGHT: highlighted = 1; break;
            case 10: choice = highlighted; break; // Enter key
        }
    }

    clear();
    return choice;
}


void refresh_and_sleep(int sec) {
    refresh();
    sleep(sec);
}

void run_sender() {
    char msg[64];
    strcpy(msg, "DISCOVER");
    if (udp_discovery(snd_udp_sock, BROAD_UDP, msg) == 0) {
        mvprintw(LINES / 2 - 5, COLS / 2, "Searching...");
        refresh_and_sleep(1);

        rcv_udp_sock = opn_recv_udp_sock(REPLY_UDP);
        if (rcv_udp_sock < 0) { mvprintw(LINES / 2 - 3,COLS / 2 - 12,"Failed to open reply UDP socket"); return; }

        if (udp_listen(rcv_udp_sock, &addr, buffer, sizeof(buffer)) == 0) {
            mvprintw(LINES / 2, COLS / 2 - 10, "Received reply from %s", inet_ntoa(addr.sin_addr));
            refresh_and_sleep(1);
        } else {
            mvprintw(LINES / 2 - 1, COLS / 2, "No reply received");
            refresh_and_sleep(1);
            return;
        }

        tcp_ctrl_sock = est_tcp_sock(CTRL_TCP);
        tcp_data_sock = est_tcp_sock(DATA_TCP);
        if (tcp_ctrl_sock < 0 || tcp_data_sock < 0) {
            mvprintw(LINES / 2 + 3, COLS / 2 - 10,"Failed to open TCP listen sockets");
            return;
        }
        mvprintw(LINES / 2 + 3, COLS / 2 - 12,"Waiting for incoming TCP connections...");
        refresh_and_sleep(2);

        // accept connections (blocking)
        tcp_ctrl_conn = accept_receiver(tcp_ctrl_sock, 1);
        tcp_data_conn = accept_receiver(tcp_data_sock, 0);
        if (tcp_ctrl_conn >= 0 && tcp_data_conn >= 0) {
            if (snd_prtcl_msg(tcp_ctrl_conn, PK_INIT) == 0 && recv_prtcl_msg(tcp_ctrl_conn) == 0) {
                endwin();
                char *filename = choose_file();
                init_ui();
                refresh_and_sleep(2);
                snd_data(tcp_data_conn, PACKET_SIZE_KiB, filename);
            }
        } else {
            mvprintw(LINES / 2 - 5, COLS / 2, "Failed to accept connection");
            refresh_and_sleep(1);
        }

        if (tcp_ctrl_sock >= 0) close(tcp_ctrl_sock);
        if (tcp_data_sock >= 0) close(tcp_data_sock);
        if (rcv_udp_sock >= 0) close(rcv_udp_sock);
        if (snd_udp_sock >= 0) close(snd_udp_sock);
        if (tcp_ctrl_conn >= 0) close(tcp_ctrl_conn);
        if (tcp_data_conn >= 0) close(tcp_data_conn);
    }
}

void run_receiver() {
    rcv_udp_sock = opn_recv_udp_sock(BROAD_UDP);
    mvprintw(LINES / 2 - 5, COLS / 2, "Waiting...");
    refresh_and_sleep(1);
    if (rcv_udp_sock < 0) { mvprintw(LINES / 2 - 5, COLS / 2 - 8,"Failed to open recv UDP socket"); return; }
    if (udp_listen(rcv_udp_sock, &addr, buffer, sizeof(buffer)) == 0) {
        mvprintw(LINES / 2 - 3, COLS / 2 - 8, "Found a peer: %s", inet_ntoa(addr.sin_addr));
        refresh();
        char received_passkey[7] = {0};
        char *sep = strchr(buffer, '|');
        if (sep != NULL) {
            strncpy(received_passkey, sep + 1, 6);
            received_passkey[6] = '\0';
        } else {
            mvprintw(LINES / 2 + 4, COLS / 2, "No separator found in message");
            refresh_and_sleep(2);
            return;
        }
        char enteredkey[7] = {0};
        flushinp();
        mvprintw(LINES / 2 + 2, COLS / 2 - 2, "Enter passkey:\n");
        echo();
        nodelay(stdscr, FALSE);
        getnstr(enteredkey, sizeof(enteredkey) - 1);
        noecho();
        nodelay(stdscr, TRUE);
        if (strncmp(enteredkey, received_passkey, 6) != 0) {
            clear();
            mvprintw(LINES / 2 - 5, COLS / 2, "Wrong passkey!");
            refresh_and_sleep(2);
            return;
        }

        if (snd_udp_sock < 0) {
            snd_udp_sock = opn_snd_udp_sock();
            if (snd_udp_sock < 0) { mvprintw(LINES/2 + 3,COLS / 2,"Failed to open send UDP socket"); return; }
        }

        addr.sin_port = htons(REPLY_UDP);
        if (udp_reply(snd_udp_sock, &addr, "REPLY") == 0) {
            clear();
            mvprintw(LINES / 2 + 2, COLS / 2 - 8,"Reply sent successfully");
            refresh_and_sleep(1);
            char ip[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &(addr.sin_addr), ip, INET_ADDRSTRLEN);
            
            tcp_ctrl_conn = connect_receiver(CTRL_TCP, ip);
            tcp_data_conn = connect_receiver(DATA_TCP, ip);
            if (tcp_ctrl_conn >= 0 && tcp_data_conn >= 0) {

                FILE *received_file = fopen("from_z_p2p.bin", "wb");
                if (!received_file) {
                    perror("fopen");
                    close(tcp_ctrl_conn);
                    close(tcp_data_conn);
                } else {
                    if (recv_prtcl_msg(tcp_ctrl_conn) == 0 && snd_prtcl_msg(tcp_ctrl_conn, OK) == 0) {
                        recv_data(tcp_data_conn, received_file);
                        refresh();
                    }
                    fclose(received_file);
                }
                if (tcp_ctrl_conn >= 0) close(tcp_ctrl_conn);
                if (tcp_data_conn >= 0) close(tcp_data_conn);
            } else {
                mvprintw(LINES / 2 + 8, 2, "[TCP] Failed to connect to sender");
            }
        } else {
            mvprintw(LINES/2+6,2,"Failed to send UDP reply");
        }
    } else {
        mvprintw(LINES / 2 + 2, 2, "No discovery received");
    }
    if (rcv_udp_sock >= 0) close(rcv_udp_sock);
    if (snd_udp_sock >= 0) close(snd_udp_sock);
}

int main(void) {

    // to clean sockets and terminal
    system("./init.sh");

    signal(SIGUSR1, handle_pause);
    signal(SIGUSR2, handle_resume);

    snd_udp_sock = opn_snd_udp_sock();
    if (snd_udp_sock < 0) { fprintf(stderr, "Failed to open broadcast UDP socket\n"); return 1; }

    init_ui();
    mvprintw(LINES/2 - 5, COLS/2 - 7, "Welcome to Z-P2P!");
    refresh_and_sleep(1);
    mvprintw(LINES/2 - 3, COLS/2 - 25, "Share your files safely with this 'from-scratch' app");
    refresh_and_sleep(1);
    mvprintw(LINES/2 - 1, COLS/2 - 6, "Choose your role:");
    refresh_and_sleep(1);

    int choice = draw_menu();

    if (choice == 0) run_sender();
    else run_receiver();

    system("clear");
    endwin();
    
    return 0;
}