#ifndef TREE_H
#define TREE_H

#define MAX_NODES 4096   // how many rooms the whole tree can have
#define MAX_LEVEL 64     // longest name one level can have, e.g. "sinif1"

// One room in the building: one level of a topic.
// Rooms are kept in one fixed array, nodes[]. They point to each other by their
// position in that array. Position 0 is the root (the front door of the building).
// The root is never anyone's child, so 0 also means "none" in first_child and next_sibling.
struct node {
    int in_use;               // 0 = free slot, 1 = taken
    char name[MAX_LEVEL];     // this level's name, e.g. "sinif1" (no '\0' needed)
    int name_len;             // how many letters the name has
    int first_child;          // the first room inside this one, 0 = none
    int next_sibling;         // the next room next to this one (same parent), 0 = none
    int parent;               // the room this one is inside
    int waiting;              // how many subscribers wait in this room
};

// The whole tree. nodes[0] is the root.
extern struct node nodes[MAX_NODES];

// Finds where one level of a topic ends.
// The level starts at position `from`. Returns the position of the next '/',
// or topic_length if this is the last level.
// Example: topic "okul/sinif1", from 0 → 4 (the '/'), from 5 → 11 (the end).
int level_end(const unsigned char *topic, int topic_length, int from);

// Looks inside room `parent` for a room called `name` (name_len letters).
// Returns its position in nodes[], or 0 if there is no such room.
int find_child(int parent, const unsigned char *name, int name_len);

// Builds a new room called `name` inside room `parent`.
// Returns its position in nodes[], or 0 if the name is too long or the tree is full.
int add_child(int parent, const unsigned char *name, int name_len);

// Walks down a whole topic from the root, building any room that is missing.
// Returns the last room, where the subscriber waits, or 0 if a room could not be built.
int add_path(const unsigned char *topic, int topic_length);

// Walks down a whole topic like add_path, but never builds anything.
// Returns the last room, or 0 if a room on the way does not exist.
int find_path(const unsigned char *topic, int topic_length);

// Removes a room if it is empty (nobody waiting, no rooms inside), then does the
// same for the room it was in, and so on up towards the root.
void release_room(int room);

// Finds every room whose subscribers should get a message on this topic,
// counting '+' rooms as matching any name at their level.
// Writes the room numbers into out (room for max of them) and returns how many.
int match_rooms(const unsigned char *topic, int topic_length, int *out, int max);

#endif
