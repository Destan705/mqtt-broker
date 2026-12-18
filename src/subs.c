#include <string.h>
#include "subs.h"

struct subscription subs[MAX_SUBS];


int add_subscription(struct client *c, const unsigned char *topic, int topic_length){

    // Step 1: find a free slot

    // too long to fit in a mailbox
    if(topic_length + 1 > MAX_TOPIC){
        return -1;
    }

    for(int i=0; i<MAX_SUBS; i++){
    if(subs[i].in_use == 0){

        subs[i].in_use = 1;
        subs[i].c = c;
        memcpy(subs[i].topic, topic, topic_length);
        subs[i].topic[topic_length] = '\0';
        return 0;   // saved, stop looking

        }
    }


    // Step 2: save the client and the topic in it

    return -1;
}

void remove_subscriptions(struct client *c){
    for(int i=0; i<MAX_SUBS; i++){

        // taken, and belongs to the client that left
        if(subs[i].in_use == 1 && subs[i].c == c){
            subs[i].in_use = 0;   // empty it
        }
    }
}