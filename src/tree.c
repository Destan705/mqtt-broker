#include <string.h>
#include "tree.h"

struct node nodes[MAX_NODES];


int level_end(const unsigned char *topic, int topic_length, int from){

    int i = from;   // start at the first letter of this level

    // walk forward until the end of the level
        while(i < topic_length && topic[i] != '/'){
        i = i + 1;
    }

    return i;
}


int find_child(int parent, const unsigned char *name, int name_len){

    int child = nodes[parent].first_child;   // the first room inside

    // Step 1: walk from room to room until there are no more (0 = none)

           while(child != 0){

        // same length and same letters = found it
        if(nodes[child].name_len == name_len &&
           memcmp(nodes[child].name, name, name_len) == 0){
            return child;
        }

        child = nodes[child].next_sibling;   // go to the next door
    
    }

    return 0;   // no room with that name
}
