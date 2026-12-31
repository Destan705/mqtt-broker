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

    int child = nodes[parent].first_child;   // the first node inside

    // Step 1: walk from node to node until there are no more (0 = none)

           while(child != 0){

        // same length and same letters = found it
        if(nodes[child].name_len == name_len &&
           memcmp(nodes[child].name, name, name_len) == 0){
            return child;
        }

        child = nodes[child].next_sibling;   // go to the next node
    
    }

    return 0;   // no node with that name
}


int add_child(int parent, const unsigned char *name, int name_len){

     // Step 1: refuse a name that doesn't fit
    if(name_len > MAX_LEVEL){
        return 0;
    }

    // Step 2: find a free slot (start at 1, because 0 is the root)
    for(int i=1; i<MAX_NODES; i++){
        if(nodes[i].in_use == 0){

            // Step 3: fill in the new node
            nodes[i].in_use = 1;
            memcpy(nodes[i].name, name, name_len);
            nodes[i].name_len = name_len;
            nodes[i].first_child = 0;
            nodes[i].parent = parent;
            nodes[i].waiting = 0;

            // Step 4: put it at the front of the hallway
            nodes[i].next_sibling = nodes[parent].first_child;
            nodes[parent].first_child = i;

            return i;   // the new node's number
        }
    }


    return 0;   // the tree is full
}


int add_path(const unsigned char *topic, int topic_length){

    int node_num = 0;   // we start at the root
    int from = 0;   // where the current level starts in the topic

    while(from <= topic_length){

        // Step 1: where does this level end, and how long is its name?
        int end = level_end(topic, topic_length, from);
        int name_len = end - from;

        // Step 2: find the node, or build it if it's missing
        int child = find_child(node_num, topic + from, name_len);

        if(child == 0){
            child = add_child(node_num, topic + from, name_len);
        }

        // still no node? it couldn't be built
        if(child == 0){
            release_node(node_num);   // take back any empty nodes we built on the way
            return 0;
        }

        // Step 3: go into that node, and move on to the next level
        node_num = child;
        from = end + 1;   // the next level starts after the '/'
    }

    return node_num;
}


int find_path(const unsigned char *topic, int topic_length){

    int node_num = 0;   // we start at the root
    int from = 0;   // where the current level starts in the topic

    while(from <= topic_length){

        int end = level_end(topic, topic_length, from);
        int name_len = end - from;

        int child = find_child(node_num, topic + from, name_len);

        // the node isn't there: nobody is waiting for this topic
        if(child == 0){
            return 0;
        }

        node_num = child;
        from = end + 1;   // the next level starts after the '/'
    }

    return node_num;
}


// Takes a node out of its parent's hallway and frees its slot.
static void unhook(int node_num){
    int *link = &nodes[nodes[node_num].parent].first_child;

    // walk the hallway until we reach the note that points to this node
    while(*link != node_num){
        link = &nodes[*link].next_sibling;
    }

    *link = nodes[node_num].next_sibling;   // skip over this node
    nodes[node_num].in_use = 0;
}


void release_node(int node_num){

    // keep going while this node is empty (and isn't the root)
    while(node_num != 0 && nodes[node_num].waiting == 0 && nodes[node_num].first_child == 0){

        int parent = nodes[node_num].parent;   // remember which node it was in
        unhook(node_num);                      // remove it
        node_num = parent;                     // now check that one
    }
}


// What match_nodes is looking for, so walk() doesn't need 7 inputs.
static const unsigned char *m_topic;   // the message's topic
static int m_len;                      // its length
static int *m_out;                     // where to write matching nodes
static int m_count;                    // how many we've written
static int m_max;                      // how many fit

// A matching node: write it down (if there's space).
static void save(int node_num){
    if(m_count < m_max){
        m_out[m_count] = node_num;
        m_count = m_count + 1;
    }
}

static void walk(int node_num, int from);

// We moved into the node `child`, and the level we matched ended at `end`.
static void step(int child, int end){
    if(end == m_len){
        save(child);              // last level: the people here get the message

        // "okul/#" also wants messages on "okul" itself
        int hash = find_child(child, (const unsigned char *)"#", 1);
        if(hash != 0){
            save(hash);
        }
        
    }else{
        walk(child, end + 1);     // more levels: keep walking from inside this node
    }

}

// Standing in `node_num`, matching the level that starts at `from`.
static void walk(int node_num, int from){
    int end = level_end(m_topic, m_len, from);
    int name_len = end - from;

    // check 1: the node with the exact name
    int child = find_child(node_num, m_topic + from, name_len);
    if(child != 0){
        step(child, end);
    }

    // check 2: the '+' node
    int plus = find_child(node_num, (const unsigned char *)"+", 1);
    if(plus != 0){
        step(plus, end);
    }
        // check 3: the '#' node accepts everything from here down
    int hash = find_child(node_num, (const unsigned char *)"#", 1);
    if(hash != 0){
        save(hash);      // no need to walk further
    }

}


int match_nodes(const unsigned char *topic, int topic_length, int *out, int max){
    m_topic = topic;
    m_len = topic_length;
    m_out = out;
    m_count = 0;
    m_max = max;

    walk(0, 0);   // start at the root, at the first level
    return m_count;
}

int valid_filter(const unsigned char *topic, int topic_length){

        // a topic needs at least one character
    if(topic_length == 0){
        return 0;
    }

    for(int i=0; i<topic_length; i++){
        // the MQTT rules don't allow a zero byte in a topic
        if(topic[i] == '\0'){
            return 0;
        }

        if(topic[i] == '+'){

            // the letter before it must be '/' (or there is none)
            if(i > 0 && topic[i - 1] != '/'){
                return 0;
            }

            // the letter after it must be '/' (or there is none)
            if(i + 1 < topic_length && topic[i + 1] != '/'){
                return 0;
            }
        }
        if(topic[i] == '#'){

        // the character before it must be '/' (or there is none)
        if(i > 0 && topic[i - 1] != '/'){
            return 0;
        }

        // it must be the last character
        if(i != topic_length - 1){
            return 0;
        }
    }
    }

    return 1;   // every '+' is a whole level
}
