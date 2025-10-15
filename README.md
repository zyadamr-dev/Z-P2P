# Z-P2P Documentation

## Table of Contents
- [Introduction](#introduction)
- [Features](#features)
- [Workflow](#workflow)
  - [1. UDP Discovery](#1-udp-discovery)
  - [2. Establish TCP Connection](#2-establish-tcp-connection)
- [Code Overview](#code-overview)
  - [UI & Menu](#ui--menu)
  - [Sender Functions](#sender-functions)
  - [Receiver Functions](#receiver-functions)
  - [UDP Utilities](#udp-utilities)
  - [TCP Utilities](#tcp-utilities)
  - [File & Networking Helpers](#file--networking-helpers)
- [Custom Protocol](#custom-protocol)
- [Reliability Features](#reliability-features)
- [What I Learned](#what-i-learned)
- [Todos](#todos)

---

## Introduction
Z-P2P is a C program designed to safely share files between devices on the same LAN. It supports sending files up to **4 TiB**. The project is built from low-level concepts rather than relying on high-level frameworks, using:

- UDP discovery
- TCP streaming of binary data
- Socket programming
- Custom protocol for reliable data transfer

Though small in scale, this project is a challenging exercise in C, operating systems, networking, and sockets, especially in handling unexpected errors.  

It also uses **ncurses** for a lightweight Terminal User Interface (TUI), making it easier and more user-friendly for sending and receiving files.

---

## Features
- Reliable LAN file transfer over TCP
- Fast device discovery via UDP broadcast
- Pause/Resume file transfers (keyboard or signals)
- File integrity validation via SHA-256 checksum
- Progress bar using ncurses TUI
- Supports files up to 4 TiB

---

## Workflow

Reliable file sharing requires a dependable transport protocol like TCP. To establish a TCP connection, the sender must first discover the receiver's IP address via UDP.

### 1. UDP Discovery
- Broadcasts a discovery message to all devices on the LAN.
- Receivers in listening mode reply with their IP address.
- The sender listens for the reply to obtain the receiver’s IP.

![Broadcast to all LAN devices](images/Broadcast.png)

![Receiver apply by its ip to sender](images/Reply%20Broad.png)

### 2. Establish TCP Connection
- Once the receiver’s IP is known, the sender establishes a TCP connection.

![TCP connection](images/Est_TCP.png)

- Files are sent safely using a **custom protocol** on top of TCP.

![Using data and control channels to manage flow](images/Send_data.png)

- Transfer can be monitored and controlled via pause/resume features.

![Packet's structure send over TCP](images/Packet.png)

---

## Code Overview

### Running Code

#### Compile manually:
```bash
    gcc main.c impl/*.c -Iinclude -Itypes -o z_p2p -lncurses -lssl -lcrypto
```

### UI & Menu
- **`init_ui()`**  
  Initializes ncurses TUI: disables echo, enables keypad, hides cursor, clears the screen.

- **`draw_menu()`**  
  Displays Sender/Receiver menu.  
  Navigation: Left/Right keys + Enter.  
  Returns: `0` for Sender, `1` for Receiver.

- **`refresh_and_sleep(int sec)`**  
  Refreshes screen and sleeps for `sec` seconds.

### Sender Functions
- **`run_sender()`**  
  Broadcasts a `DISCOVER` message via UDP, waits for receiver reply, opens TCP sockets, and sends chosen file using `snd_data()`.

- **`choose_file()`**  
  Opens a dialog for selecting a file. Returns file path.

- **`snd_data(int tcp_sock, size_t buf_size, const char* filename)`**  
  Sends file in packets over TCP.  
  - Waits for ACKs
  - Handles pause/resume via keyboard
  - Displays progress bar

### Receiver Functions
- **`run_receiver()`**  
  Listens for UDP broadcasts, prompts user for passkey, replies to sender, connects via TCP, and receives file using `recv_data()`.

- **`recv_data(int tcp_sock, FILE *received_file)`**  
  Receives TCP packets, validates sequence/checksum, writes to file, and sends ACKs. Detects end-of-file.

### UDP Utilities
- **`opn_snd_udp_sock()`** – Opens a UDP broadcast socket.  
- **`opn_recv_udp_sock(int port)`** – Opens a UDP receive socket with `SO_REUSEADDR` (and optionally `SO_REUSEPORT`).  
- **`udp_discovery(int udp_sock, int port, char *msg)`** – Broadcasts a message + random passkey.  
- **`udp_listen(int udp_sock, struct sockaddr_in *sender_addr, char *msg_buf, size_t buf_size)`** – Waits for UDP message, returns sender IP.  
- **`udp_reply(int udp_sock, struct sockaddr_in *receiver_addr, const char *reply)`** – Sends UDP reply to a receiver.

### TCP Utilities
- **`est_tcp_sock(const int port)`** – Creates TCP listening socket.  
- **`accept_receiver(int tcp_sock, int ctrl)`** – Accepts TCP connection; can disable Nagle for control channel.  
- **`connect_receiver(const int port, const char *server_ip)`** – Connects to TCP server with up to 5 retries.  
- **`snd_prtcl_msg(int tcp_conn, packet_type pt)`** – Sends protocol header for control messages (e.g., `PK_INIT`, `OK`).  
- **`recv_prtcl_msg(int tcp_conn)`** – Receives protocol header.

### File & Networking Helpers
- **`__get_file_size(const char *filename)`** – Returns file size.  
- **`__get_my_ip()`** – Returns local IP (ignores `lo`).  
- **`handle_pause(int sig)` / `handle_resume(int sig)`** – Signal handlers.  
- **`handle_key_input()`** – Checks for pause/resume keys.  
- **`send_all(int sock, const void *buf, size_t len)`** – Reliable send.  
- **`recv_all(int tcp_sock, void *buf, size_t len)`** – Reliable receive.  
- **`__wait_for_ack_with_timeout(int tcp_sock, int timeout_seconds)`** – Waits for ACK with timeout.  
- **`loading(long total_received, size_t total_size)`** – Displays ncurses progress bar.

---

## Custom Protocol
Inspired by HTTP over TCP, each packet contains:

- **Header** – Initial state to track packets  
- **ACK mechanism** – Confirms delivery  
- **Checksum** – Ensures integrity  

This guarantees smooth, reliable transmission over TCP.

---

## Reliability Features
- Sequence numbers prevent packet reordering issues  
- SHA-256 checksum ensures data integrity  
- ACK & retry mechanism for guaranteed delivery  
- Pause/Resume via signals (`SIGUSR1`, `SIGUSR2`) or keys (`P/R`)

---

## What I Learned
- Using `255.255.255.255` broadcasts to all LAN devices (including own machine)  
- Packet header datatype matters:  
  - `uint16_t seq` → max 67.1 MiB  
  - `uint32_t seq` → max 4 TiB  
- Watching kernel buffer `sk_buff` & packet sizes  
- Choosing correct network interface (Wi-Fi, Ethernet)  
- Timeout & retry techniques for low latency  
- Understanding TCP congestion (`cwnd`) and flow control (`rwnd`)  
- Handling partial reads/writes due to buffer limits or noise  
- Nagle’s algorithm affects small ACK packets  
- Binding sockets to specific IP only when necessary

---

## Todos


This section outlines planned enhancements and improvements for Z-P2P:

| Task                 | Description                                         | Priority |
|----------------------|-----------------------------------------------------|---------|
| Chunk size tuning     | Optimize the size of file chunks for performance and reliability | High    |
| GUI integration       | Integrate a full graphical interface to improve user experience | High    |
| Choose download path  | Allow users to select custom download directories | High    |
| IPv6 support          | Add support for IPv6 networks                      | Medium  |
| Multi-file support    | Enable sending and receiving multiple files at once | Medium  |
| Logging / Auditing    | Implement logging and auditing features           | Low     |
