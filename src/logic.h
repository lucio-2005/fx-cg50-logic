/* Event-driven simulator of gates, flip-flops and latches. */
#ifndef LOGIC_H
#define LOGIC_H
#include <stddef.h>
#include <stdint.h>

/* Value of a net */
enum { LOGIC_0, LOGIC_1, LOGIC_X };

/* Types of parts, with their inputs in order. The inputs in brackets can be
   LOGIC_NONE. */
enum {
    LOGIC_AND, LOGIC_NAND, LOGIC_OR, LOGIC_NOR, LOGIC_XOR, LOGIC_XNOR,
    LOGIC_NOT, LOGIC_BUF,
    LOGIC_MUX,      /* a, b, select: b if select is 1 */
    LOGIC_DFF,      /* d, clock, [reset], [set] */
    LOGIC_TFF,      /* t, clock, [reset], [set] */
    LOGIC_JKFF,     /* j, k, clock, [reset], [set] */
    LOGIC_DLATCH,   /* d, enable, [reset], [set] */
    LOGIC_SRLATCH,  /* set, reset */
    LOGIC_TYPES
};
#define LOGIC_NONE (-1)
#define LOGIC_MAX_INPUTS 6

typedef struct {
    uint8_t type, inputs;
    int16_t in[LOGIC_MAX_INPUTS];
    int16_t out, out_n;     /* out_n is the opposite of out, or LOGIC_NONE */
    int32_t delay;          /* at least 1 */
} logic_part;

typedef struct logic_sim logic_sim;

/* Called after a net changes */
typedef void (*logic_change)(void *arg, int32_t time, int net, int value);

/* Bytes that a circuit needs, or 0 if it isn't valid: a net or type that
   doesn't exist, a wrong number of inputs, a delay under 1, or two outputs on
   the same net. *bad is then the number of the part. */
size_t logic_size(const logic_part *parts, int nparts, int nnets, int *bad);

/* Prepares a simulation in memory of that size, aligned for pointers. Every
   net starts unknown. The parts have to stay in memory. */
logic_sim *logic_init(void *memory, const logic_part *parts, int nparts,
    int nnets, logic_change change, void *arg);

/* Call it before the first step, if flip-flops and latches should start at 0
   and not as unknown. Their clock, enable, set and reset then count as 0 until
   they're known for the first time. */
void logic_start_at_0(logic_sim *s);

/* Sets a net that no part drives. It takes effect at the next logic_step(). */
void logic_set(logic_sim *s, int net, int value);

/* Time of the next change, or -1 if there is none */
int32_t logic_next(const logic_sim *s);

/* Moves to a time that isn't after logic_next(), and applies the changes that
   are due and those of logic_set(). */
void logic_step(logic_sim *s, int32_t time);

int logic_value(const logic_sim *s, int net);
#endif
