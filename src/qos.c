#include <string.h>
#include "qos.h"

struct pending pendings[MAX_PENDING];

static long last_number = 0;   // the number we gave the last saved message

time_t seconds_now(void){
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);     // read the clock into t
    return t.tv_sec;                        // only the whole seconds
}

int add_pending(struct client *c, int packet_id, const unsigned char *pkt, int pkt_len){

    // too long to fit in the list
    if(pkt_len > BUF_SIZE){
        return -1;
    }

    // how many messages this client may have in the list
    int limit = MAX_ONLINE;
    if(c->away == 1){
        limit = MAX_AWAY;
    }

    // how many it has now
    int count = 0;
    for(int i=0; i<MAX_PENDING; i++){
        if(pendings[i].in_use == 1 && pendings[i].c == c){
            count = count + 1;
        }
    }

    if(count >= limit){
        return -1;
    }

    // Step 1: find a free slot
    for(int i=0; i<MAX_PENDING; i++){
        if(pendings[i].in_use == 0){

            // Step 2: write down who, which message, and the packet itself
            pendings[i].in_use = 1;
            pendings[i].c = c;
            pendings[i].packet_id = packet_id;
            memcpy(pendings[i].pkt, pkt, pkt_len);
            pendings[i].pkt_len = pkt_len;
            pendings[i].sent_at = seconds_now();
            if(c->away == 1){
                pendings[i].sent_at = 0;     // not sent yet, it waits for the client
            }
            last_number = last_number + 1;
            pendings[i].number = last_number;
            return 0;     // saved
        }
    }


    return -1;   // the list is full
}

int next_packet_id(struct client *c){
    // Step 1: go to the next number
    c->last_id = c->last_id + 1;

    // Step 2: too big for 2 bytes? start again (0 isn't allowed)
    if(c->last_id > 65535){
        c->last_id = 1;
    }

    return c->last_id;
}

void remove_pending(struct client *c, int packet_id){
    // look at every slot, and free the one with this client and this packet ID
    for(int i=0; i<MAX_PENDING; i++){
        if(pendings[i].in_use == 1 && pendings[i].c == c && pendings[i].packet_id == packet_id){
            pendings[i].in_use = 0;     // the slot is free again
            return;
        }
    }
}

void remove_pendings(struct client *c){
    // look at every slot, and free all the ones that belong to this client
    for(int i=0; i<MAX_PENDING; i++){
        if(pendings[i].in_use == 1 && pendings[i].c == c){
            pendings[i].in_use = 0;     // no return: there may be more
        }
    }
}

void move_pendings(struct client *from, struct client *to){
    for(int i=0; i<MAX_PENDING; i++){
        if(pendings[i].in_use == 1 && pendings[i].c == from){
            pendings[i].c = to;     // same slot, new owner
        }
    }
}
