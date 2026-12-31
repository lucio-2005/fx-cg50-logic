/* Each part has at most one change waiting: a new one replaces it, so pulses
   shorter than the delay of a part disappear, as in Verilog.

   In a step, all the changes come first, then the parts that they reach are
   evaluated once. A flip-flop whose input changes together with its clock
   therefore takes the new value. */
#include "logic.h"

typedef struct {
    int32_t time;           /* when the waiting change happens */
    int16_t place;          /* in the heap, or -1 */
    uint8_t value;
    uint8_t marked;         /* already in the work list */
} state;

struct logic_sim {
    const logic_part *parts;
    state *states;
    logic_change change;
    void *arg;
    int32_t *first;         /* first[net]: where its readers start */
    int16_t *readers;
    int16_t *heap, *work, *changed;
    uint8_t *value, *before, *input;
    uint8_t *known;         /* it has been 0 or 1 before this step */
    int start_at_0;
    int nparts, nnets, nheap, nwork, nchanged, nset;
};

#define ALIGN(n) (((n) + 7) & ~(size_t)7)

static int opposite(int v)
{
    return v == LOGIC_X ? LOGIC_X : !v;
}

/*** Changes waiting to happen: a heap with the earliest part on top ***/

static void place(logic_sim *s, int i, int part)
{
    s->heap[i] = part;
    s->states[part].place = i;
}

static int earlier(logic_sim *s, int a, int b)
{
    return s->states[a].time < s->states[b].time;
}

static void move_up(logic_sim *s, int i)
{
    int part = s->heap[i];
    while(i > 0 && earlier(s, part, s->heap[(i - 1) / 2])) {
        place(s, i, s->heap[(i - 1) / 2]);
        i = (i - 1) / 2;
    }
    place(s, i, part);
}

static void move_down(logic_sim *s, int i)
{
    int part = s->heap[i], child;
    while((child = 2 * i + 1) < s->nheap) {
        if(child + 1 < s->nheap && earlier(s, s->heap[child + 1],
                s->heap[child]))
            child++;
        if(!earlier(s, s->heap[child], part))
            break;
        place(s, i, s->heap[child]);
        i = child;
    }
    place(s, i, part);
}

static void cancel(logic_sim *s, int part)
{
    int i = s->states[part].place;
    int last = s->heap[--s->nheap];
    if(last != part) {
        place(s, i, last);
        move_up(s, i);
        move_down(s, s->states[last].place);
    }
    s->states[part].place = -1;
}

static void schedule(logic_sim *s, int part, int32_t time, int value)
{
    state *st = &s->states[part];
    if(st->place >= 0) {
        if(st->value == value)
            return;
        cancel(s, part);
    }
    if(value == s->value[s->parts[part].out])
        return;
    st->value = value;
    st->time = time + s->parts[part].delay;
    st->place = s->nheap;
    s->heap[s->nheap++] = part;
    move_up(s, st->place);
}

/*** Parts ***/

/* AND of the inputs, or OR if "strong" is 1: a strong input decides alone */
static int and_or(const logic_sim *s, const logic_part *p, int strong)
{
    int unknown = 0;
    for(int i = 0; i < p->inputs; i++) {
        int v = s->value[p->in[i]];
        if(v == strong)
            return strong;
        unknown |= (v == LOGIC_X);
    }
    return unknown ? LOGIC_X : !strong;
}

static int xor(const logic_sim *s, const logic_part *p)
{
    int result = 0;
    for(int i = 0; i < p->inputs; i++) {
        int v = s->value[p->in[i]];
        if(v == LOGIC_X)
            return LOGIC_X;
        result ^= v;
    }
    return result;
}

static int input(const logic_sim *s, const logic_part *p, int i)
{
    return p->in[i] == LOGIC_NONE ? 0 : s->value[p->in[i]];
}

/* The same for a clock, enable, set or reset */
static int control(const logic_sim *s, const logic_part *p, int i)
{
    int v = input(s, p, i);
    return v == LOGIC_X && s->start_at_0 && !s->known[p->in[i]] ? 0 : v;
}

/* What a flip-flop holds after a clock edge */
static int clocked(const logic_sim *s, const logic_part *p, int q)
{
    int a = input(s, p, 0);
    if(p->type == LOGIC_DFF)
        return a;
    if(p->type == LOGIC_TFF)
        return a == 0 ? q : a == 1 ? opposite(q) : LOGIC_X;
    int k = input(s, p, 1);
    if(a == LOGIC_X || k == LOGIC_X)
        return LOGIC_X;
    return a && k ? opposite(q) : a ? 1 : k ? 0 : q;
}

static void evaluate(logic_sim *s, int part, int32_t time)
{
    const logic_part *p = &s->parts[part];
    const state *st = &s->states[part];
    int v, a, b;

    switch(p->type) {
    case LOGIC_AND: v = and_or(s, p, 0); break;
    case LOGIC_NAND: v = opposite(and_or(s, p, 0)); break;
    case LOGIC_OR: v = and_or(s, p, 1); break;
    case LOGIC_NOR: v = opposite(and_or(s, p, 1)); break;
    case LOGIC_XOR: v = xor(s, p); break;
    case LOGIC_XNOR: v = opposite(xor(s, p)); break;
    case LOGIC_NOT: v = opposite(input(s, p, 0)); break;
    case LOGIC_BUF: v = input(s, p, 0); break;
    case LOGIC_MUX:
        a = input(s, p, 0);
        b = input(s, p, 1);
        v = input(s, p, 2);
        v = v == 0 ? a : v == 1 ? b : a == b ? a : LOGIC_X;
        break;
    default: {
        /* What it holds, even if it's still on its way to the output */
        int q = st->place >= 0 ? st->value : s->value[p->out];
        if(p->type == LOGIC_SRLATCH) {
            a = control(s, p, 0);
            b = control(s, p, 1);
            if(a == 0 && b == 0) v = q;
            else if(a == 1 && b == 0) v = 1;
            else if(a == 0 && b == 1) v = 0;
            else if(a == 0) v = q == 0 ? 0 : LOGIC_X;
            else if(b == 0) v = q == 1 ? 1 : LOGIC_X;
            else v = LOGIC_X;
            break;
        }
        int c = p->type == LOGIC_JKFF ? 2 : 1;
        int reset = control(s, p, c + 1), set = control(s, p, c + 2);
        int clock = control(s, p, c), old = s->before[p->in[c]];
        if(s->start_at_0 && !s->known[p->in[c]])
            old = clock; /* not an edge */
        if(reset == 1) v = 0;
        else if(set == 1) v = 1;
        else {
            v = q;
            if(p->type == LOGIC_DLATCH) {
                a = input(s, p, 0);
                if(clock == 1) v = a;
                else if(clock == LOGIC_X && a != q) v = LOGIC_X;
            }
            else if(old == 0 && clock == 1)
                v = clocked(s, p, q);
            /* This may be an edge */
            else if(old != clock && old != 1 && clock != 0 &&
                    clocked(s, p, q) != q)
                v = LOGIC_X;
            if(reset == LOGIC_X && v != 0) v = LOGIC_X;
            if(set == LOGIC_X && v != 1) v = LOGIC_X;
        }
        if(v == q)
            return;
        break;
    }
    }
    schedule(s, part, time, v);
}

/*** Simulation ***/

static void set_net(logic_sim *s, int net, int value, int32_t time)
{
    if(s->value[net] == value)
        return;
    s->value[net] = value;
    s->changed[s->nchanged++] = net;
    if(s->change)
        s->change(s->arg, time, net, value);
    for(int i = s->first[net]; i < s->first[net + 1]; i++) {
        int part = s->readers[i];
        if(!s->states[part].marked) {
            s->states[part].marked = 1;
            s->work[s->nwork++] = part;
        }
    }
}

void logic_set(logic_sim *s, int net, int value)
{
    s->nset += (s->input[net] == 255);
    s->input[net] = value;
}

void logic_start_at_0(logic_sim *s)
{
    s->start_at_0 = 1;
    for(int i = 0; i < s->nparts; i++) {
        const logic_part *p = &s->parts[i];
        if(p->type < LOGIC_DFF)
            continue;
        logic_set(s, p->out, 0);
        if(p->out_n != LOGIC_NONE)
            logic_set(s, p->out_n, 1);
    }
}

int32_t logic_next(const logic_sim *s)
{
    return s->nheap ? s->states[s->heap[0]].time : -1;
}

int logic_value(const logic_sim *s, int net)
{
    return s->value[net];
}

void logic_step(logic_sim *s, int32_t time)
{
    s->nwork = s->nchanged = 0;
    for(int net = 0; s->nset > 0; net++) {
        if(s->input[net] == 255)
            continue;
        set_net(s, net, s->input[net], time);
        s->input[net] = 255;
        s->nset--;
    }
    while(s->nheap && s->states[s->heap[0]].time <= time) {
        int part = s->heap[0], v = s->states[part].value;
        cancel(s, part);
        set_net(s, s->parts[part].out, v, time);
        if(s->parts[part].out_n != LOGIC_NONE)
            set_net(s, s->parts[part].out_n, opposite(v), time);
    }
    for(int i = 0; i < s->nwork; i++) {
        s->states[s->work[i]].marked = 0;
        evaluate(s, s->work[i], time);
    }
    for(int i = 0; i < s->nchanged; i++) {
        int net = s->changed[i];
        s->before[net] = s->value[net];
        s->known[net] |= (s->value[net] != LOGIC_X);
    }
}

/*** Setup ***/

static int valid_part(const logic_part *p, int nnets)
{
    /* Least and most inputs, and how many can't be LOGIC_NONE */
    static const uint8_t limits[LOGIC_TYPES][3] = {
        {2, 6, 6}, {2, 6, 6}, {2, 6, 6}, {2, 6, 6}, {2, 6, 6}, {2, 6, 6},
        {1, 1, 1}, {1, 1, 1}, {3, 3, 3},
        {4, 4, 2}, {4, 4, 2}, {5, 5, 3}, {4, 4, 2}, {2, 2, 2},
    };
    if(p->type >= LOGIC_TYPES || p->delay < 1)
        return 0;
    const uint8_t *limit = limits[p->type];
    if(p->inputs < limit[0] || p->inputs > limit[1])
        return 0;
    for(int i = 0; i < p->inputs; i++)
        if(p->in[i] >= nnets || p->in[i] < (i < limit[2] ? 0 : LOGIC_NONE))
            return 0;
    return p->out >= 0 && p->out < nnets && p->out_n >= LOGIC_NONE &&
        p->out_n < nnets && p->out != p->out_n;
}

size_t logic_size(const logic_part *parts, int nparts, int nnets, int *bad)
{
    size_t readers = 0;
    *bad = -1;
    if(nparts < 0 || nnets < 1 || nparts > 32767 || nnets > 32767)
        return 0;
    for(int i = 0; i < nparts; i++) {
        const logic_part *p = &parts[i];
        *bad = i;
        if(!valid_part(p, nnets))
            return 0;
        for(int j = 0; j < i; j++) {
            const logic_part *o = &parts[j];
            if(p->out == o->out || p->out == o->out_n ||
               (p->out_n != LOGIC_NONE &&
                (p->out_n == o->out || p->out_n == o->out_n)))
                return 0;
        }
        readers += p->inputs;
    }
    *bad = -1;
    return ALIGN(sizeof(logic_sim)) + ALIGN(nparts * sizeof(state)) +
        ALIGN((nnets + 2) * sizeof(int32_t)) +
        ALIGN((readers + 2 * nparts + nnets) * sizeof(int16_t)) + 4 * nnets;
}

logic_sim *logic_init(void *memory, const logic_part *parts, int nparts,
    int nnets, logic_change change, void *arg)
{
    logic_sim *s = memory;
    char *m = (char *)memory + ALIGN(sizeof *s);
    int readers = 0;

    s->parts = parts;
    s->nparts = nparts;
    s->nnets = nnets;
    s->change = change;
    s->arg = arg;
    s->nheap = s->nwork = s->nchanged = s->nset = 0;
    s->start_at_0 = 0;

    s->states = (state *)m;
    m += ALIGN(nparts * sizeof(state));
    s->first = (int32_t *)m;
    m += ALIGN((nnets + 2) * sizeof(int32_t));
    for(int i = 0; i < nnets + 2; i++)
        s->first[i] = 0;
    for(int i = 0; i < nparts; i++) {
        s->states[i] = (state){ .place = -1 };
        for(int j = 0; j < parts[i].inputs; j++)
            if(parts[i].in[j] != LOGIC_NONE)
                s->first[parts[i].in[j] + 2]++;
        readers += parts[i].inputs;
    }
    for(int i = 2; i < nnets + 2; i++)
        s->first[i] += s->first[i - 1];

    s->readers = (int16_t *)m;
    s->heap = s->readers + readers;
    s->work = s->heap + nparts;
    s->changed = s->work + nparts;
    m += ALIGN((readers + 2 * nparts + nnets) * sizeof(int16_t));
    for(int i = 0; i < nparts; i++)
        for(int j = 0; j < parts[i].inputs; j++)
            if(parts[i].in[j] != LOGIC_NONE)
                s->readers[s->first[parts[i].in[j] + 1]++] = i;

    s->value = (uint8_t *)m;
    s->before = s->value + nnets;
    s->input = s->before + nnets;
    s->known = s->input + nnets;
    for(int i = 0; i < nnets; i++) {
        s->value[i] = s->before[i] = LOGIC_X;
        s->input[i] = 255;
        s->known[i] = 0;
    }
    return s;
}
