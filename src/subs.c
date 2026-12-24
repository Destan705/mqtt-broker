#include <string.h>
#include "subs.h"
#include "tree.h"

struct subscription subs[MAX_SUBS];


int add_subscription(struct client *c, const unsigned char *topic, int topic_length, int qos){

    // Step 1: find a free slot

    // too long to fit in a mailbox
    if(topic_length + 1 > MAX_TOPIC){
        return -1;
    }

    // walk to the topic's node, building any that are missing
    int node_num = add_path(topic, topic_length);

    if(node_num == 0){
        return -1;   // the node couldn't be built
    }

        // does this client already have a mailbox for this topic?
    for(int i=0; i<MAX_SUBS; i++){
        if(subs[i].in_use == 1 && subs[i].c == c && subs[i].node_num == node_num){
            subs[i].qos = qos;     // the newest QoS counts
            return 0;     // already saved
        }
    }

    for(int i=0; i<MAX_SUBS; i++){
    if(subs[i].in_use == 0){

        subs[i].in_use = 1;
        subs[i].c = c;
        memcpy(subs[i].topic, topic, topic_length);
        subs[i].topic[topic_length] = '\0';
        subs[i].node_num = node_num;
        subs[i].qos = qos;     // do they have to sign?
        nodes[node_num].waiting = nodes[node_num].waiting + 1;   // one more person here
        return 0;   // saved, stop looking

        }
    }


    // Step 2: save the client and the topic in it

    release_node(node_num);   // no free mailbox: take back the nodes we built
    return -1;
}

void remove_subscriptions(struct client *c){
    for(int i=0; i<MAX_SUBS; i++){

        // taken, and belongs to the client that left
        if(subs[i].in_use == 1 && subs[i].c == c){
            subs[i].in_use = 0;   // empty it
                        nodes[subs[i].node_num].waiting = nodes[subs[i].node_num].waiting - 1;   // one less
            release_node(subs[i].node_num);   // remove the node if it's empty now
        }
    }
}


void remove_subscription(struct client *c, const unsigned char *topic, int topic_length){

    // Step 1: find the node where this topic's subscribers wait
    int node_num = find_path(topic, topic_length);

    if(node_num == 0){
        return;      // nobody waits for this topic, so nothing to remove
    }

    // Step 2: empty this client's mailbox for that node
    for(int i=0; i<MAX_SUBS; i++){
        if(subs[i].in_use == 1 && subs[i].c == c && subs[i].node_num == node_num){
            subs[i].in_use = 0;                                      // empty it
            nodes[node_num].waiting = nodes[node_num].waiting - 1;   // one less waiting
            release_node(node_num);                                  // remove the node if it's empty now
        }
    }
}

void move_subscriptions(struct client *from, struct client *to){
    for(int i=0; i<MAX_SUBS; i++){
        if(subs[i].in_use == 1 && subs[i].c == from){
            subs[i].c = to;     // same slot, new owner
        }
    }
}
