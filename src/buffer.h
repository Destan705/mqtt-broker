#ifndef BUFFER_H
#define BUFFER_H

#include "client.h"

// Finds every COMPLETE packet at the front of c->buf, gives each one to
// handle_packet, then slides the leftover bytes to the front.
// Returns 0 to keep the client, -1 to drop it.
int process_buffer(struct client *c);

// Handles ONE complete packet. Returns 0 to keep the client, -1 to drop it.
// The real one is in main.c. The tests use a fake one that only counts packets.
int handle_packet(struct client *c, const unsigned char *pkt, int pkt_len);

#endif
