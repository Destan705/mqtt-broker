#ifndef TREE_H
#define TREE_H

// Finds where one level of a topic ends.
// The level starts at position `from`. Returns the position of the next '/',
// or topic_length if this is the last level.
// Example: topic "okul/sinif1", from 0 → 4 (the '/'), from 5 → 11 (the end).
int level_end(const unsigned char *topic, int topic_length, int from);

#endif
