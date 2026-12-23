#ifndef MUGEN_ONLINE_INPUT_H
#define MUGEN_ONLINE_INPUT_H
#include "rollback.h"

enum { ONLINE_INPUT_QUEUE = 8 };
typedef struct OnlineInputQueue {
    RbInput samples[ONLINE_INPUT_QUEUE];
    RbInput last;
    unsigned head, count;
} OnlineInputQueue;

/* Pacing can leave several display samples waiting for a simulation frame.
 * Keep transitions in order, with the directions that went with each press. */
static inline RbInput OnlineInput_Sample(OnlineInputQueue *queue, RbInput held, int ready)
{
    if (held != queue->last && (!ready || queue->count)) {
        if (queue->count == ONLINE_INPUT_QUEUE) {
            queue->head = (queue->head + 1) % ONLINE_INPUT_QUEUE;
            --queue->count;
        }
        queue->samples[(queue->head + queue->count) % ONLINE_INPUT_QUEUE] = held;
        ++queue->count;
    }
    queue->last = held;
    if (!ready || !queue->count) return held;
    RbInput oldest = queue->samples[queue->head];
    queue->head = (queue->head + 1) % ONLINE_INPUT_QUEUE;
    --queue->count;
    return oldest;
}
#endif
