#ifndef QOS_H
#define QOS_H

#include <time.h>
#include "client.h"

#define MAX_PENDING 1024   // how many unconfirmed messages the broker can remember
#define MAX_AWAY 100       // how many messages we keep for one client while it is away
#define MAX_ONLINE 500     // how many unconfirmed messages one online client may have
#define RESEND_AFTER 5   // seconds to wait for a PUBACK before sending again

// One line of the list: "this client hasn't confirmed this message yet".
struct pending {
    int in_use;                    // 0 = free slot, 1 = taken
    struct client *c;              // who we're waiting for
    int packet_id;                 // which message
    unsigned char pkt[BUF_SIZE];   // the whole packet, in case we must send it again
    int pkt_len;                   // how long it is
    time_t sent_at;                // when we last sent it, 0 = never (the client was away)
    long number;                   // 1, 2, 3...: which message was saved first
};

// Seconds on a clock that nobody can change. Only good for "how long ago?", not for the time of day.
time_t seconds_now(void);

// The whole list. Free slots have in_use = 0.
extern struct pending pendings[MAX_PENDING];

// Remembers a QoS 1 message until client c confirms it.
// Returns 0 if it was saved, -1 if the list is full, the packet is too long,
// or the client already has too many messages waiting (MAX_AWAY or MAX_ONLINE).
int add_pending(struct client *c, int packet_id, const unsigned char *pkt, int pkt_len);

// Gives the next packet ID for this client: 1, 2, 3 ... 65535, then 1 again.
int next_packet_id(struct client *c);

// Takes one message off the list: this client confirmed it with a PUBACK.
void remove_pending(struct client *c, int packet_id);

// Takes all of a client's messages off the list, when it leaves.
void remove_pendings(struct client *c);

// Gives all of one client's messages to another. Used when a client comes back in a new slot.
void move_pendings(struct client *from, struct client *to);

#endif
