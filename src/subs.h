#ifndef SUBS_H
#define SUBS_H

#include "client.h"

#define MAX_SUBS 4096   // how many subscriptions the broker can remember
#define MAX_TOPIC 256   // longest topic we accept, including the '\0' at the end

// One line of the list: "this client wants this topic".
struct subscription {
    int in_use;             // 0 = free slot, 1 = taken
    struct client *c;       // who wants it
    char topic[MAX_TOPIC];  // what they want
    int node_num;           // the node in the topic tree where they wait
    int qos;                // 0 = just send it, 1 = they must confirm it with a PUBACK
};

// The whole list. Free slots have in_use = 0.
extern struct subscription subs[MAX_SUBS];

// Remembers that client c wants this topic. topic is topic_length letters, with no '\0'.
// Returns 0 if it was saved, -1 if it wasn't (topic too long or list full).
int add_subscription(struct client *c, const unsigned char *topic, int topic_length, int qos);

// Forgets every topic client c wanted. Call it when the client leaves.
void remove_subscriptions(struct client *c);

// Forgets one topic of client c (UNSUBSCRIBE). The client's other topics stay.
void remove_subscription(struct client *c, const unsigned char *topic, int topic_length);

// Gives all of one client's topics to another. Used when a client comes back in a new slot.
void move_subscriptions(struct client *from, struct client *to);

#endif
