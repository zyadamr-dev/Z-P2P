#ifndef D_TYPES_H
#define D_TYPES_H

#include <stdint.h>
#include <stddef.h>

typedef enum {
    PK_INIT,
    PK_OK,
    PK_DATA,
    PK_ACK
} packet_type;

typedef struct __attribute__((packed)){
    uint16_t len;      
    uint32_t seq;
    packet_type type;
    char data_type[4];
    char checksum[32];
} header; // size --> 48 byte

typedef struct __attribute__((packed)){
    header hdr;
    char payload[1024]; // buffer size
} packet;

#endif
