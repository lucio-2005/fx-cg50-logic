/* The Python interface of the logic module. The engine is in src. */

/* This has to come before any gint header */
#include "ports/sh/native_api.h"
#include "src/logic.h"

#define MAX_TIME 1000000000
#define CHUNK 500       /* changes stored in each block of memory */
#define EVERY 200       /* steps between checks of AC/ON */

static pe_native_api_t const *api;
static mp_obj_full_type_t circuit_type, result_type;

#ifndef LOGIC_PC
/* The compiler can use these */
void *memcpy(void *d, const void *s, size_t n)
{
    return mp_fun_table.memmove_(d, s, n);
}
void *memset(void *d, int c, size_t n)
{
    return mp_fun_table.memset_(d, c, n);
}
#endif

typedef struct {
    int32_t time;
    int16_t net;
    int16_t value;
} change_t;

/* Changes in order of time. The first block keeps the others in memory. */
typedef struct chunk {
    struct chunk *next;
    int count;
    change_t changes[CHUNK];
} chunk_t;

typedef struct {
    mp_obj_base_t base;
    logic_part *parts;
    void *memory;
    logic_sim *sim;
    mp_obj_t names;         /* list: number of a net -> name */
    mp_obj_t numbers;       /* dict: the opposite */
    uint8_t *driven;        /* nets that are outputs */
    uint8_t *recorded;      /* or NULL for all */
    int nparts, nnets, unknown_start;
    int32_t time;
    int pending;            /* set() was called after the last step */
    chunk_t *first, *last;
    int stored, limit, full;
} circuit_t;

typedef struct {
    mp_obj_base_t base;
    chunk_t *first;
    mp_obj_t names, numbers;
    uint8_t *recorded;
    int nnets, count, full;
    int32_t end;
} result_t;

/*** Errors and arguments ***/

/* Memory filled with zeros, or NULL. Old contents could look like addresses to
   the garbage collector, which would then keep what's there. */
static void *try_memory(size_t size)
{
    void *p = m_malloc(size ? size : 1);
    if(p)
        mp_fun_table.memset_(p, 0, size);
    return p;
}

/* m_malloc() returns NULL in native modules instead of raising this */
static void *get_memory(size_t size)
{
    void *p = try_memory(size);
    if(!p)
        mp_raise_msg((mp_obj_type_t *)mp_load_global(MP_QSTR_MemoryError),
            NULL);
    return p;
}

typedef struct {
    char s[120];
    int n;
} text_t;

static void add(text_t *t, char const *s)
{
    while(*s && t->n < (int)sizeof t->s)
        t->s[t->n++] = *s++;
}

static void add_number(text_t *t, unsigned n)
{
    char digits[12];
    int i = sizeof digits - 1;
    digits[i] = 0;
    do digits[--i] = '0' + n % 10; while(n /= 10);
    add(t, digits + i);
}

static void raise_text(text_t *t)
{
    mp_raise_type_arg(&mp_type_ValueError, mp_obj_new_str(t->s, t->n));
}

/* "part 3 (nand): message name". Parts are counted from 0, as in the list. */
static void bad_part(int number, char const *type, char const *message,
    char const *name)
{
    text_t t;
    t.n = 0;
    add(&t, "part ");
    add_number(&t, number);
    if(type) {
        add(&t, " (");
        add(&t, type);
        add(&t, ")");
    }
    add(&t, ": ");
    add(&t, message);
    add(&t, name);
    raise_text(&t);
}

static int is_number(mp_obj_t obj)
{
    return mp_obj_is_small_int(obj) || obj == mp_const_true ||
        obj == mp_const_false;
}

static int32_t get_time(mp_obj_t obj)
{
    mp_int_t t = is_number(obj) ? (mp_int_t)mp_obj_get_int(obj) : -1;
    if(t < 0 || t > MAX_TIME)
        mp_raise_ValueError(
            MP_ERROR_TEXT("times must be integers from 0 to 1000000000"));
    return t;
}

static int get_value(mp_obj_t obj)
{
    if(obj == mp_const_none)
        return LOGIC_X;
    mp_int_t v = is_number(obj) ? (mp_int_t)mp_obj_get_int(obj) : -1;
    if(v != 0 && v != 1)
        mp_raise_ValueError(MP_ERROR_TEXT("values must be 0, 1 or None"));
    return v;
}

static mp_obj_t new_value(int v)
{
    return v == LOGIC_X ? mp_const_none : MP_OBJ_NEW_SMALL_INT(v);
}

static int is_list(mp_obj_t obj)
{
    mp_obj_type_t const *type = mp_obj_get_type(obj);
    return type == &mp_type_list || type == &mp_type_tuple;
}

static mp_map_t *get_dict(mp_obj_t obj, mp_obj_t a_dict)
{
    if(mp_obj_get_type(obj) != mp_obj_get_type(a_dict))
        mp_raise_TypeError(MP_ERROR_TEXT("inputs must be a dict"));
    return &((mp_obj_dict_t *)MP_OBJ_TO_PTR(obj))->map;
}

/* Number of a net. Raises KeyError if it doesn't exist. */
static int get_net(mp_obj_t numbers, mp_obj_t name)
{
    return mp_obj_get_int(mp_obj_subscr(numbers, name, MP_OBJ_SENTINEL));
}

static int get_input(circuit_t *c, mp_obj_t name)
{
    int net = get_net(c->numbers, name);
    if(c->driven[net]) {
        text_t t;
        t.n = 0;
        add(&t, "not an input: ");
        add(&t, mp_obj_str_get_str(name));
        raise_text(&t);
    }
    return net;
}

/*** Making a circuit ***/

typedef struct {
    char name[8];
    /* Inputs that are needed, and all of them */
    uint8_t least, most;
} type_t;

/* In the order of logic.h */
static type_t const types[LOGIC_TYPES] = {
    { "and", 2, 6 }, { "nand", 2, 6 }, { "or", 2, 6 }, { "nor", 2, 6 },
    { "xor", 2, 6 }, { "xnor", 2, 6 }, { "not", 1, 1 }, { "buf", 1, 1 },
    { "mux", 3, 3 }, { "dff", 2, 4 }, { "tff", 2, 4 }, { "jkff", 3, 5 },
    { "dlatch", 2, 4 }, { "srlatch", 2, 2 },
};

static int same(char const *a, char const *b)
{
    while(*a && *a == *b)
        a++, b++;
    return *a == *b;
}

/* Number of a net, which is added if it's new */
static int add_net(circuit_t *c, mp_obj_t name, int part, char const *type)
{
    if(mp_obj_get_type(name) != &mp_type_str)
        bad_part(part, type, "names must be strings", "");
    if(mp_obj_is_true(mp_binary_op(MP_BINARY_OP_IN, name, c->numbers)))
        return get_net(c->numbers, name);
    if(c->nnets == 32767)
        mp_raise_ValueError(MP_ERROR_TEXT("too many nets"));
    mp_obj_dict_store(c->numbers, name, MP_OBJ_NEW_SMALL_INT(c->nnets));
    mp_obj_list_append(c->names, name);
    return c->nnets++;
}

/* Part "number" from (type, delay, inputs, outputs) */
static void read_part(circuit_t *c, int number, mp_obj_t obj)
{
    logic_part *p = &c->parts[number];
    size_t n = 0, nin, nout;
    mp_obj_t *fields, *in, *out;
    int type = 0;

    if(is_list(obj))
        mp_obj_get_array(obj, &n, &fields);
    if(n != 4 || mp_obj_get_type(fields[0]) != &mp_type_str ||
       !is_list(fields[2]) || !is_list(fields[3]))
        bad_part(number, NULL, "must be (type, delay, inputs, outputs)", "");
    char const *name = mp_obj_str_get_str(fields[0]);
    while(type < LOGIC_TYPES && !same(types[type].name, name))
        type++;
    if(type == LOGIC_TYPES)
        bad_part(number, NULL, "unknown type ", name);
    p->type = type;

    mp_int_t delay = is_number(fields[1]) ?
        (mp_int_t)mp_obj_get_int(fields[1]) : 0;
    if(delay < 1 || delay > MAX_TIME)
        bad_part(number, name, "the delay must be an integer from 1", "");
    p->delay = delay;

    mp_obj_get_array(fields[2], &nin, &in);
    if(nin < types[type].least || nin > types[type].most)
        bad_part(number, name, "wrong number of inputs", "");
    /* The ones left out are the last ones, reset and set */
    p->inputs = type < LOGIC_MUX ? nin : types[type].most;
    for(int i = 0; i < p->inputs; i++) {
        p->in[i] = LOGIC_NONE;
        if(i >= (int)nin)
            continue;
        if(in[i] != mp_const_none)
            p->in[i] = add_net(c, in[i], number, name);
        else if(i < types[type].least)
            bad_part(number, name, "this input can't be None", "");
    }

    mp_obj_get_array(fields[3], &nout, &out);
    if(nout < 1 || nout > (type >= LOGIC_DFF ? 2 : 1))
        bad_part(number, name, "wrong number of outputs", "");
    p->out = add_net(c, out[0], number, name);
    p->out_n = LOGIC_NONE;
    if(nout == 2 && out[1] != mp_const_none)
        p->out_n = add_net(c, out[1], number, name);
}

/* Called by the engine: stores a change */
static void store(void *arg, int32_t time, int net, int value)
{
    circuit_t *c = arg;
    if(!c->last || c->full || (c->recorded && !c->recorded[net]))
        return;
    if(c->last->count == CHUNK) {
        chunk_t *next = c->stored < c->limit ? try_memory(sizeof *next) :
            NULL;
        if(!next) {
            c->full = 1;
            return;
        }
        c->last->next = next;
        c->last = next;
    }
    c->last->changes[c->last->count++] = (change_t){ time, net, value };
    c->stored++;
}

/* Forgets the stored changes */
static void clear_changes(circuit_t *c, int limit)
{
    if(!c->first)
        c->first = get_memory(sizeof *c->first);
    while(c->first->next) {
        chunk_t *chunk = c->first->next;
        c->first->next = chunk->next;
        m_free(chunk);
    }
    c->first->count = 0;
    c->last = c->first;
    c->stored = c->full = 0;
    c->limit = limit;
}

static void reset(circuit_t *c)
{
    c->sim = logic_init(c->memory, c->parts, c->nparts, c->nnets, store, c);
    if(!c->unknown_start)
        logic_start_at_0(c->sim);
    c->time = 0;
    c->pending = 1;
}

/* Circuit(parts, start=0) */
static mp_obj_t new_circuit(size_t n_args, mp_obj_t const *args,
    mp_map_t *kw_args)
{
    mp_arg_t const allowed[2] = {
        { MP_QSTR_parts, MP_ARG_REQUIRED | MP_ARG_OBJ, { 0 } },
        { MP_QSTR_start, MP_ARG_OBJ, { .u_obj = MP_OBJ_NEW_SMALL_INT(0) } },
    };
    mp_arg_val_t values[2];
    mp_obj_t *items;
    size_t n;
    int bad;

    mp_arg_parse_all(n_args, args, kw_args, 2, allowed, values);
    if(!is_list(values[0].u_obj))
        mp_raise_TypeError(MP_ERROR_TEXT("parts must be a list"));
    mp_obj_get_array(values[0].u_obj, &n, &items);
    if(n < 1 || n > 32767)
        mp_raise_ValueError(MP_ERROR_TEXT("no parts, or too many"));

    circuit_t *c = get_memory(sizeof *c);
    c->base.type = (mp_obj_type_t *)&circuit_type;
    int start = get_value(values[1].u_obj);
    if(start == 1)
        mp_raise_ValueError(MP_ERROR_TEXT("start must be 0 or None"));
    c->unknown_start = (start == LOGIC_X);
    c->names = mp_obj_new_list(0, NULL);
    c->numbers = mp_obj_new_dict(0);
    c->parts = get_memory(n * sizeof *c->parts);
    c->nparts = n;
    for(int i = 0; i < c->nparts; i++)
        read_part(c, i, items[i]);

    c->driven = get_memory(c->nnets);
    for(int i = 0; i < c->nparts; i++) {
        int const outs[2] = { c->parts[i].out, c->parts[i].out_n };
        for(int j = 0; j < 2; j++) {
            if(outs[j] == LOGIC_NONE)
                continue;
            if(c->driven[outs[j]]++)
                bad_part(i, types[c->parts[i].type].name,
                    "there's already an output on ",
                    mp_obj_str_get_str(mp_obj_subscr(c->names,
                        MP_OBJ_NEW_SMALL_INT(outs[j]), MP_OBJ_SENTINEL)));
        }
    }
    size_t size = logic_size(c->parts, c->nparts, c->nnets, &bad);
    if(!size)
        bad_part(bad, NULL, "not valid", "");
    c->memory = get_memory(size);
    reset(c);
    return MP_OBJ_FROM_PTR(c);
}
static MP_DEFINE_CONST_FUN_OBJ_KW(new_circuit_obj, 1, new_circuit);

/*** One step at a time ***/

/* circuit.set(name, value): it takes effect at the next advance() */
static mp_obj_t circuit_set(mp_obj_t self, mp_obj_t name, mp_obj_t value)
{
    circuit_t *c = MP_OBJ_TO_PTR(self);
    int v = get_value(value);
    logic_set(c->sim, get_input(c, name), v);
    c->pending = 1;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_3(circuit_set_obj, circuit_set);

/* circuit.value(name) */
static mp_obj_t circuit_value(mp_obj_t self, mp_obj_t name)
{
    circuit_t *c = MP_OBJ_TO_PTR(self);
    return new_value(logic_value(c->sim, get_net(c->numbers, name)));
}
static MP_DEFINE_CONST_FUN_OBJ_2(circuit_value_obj, circuit_value);

/* circuit.next(): time of the next change, or None */
static mp_obj_t circuit_next(mp_obj_t self)
{
    circuit_t *c = MP_OBJ_TO_PTR(self);
    int32_t t = c->pending ? c->time : logic_next(c->sim);
    return t < 0 ? mp_const_none : mp_obj_new_int(t);
}
static MP_DEFINE_CONST_FUN_OBJ_1(circuit_next_obj, circuit_next);

/* circuit.reset() */
static mp_obj_t circuit_reset(mp_obj_t self)
{
    reset(MP_OBJ_TO_PTR(self));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(circuit_reset_obj, circuit_reset);

/* circuit.inputs(): names of the nets that no part drives */
static mp_obj_t circuit_inputs(mp_obj_t self)
{
    circuit_t *c = MP_OBJ_TO_PTR(self);
    mp_obj_t list = mp_obj_new_list(0, NULL);
    for(int i = 0; i < c->nnets; i++)
        if(!c->driven[i])
            mp_obj_list_append(list, mp_obj_subscr(c->names,
                MP_OBJ_NEW_SMALL_INT(i), MP_OBJ_SENTINEL));
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_1(circuit_inputs_obj, circuit_inputs);

/* circuit.advance(time): moves to that time, and returns the changes on the
   way as a list of (time, name, value) */
static mp_obj_t circuit_advance(mp_obj_t self, mp_obj_t time_obj)
{
    circuit_t *c = MP_OBJ_TO_PTR(self);
    int32_t end = get_time(time_obj), t;
    int steps = 0;

    if(end < c->time)
        mp_raise_ValueError(MP_ERROR_TEXT("this time has passed"));
    c->recorded = NULL;
    clear_changes(c, MAX_TIME);
    if(c->pending) {
        c->pending = 0;
        logic_step(c->sim, c->time);
    }
    while((t = logic_next(c->sim)) >= 0 && t <= end) {
        c->time = t;
        logic_step(c->sim, t);
        if(++steps % EVERY == 0)
            api->delay_ms(0);
        if(c->full)
            mp_raise_msg((mp_obj_type_t *)mp_load_global(MP_QSTR_MemoryError),
                NULL);
    }
    c->time = end;

    mp_obj_t list = mp_obj_new_list(0, NULL);
    for(chunk_t *chunk = c->first; chunk; chunk = chunk->next)
        for(int i = 0; i < chunk->count; i++) {
            change_t const *e = &chunk->changes[i];
            mp_obj_t fields[3];
            fields[0] = mp_obj_new_int(e->time);
            fields[1] = mp_obj_subscr(c->names, MP_OBJ_NEW_SMALL_INT(e->net),
                MP_OBJ_SENTINEL);
            fields[2] = new_value(e->value);
            mp_obj_list_append(list, mp_obj_new_tuple(3, fields));
        }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_2(circuit_advance_obj, circuit_advance);

/*** A whole run ***/

/* What happens to an input: a list of (time, value), or a clock */
typedef struct {
    mp_obj_t *changes;      /* NULL for a clock */
    int count, index, net, value;
    int32_t time;           /* of its next change, or -1 */
    int32_t first, period;  /* of a clock; the period is 0 for a value */
} source_t;

/* Reads the next change of a list */
static void read_change(source_t *s)
{
    size_t n = 0;
    mp_obj_t *fields;
    if(s->index == s->count) {
        s->time = -1;
        return;
    }
    mp_obj_t obj = s->changes[s->index++];
    if(is_list(obj))
        mp_obj_get_array(obj, &n, &fields);
    if(n != 2)
        mp_raise_ValueError(
            MP_ERROR_TEXT("an input must have (time, value) pairs"));
    int32_t time = get_time(fields[0]);
    if(s->index > 1 && time <= s->time)
        mp_raise_ValueError(
            MP_ERROR_TEXT("the times of an input must increase"));
    s->time = time;
    s->value = get_value(fields[1]);
}

/* An input is a value, a list of (time, value), or a tuple with the first rise
   of a clock and its period */
static void read_source(source_t *s, mp_obj_t obj)
{
    size_t n;
    s->changes = NULL;
    s->index = s->count = 0;
    s->time = 0;
    s->period = 0;
    if(mp_obj_get_type(obj) == &mp_type_list) {
        mp_obj_get_array(obj, &n, &s->changes);
        s->count = n;
        read_change(s);
    }
    else if(mp_obj_get_type(obj) == &mp_type_tuple) {
        mp_obj_t *fields;
        mp_obj_get_array(obj, &n, &fields);
        if(n != 2)
            mp_raise_ValueError(
                MP_ERROR_TEXT("a clock must be (first rise, period)"));
        s->first = get_time(fields[0]);
        s->period = get_time(fields[1]);
        if(s->period < 2)
            mp_raise_ValueError(
                MP_ERROR_TEXT("the period must be 2 or more"));
        s->value = (s->first == 0);
    }
    else
        s->value = get_value(obj);
}

static void next_change(source_t *s)
{
    if(s->changes)
        read_change(s);
    else if(!s->period)
        s->time = -1;
    else if(s->time < s->first) {
        s->time = s->first;
        s->value = 1;
    }
    else {
        int high = s->period / 2;
        s->time += s->value ? high : s->period - high;
        s->value = !s->value;
    }
}

/* circuit.run(inputs, until, progress=None, signals=None, limit=50000) */
static mp_obj_t circuit_run(size_t n_args, mp_obj_t const *args,
    mp_map_t *kw_args)
{
    mp_arg_t const allowed[5] = {
        { MP_QSTR_inputs, MP_ARG_REQUIRED | MP_ARG_OBJ, { 0 } },
        { MP_QSTR_until, MP_ARG_REQUIRED | MP_ARG_OBJ, { 0 } },
        { MP_QSTR_progress, MP_ARG_OBJ, { .u_obj = mp_const_none } },
        { MP_QSTR_signals, MP_ARG_OBJ, { .u_obj = mp_const_none } },
        { MP_QSTR_limit, MP_ARG_INT, { .u_int = 50000 } },
    };
    mp_arg_val_t values[5];
    circuit_t *c = MP_OBJ_TO_PTR(args[0]);

    mp_arg_parse_all(n_args - 1, args + 1, kw_args, 5, allowed, values);
    mp_map_t *inputs = get_dict(values[0].u_obj, c->numbers);
    int32_t end = get_time(values[1].u_obj);
    mp_obj_t progress = values[2].u_obj;
    int limit = values[4].u_int;
    if(limit < 1)
        mp_raise_ValueError(MP_ERROR_TEXT("limit must be 1 or more"));

    int count = 0;
    source_t *sources = get_memory(inputs->alloc * sizeof *sources);
    for(size_t i = 0; i < inputs->alloc; i++) {
        if(!mp_map_slot_is_filled(inputs, i))
            continue;
        sources[count].net = get_input(c, inputs->table[i].key);
        read_source(&sources[count++], inputs->table[i].value);
    }
    uint8_t *recorded = NULL;
    if(values[3].u_obj != mp_const_none) {
        size_t n;
        mp_obj_t *names;
        if(!is_list(values[3].u_obj))
            mp_raise_TypeError(MP_ERROR_TEXT("signals must be a list"));
        mp_obj_get_array(values[3].u_obj, &n, &names);
        recorded = get_memory(c->nnets);
            for(size_t i = 0; i < n; i++)
            recorded[get_net(c->numbers, names[i])] = 1;
    }

    clear_changes(c, limit);
    c->recorded = recorded;
    reset(c);
    c->pending = 0;
    int32_t t = 0;
    int steps = 0, last_percent = -1;
    do {
        for(int i = 0; i < count; i++)
            if(sources[i].time == t) {
                logic_set(c->sim, sources[i].net, sources[i].value);
                next_change(&sources[i]);
            }
        c->time = t;
        logic_step(c->sim, t);
        if(steps++ % EVERY == 0) {
            api->delay_ms(0);
            int percent = end >= 1000 ? t / (end / 100) : 0;
            percent = percent > 100 ? 100 : percent;
            if(progress != mp_const_none && percent != last_percent) {
                last_percent = percent;
                mp_obj_t p[2] = { mp_obj_new_int(percent),
                    mp_obj_new_str("Logic", 5) };
                mp_call_function_n_kw(progress, 2, 0, p);
            }
        }
        t = logic_next(c->sim);
        for(int i = 0; i < count; i++)
            if(sources[i].time >= 0 && (t < 0 || sources[i].time < t))
                t = sources[i].time;
    } while(t >= 0 && t <= end && !c->full);
    if(!c->full)
        c->time = end;

    result_t *r = get_memory(sizeof *r);
    r->base.type = (mp_obj_type_t *)&result_type;
    r->first = c->first;
    r->names = c->names;
    r->numbers = c->numbers;
    r->recorded = c->recorded;
    r->nnets = c->nnets;
    r->count = c->stored;
    r->full = c->full;
    r->end = c->time;
    /* The changes now belong to the result */
    c->first = c->last = NULL;
    c->recorded = NULL;
    return MP_OBJ_FROM_PTR(r);
}
static MP_DEFINE_CONST_FUN_OBJ_KW(circuit_run_obj, 3, circuit_run);

static void circuit_attr(mp_obj_t self, qstr attr, mp_obj_t *dest)
{
    circuit_t *c = MP_OBJ_TO_PTR(self);
    if(dest[0] != MP_OBJ_NULL)
        return;
    if(attr == MP_QSTR_time)
        dest[0] = mp_obj_new_int(c->time);
    else
        dest[1] = MP_OBJ_SENTINEL; /* Look for a method */
}

static void circuit_print(mp_print_t const *print, mp_obj_t self,
    mp_print_kind_t kind)
{
    circuit_t *c = MP_OBJ_TO_PTR(self);
    (void)kind;
    mp_printf(print, "<Circuit: %d parts, %d nets>", c->nparts, c->nnets);
}

/*** Results ***/

static int find(result_t *r, mp_obj_t name)
{
    int net = get_net(r->numbers, name);
    if(r->recorded && !r->recorded[net])
        mp_raise_type_arg(&mp_type_KeyError, name);
    return net;
}

/* result[name]: list of (time, value) */
static mp_obj_t result_subscr(mp_obj_t self, mp_obj_t name, mp_obj_t value)
{
    result_t *r = MP_OBJ_TO_PTR(self);
    if(value != MP_OBJ_SENTINEL)
        return MP_OBJ_NULL;
    int net = find(r, name), first = 1;
    mp_obj_t list = mp_obj_new_list(0, NULL);
    for(chunk_t *c = r->first; c; c = c->next)
        for(int i = 0; i < c->count; i++) {
            if(c->changes[i].net != net)
                continue;
            mp_obj_t pair[2] = { MP_OBJ_NEW_SMALL_INT(0), mp_const_none };
            if(first && c->changes[i].time > 0)
                mp_obj_list_append(list, mp_obj_new_tuple(2, pair));
            first = 0;
            pair[0] = mp_obj_new_int(c->changes[i].time);
            pair[1] = new_value(c->changes[i].value);
            mp_obj_list_append(list, mp_obj_new_tuple(2, pair));
        }
    if(first) {
        mp_obj_t pair[2] = { MP_OBJ_NEW_SMALL_INT(0), mp_const_none };
        mp_obj_list_append(list, mp_obj_new_tuple(2, pair));
    }
    return list;
}

/* result.at(name, time): the value at that time */
static mp_obj_t result_at(mp_obj_t self, mp_obj_t name, mp_obj_t time_obj)
{
    result_t *r = MP_OBJ_TO_PTR(self);
    int net = find(r, name), v = LOGIC_X;
    int32_t time = get_time(time_obj);
    for(chunk_t *c = r->first; c; c = c->next)
        for(int i = 0; i < c->count; i++) {
            if(c->changes[i].time > time)
                return new_value(v);
            if(c->changes[i].net == net)
                v = c->changes[i].value;
        }
    return new_value(v);
}
static MP_DEFINE_CONST_FUN_OBJ_3(result_at_obj, result_at);

/* result.names() -> list of str */
static mp_obj_t result_names(mp_obj_t self)
{
    result_t *r = MP_OBJ_TO_PTR(self);
    mp_obj_t list = mp_obj_new_list(0, NULL);
    for(int i = 0; i < r->nnets; i++)
        if(!r->recorded || r->recorded[i])
            mp_obj_list_append(list, mp_obj_subscr(r->names,
                MP_OBJ_NEW_SMALL_INT(i), MP_OBJ_SENTINEL));
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_1(result_names_obj, result_names);

/* result.end and result.full */
static void result_attr(mp_obj_t self, qstr attr, mp_obj_t *dest)
{
    result_t *r = MP_OBJ_TO_PTR(self);
    if(dest[0] != MP_OBJ_NULL)
        return;
    if(attr == MP_QSTR_end)
        dest[0] = mp_obj_new_int(r->end);
    else if(attr == MP_QSTR_full)
        dest[0] = mp_obj_new_bool(r->full);
    else
        dest[1] = MP_OBJ_SENTINEL; /* Look for a method */
}

static mp_obj_t result_unary_op(mp_unary_op_t op, mp_obj_t self)
{
    result_t *r = MP_OBJ_TO_PTR(self);
    return op == MP_UNARY_OP_LEN ? mp_obj_new_int(r->count) : MP_OBJ_NULL;
}

static void result_print(mp_print_t const *print, mp_obj_t self,
    mp_print_kind_t kind)
{
    result_t *r = MP_OBJ_TO_PTR(self);
    (void)kind;
    mp_printf(print, "<Result: %d changes until %d>", r->count, (int)r->end);
}

/*** Called by "import" ***/

static mp_map_elem_t circuit_table[7], result_table[2];
static MP_DEFINE_CONST_DICT(circuit_locals, circuit_table);
static MP_DEFINE_CONST_DICT(result_locals, result_table);

#define METHOD(table, i, name, obj) table[i] = (mp_map_elem_t){ \
    MP_OBJ_NEW_QSTR(name), MP_OBJ_FROM_PTR(&obj) }

mp_obj_t mpy_init(mp_obj_fun_bc_t *self, size_t n_args, size_t n_kw,
    mp_obj_t *args)
{
    MP_DYNRUNTIME_INIT_ENTRY
    api = pe_native_api_get();

    circuit_type.base.type = (void *)&mp_type_type;
    circuit_type.name = MP_QSTR_Circuit;
    METHOD(circuit_table, 0, MP_QSTR_run, circuit_run_obj);
    METHOD(circuit_table, 1, MP_QSTR_set, circuit_set_obj);
    METHOD(circuit_table, 2, MP_QSTR_value, circuit_value_obj);
    METHOD(circuit_table, 3, MP_QSTR_next, circuit_next_obj);
    METHOD(circuit_table, 4, MP_QSTR_advance, circuit_advance_obj);
    METHOD(circuit_table, 5, MP_QSTR_reset, circuit_reset_obj);
    METHOD(circuit_table, 6, MP_QSTR_inputs, circuit_inputs_obj);
    MP_OBJ_TYPE_SET_SLOT(&circuit_type, print, circuit_print, 0);
    MP_OBJ_TYPE_SET_SLOT(&circuit_type, attr, circuit_attr, 1);
    MP_OBJ_TYPE_SET_SLOT(&circuit_type, locals_dict, (void *)&circuit_locals,
        2);

    result_type.base.type = (void *)&mp_type_type;
    result_type.name = MP_QSTR_Result;
    METHOD(result_table, 0, MP_QSTR_at, result_at_obj);
    METHOD(result_table, 1, MP_QSTR_names, result_names_obj);
    MP_OBJ_TYPE_SET_SLOT(&result_type, print, result_print, 0);
    MP_OBJ_TYPE_SET_SLOT(&result_type, unary_op, result_unary_op, 1);
    MP_OBJ_TYPE_SET_SLOT(&result_type, subscr, result_subscr, 2);
    MP_OBJ_TYPE_SET_SLOT(&result_type, attr, result_attr, 3);
    MP_OBJ_TYPE_SET_SLOT(&result_type, locals_dict, (void *)&result_locals, 4);

    mp_store_global(MP_QSTR_Circuit, MP_OBJ_FROM_PTR(&new_circuit_obj));
    MP_DYNRUNTIME_INIT_EXIT
}
