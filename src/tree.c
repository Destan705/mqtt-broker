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


int add_child(int parent, const unsigned char *name, int name_len){

     // Step 1: refuse a name that doesn't fit
    if(name_len > MAX_LEVEL){
        return 0;
    }

    // Step 2: find a free slot (start at 1, because 0 is the root)
    for(int i=1; i<MAX_NODES; i++){
        if(nodes[i].in_use == 0){

            // Step 3: fill in the new room
            nodes[i].in_use = 1;
            memcpy(nodes[i].name, name, name_len);
            nodes[i].name_len = name_len;
            nodes[i].first_child = 0;
            nodes[i].parent = parent;
            nodes[i].waiting = 0;

            // Step 4: put it at the front of the hallway
            nodes[i].next_sibling = nodes[parent].first_child;
            nodes[parent].first_child = i;

            return i;   // the new room's number
        }
    }


    return 0;   // the tree is full
}


int add_path(const unsigned char *topic, int topic_length){

    int room = 0;   // we start at the front door (the root)
    int from = 0;   // where the current level starts in the topic

    while(from <= topic_length){

        // Step 1: where does this level end, and how long is its name?
        int end = level_end(topic, topic_length, from);
        int name_len = end - from;

        // Step 2: find the room, or build it if it's missing
        int child = find_child(room, topic + from, name_len);

        if(child == 0){
            child = add_child(room, topic + from, name_len);
        }

        if(child == 0){
            return 0;
        }

        // still no room? it couldn't be built
        if(child == 0){
            return 0;
        }

        // Step 3: go into that room, and move on to the next level
        room = child;
        from = end + 1;   // the next level starts after the '/'
    }

    return room;
}


int find_path(const unsigned char *topic, int topic_length){

    int room = 0;   // we start at the front door (the root)
    int from = 0;   // where the current level starts in the topic

    while(from <= topic_length){

        int end = level_end(topic, topic_length, from);
        int name_len = end - from;

        int child = find_child(room, topic + from, name_len);

        // the room isn't there: nobody is waiting for this topic
        if(child == 0){
            return 0;
        }

        room = child;
        from = end + 1;   // the next level starts after the '/'
    }

    return room;
}


// Takes a room out of its parent's hallway and frees its slot.
static void unhook(int room){
    int *link = &nodes[nodes[room].parent].first_child;

    // walk the hallway until we reach the note that points to this room
    while(*link != room){
        link = &nodes[*link].next_sibling;
    }

    *link = nodes[room].next_sibling;   // skip over this room
    nodes[room].in_use = 0;
}


void release_room(int room){

    // keep going while this room is empty (and isn't the root)
    while(room != 0 && nodes[room].waiting == 0 && nodes[room].first_child == 0){

        int parent = nodes[room].parent;   // remember which room it was in
        unhook(room);                      // remove it
        room = parent;                     // now check that one
    }
}


// What match_rooms is looking for, so walk() doesn't need 7 inputs.
static const unsigned char *m_topic;   // the message's topic
static int m_len;                      // its length
static int *m_out;                     // where to write matching rooms
static int m_count;                    // how many we've written
static int m_max;                      // how many fit

// A matching room: write it down (if there's space).
static void save(int room){
    if(m_count < m_max){
        m_out[m_count] = room;
        m_count = m_count + 1;
    }
}

static void walk(int room, int from);

// We went through a door into `child`, and the level we matched ended at `end`.
static void step(int child, int end){

    // Step 2: was that the last level? then save it, else keep walking

        if(end == m_len){
        save(child);              // last level: the people here get the message
    }else{
        walk(child, end + 1);     // more levels: keep walking from inside this room
    }

}

// Standing in `room`, matching the level that starts at `from`.
static void walk(int room, int from){
    int end = level_end(m_topic, m_len, from);
    int name_len = end - from;

    // Step 1: door 1, the exact name
        // Step 1: door 1, the exact name
    int child = find_child(room, m_topic + from, name_len);
    if(child != 0){
        step(child, end);
    }

    // Step 1: door 2, the '+' room
    int plus = find_child(room, (const unsigned char *)"+", 1);
    if(plus != 0){
        step(plus, end);
    }


    // Step 1: door 2, the '+' room

}


int match_rooms(const unsigned char *topic, int topic_length, int *out, int max){
    m_topic = topic;
    m_len = topic_length;
    m_out = out;
    m_count = 0;
    m_max = max;

    walk(0, 0);   // start at the front door, at the first level
    return m_count;
}
