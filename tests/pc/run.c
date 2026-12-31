/* run file [0]: runs a circuit from a file, with flip-flops that start at 0 if
   there's a second argument, and prints every change: time, net, value.
   File: nets, parts, input changes, end time; then for each part its type,
   number of inputs, delay, output, opposite output and inputs; then for each
   input change its time, net and value, in order of time. */
#include <stdio.h>
#include <stdlib.h>
#include "../../src/logic.h"

static void print(void *arg, int32_t time, int net, int value)
{
    printf("%d %d %c\n", (int)time, net, "01x"[value]);
}

static int number(FILE *f)
{
    int n;
    if(fscanf(f, "%d", &n) != 1) {
        fprintf(stderr, "file not valid\n");
        exit(1);
    }
    return n;
}

int main(int argc, char **argv)
{
    FILE *f = argc > 1 ? fopen(argv[1], "r") : NULL;
    if(!f)
        return 1;
    int nnets = number(f), nparts = number(f), ninputs = number(f);
    int end = number(f), bad;
    logic_part *parts = calloc(nparts + 1, sizeof *parts);
    int (*in)[3] = calloc(ninputs + 1, sizeof *in);
    for(int i = 0; i < nparts; i++) {
        logic_part *p = &parts[i];
        p->type = number(f);
        p->inputs = number(f);
        p->delay = number(f);
        p->out = number(f);
        p->out_n = number(f);
        for(int j = 0; j < p->inputs && j < LOGIC_MAX_INPUTS; j++)
            p->in[j] = number(f);
    }
    for(int i = 0; i < ninputs; i++)
        for(int j = 0; j < 3; j++)
            in[i][j] = number(f);
    fclose(f);

    size_t size = logic_size(parts, nparts, nnets, &bad);
    if(!size) {
        printf("bad part %d\n", bad);
        free(parts);
        free(in);
        return 2;
    }
    void *memory = malloc(size);
    logic_sim *s = logic_init(memory, parts, nparts, nnets, print, NULL);
    if(argc > 2)
        logic_start_at_0(s);
    for(int i = 0;;) {
        int32_t t = logic_next(s);
        if(i < ninputs && (t < 0 || in[i][0] < t))
            t = in[i][0];
        if(t < 0 || t > end)
            break;
        for(; i < ninputs && in[i][0] == t; i++)
            logic_set(s, in[i][1], in[i][2]);
        logic_step(s, t);
    }
    free(memory);
    free(parts);
    free(in);
    return 0;
}
