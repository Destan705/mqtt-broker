#ifndef TREE_H
#define TREE_H

#define MAX_NODES 4096   // how many nodes the whole tree can have
#define MAX_LEVEL 64     // longest name one level can have, e.g. "sinif1"

// One node in the tree: one level of a topic.
// Nodes are kept in one fixed array, nodes[]. They point to each other by their
// position in that array. Position 0 is the root (the top of the tree).
// The root is never anyone's child, so 0 also means "none" in first_child and next_sibling.
struct node {
    int in_use;               // 0 = free slot, 1 = taken
    char name[MAX_LEVEL];     // this level's name, e.g. "sinif1" (no '\0' needed)
    int name_len;             // how many letters the name has
    int first_child;          // the first node inside this one, 0 = none
    int next_sibling;         // the next node next to this one (same parent), 0 = none
    int parent;               // the node this one is inside
    int waiting;              // how many subscribers wait in this node
};

// The whole tree. nodes[0] is the root.
extern struct node nodes[MAX_NODES];

// Finds where one level of a topic ends.
// The level starts at position `from`. Returns the position of the next '/',
// or topic_length if this is the last level.
// Example: topic "okul/sinif1", from 0 → 4 (the '/'), from 5 → 11 (the end).
int level_end(const unsigned char *topic, int topic_length, int from);

// Looks inside node `parent` for a node called `name` (name_len letters).
// Returns its position in nodes[], or 0 if there is no such node.
int find_child(int parent, const unsigned char *name, int name_len);

// Builds a new node called `name` inside node `parent`.
// Returns its position in nodes[], or 0 if the name is too long or the tree is full.
int add_child(int parent, const unsigned char *name, int name_len);

// Walks down a whole topic from the root, building any node that is missing.
// Returns the last node, where the subscriber waits, or 0 if a node could not be built.
int add_path(const unsigned char *topic, int topic_length);

// Walks down a whole topic like add_path, but never builds anything.
// Returns the last node, or 0 if a node on the way does not exist.
int find_path(const unsigned char *topic, int topic_length);

// Removes a node if it is empty (nobody waiting, no nodes inside), then does the
// same for the node it was in, and so on up towards the root.
void release_node(int node_num);

// Finds every node whose subscribers should get a message on this topic,
// counting '+' nodes as matching any name at their level.
// Writes the node numbers into out (room for max of them) and returns how many.
int match_nodes(const unsigned char *topic, int topic_length, int *out, int max);

// Checks a subscription filter: every '+' must be a whole level on its own.
// "okul/+/sicaklik" and "+" are fine, "okul/sin+f" and "a+/b" are not.
// Returns 1 if it's fine, 0 if not.
int valid_filter(const unsigned char *topic, int topic_length);

#endif
