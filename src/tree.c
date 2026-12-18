#include "tree.h"


int level_end(const unsigned char *topic, int topic_length, int from){

    int i = from;   // start at the first letter of this level

    // walk forward until the end of the level
        while(i < topic_length && topic[i] != '/'){
        i = i + 1;
    }

    return i;
}
