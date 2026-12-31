#ifndef CLIENT_H
#define CLIENT_H

#include <time.h>

#define MAX_CLIENTS 1024   // how many clients can be connected at once
#define BUF_SIZE    4096   // biggest packet we accept from one client
#define MAX_ID      128    // longest client ID we accept

// Everything the broker knows about one connected client.
// All clients live in one fixed array, so there is no malloc per client.
struct client {
    int in_use;                  // 1 = this slot holds a client, 0 = free
    int fd;                      // the client's socket
    unsigned char buf[BUF_SIZE]; // bytes received but not handled yet
    int len;                     // how many bytes are in buf
    time_t last_seen;            // when we last heard from this client
    int keepalive;               // seconds it may stay quiet (from CONNECT), 0 = forever
    int last_id;       // the last packet ID we used for this client (0 = none yet)
    int connected;               // 1 = it sent its CONNECT
    unsigned char id[MAX_ID];    // its name, from CONNECT
    int id_length;               // how many characters the name has
    int clean;                   // 1 = forget it when it leaves, 0 = remember it
    int away;                    // 1 = it left, but we still remember it
    int too_slow;                // 1 = a packet didn't fit, so we must disconnect it
};

#endif
