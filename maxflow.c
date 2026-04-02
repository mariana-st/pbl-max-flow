#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <limits.h>
#include <stdarg.h>

#define MAX_TEXT_STEPS 2000
#define MAX_TEXT_STEP_LEN 256
#define MAX_ANIMATION_STEPS 400
#define MAX_ANIMATION_NODES 25
#define MAX_ANIMATION_EDGES 120
#define SNAP_DESC_LEN 256

typedef long long ll;

/* =========================
   Algorithm-only memory tracking
   ========================= */

static size_t algo_mem_current = 0;
static size_t algo_mem_peak = 0;

static void algo_mem_reset(void) {
    algo_mem_current = 0;
    algo_mem_peak = 0;
}

static void algo_mem_add(size_t size) {
    algo_mem_current += size;
    if (algo_mem_current > algo_mem_peak) {
        algo_mem_peak = algo_mem_current;
    }
}

static void algo_mem_sub(size_t size) {
    if (algo_mem_current >= size) {
        algo_mem_current -= size;
    } else {
        algo_mem_current = 0;
    }
}

static void *xmalloc(size_t size) {
    void *p = malloc(size);
    if (!p) {
        fprintf(stderr, "Out of memory.\n");
        exit(1);
    }
    return p;
}

static void *xcalloc(size_t count, size_t size) {
    void *p = calloc(count, size);
    if (!p) {
        fprintf(stderr, "Out of memory.\n");
        exit(1);
    }
    return p;
}

static void *algo_malloc(size_t size) {
    void *p = malloc(size);
    if (!p) {
        fprintf(stderr, "Out of memory.\n");
        exit(1);
    }
    algo_mem_add(size);
    return p;
}

static void *algo_calloc(size_t count, size_t size) {
    void *p = calloc(count, size);
    if (!p) {
        fprintf(stderr, "Out of memory.\n");
        exit(1);
    }
    algo_mem_add(count * size);
    return p;
}

static void *algo_realloc(void *ptr, size_t old_size, size_t new_size) {
    void *p = realloc(ptr, new_size);
    if (!p && new_size > 0) {
        fprintf(stderr, "Out of memory.\n");
        exit(1);
    }

    if (new_size > old_size) {
        algo_mem_add(new_size - old_size);
    } else if (old_size > new_size) {
        algo_mem_sub(old_size - new_size);
    }

    return p;
}

static void algo_free(void *ptr, size_t size) {
    if (ptr) {
        free(ptr);
        algo_mem_sub(size);
    }
}

/* =========================
   Data structures
   ========================= */

typedef struct {
    int id;
    int height;
    ll excess;
} NodeState;

typedef struct {
    char description[SNAP_DESC_LEN];
    int *heights;
    ll *excess;
    ll *flows;
    int *active_order;
    int active_order_len;
    int highlight_u;
    int highlight_v;
    int highlight_node;
} Snapshot;

typedef struct {
    int n;
    int raw_edges;
    int effective_edges;
    int source;
    int sink;

    ll **capacity;
    ll **flow;
    int **neighbors;
    int *degree;
    int *degree_cap;

    int *edge_u;
    int *edge_v;
    ll *edge_cap;

    int pushes;
    int relabels;
    int move_to_fronts;

    int *final_active_order;
    int final_active_order_len;

    char **steps;
    int step_count;
    int steps_truncated;

    Snapshot *snapshots;
    int snapshot_count;
    int snapshots_truncated;
    int animation_enabled;

    int collect_logs;
    int collect_animation;
} MaxFlowContext;

typedef struct {
    int n;
    int m;
    int source;
    int sink;
    int *u;
    int *v;
    ll *c;
} Dataset;

static Dataset *read_dataset(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "Could not open '%s': No such file or directory\n", path);
        return NULL;
    }

    Dataset *d = xmalloc(sizeof(Dataset));

    if (fscanf(f, "%d %d", &d->n, &d->m) != 2) {
        fprintf(stderr, "Invalid dataset header.\n");
        fclose(f);
        free(d);
        return NULL;
    }

    if (fscanf(f, "%d", &d->source) != 1 || fscanf(f, "%d", &d->sink) != 1) {
        fprintf(stderr, "Invalid source/sink lines.\n");
        fclose(f);
        free(d);
        return NULL;
    }

    d->u = xmalloc(sizeof(int) * d->m);
    d->v = xmalloc(sizeof(int) * d->m);
    d->c = xmalloc(sizeof(ll) * d->m);

    for (int i = 0; i < d->m; i++) {
        if (fscanf(f, "%d %d %lld", &d->u[i], &d->v[i], &d->c[i]) != 3) {
            fprintf(stderr, "Invalid edge line at index %d.\n", i);
            fclose(f);
            free(d->u);
            free(d->v);
            free(d->c);
            free(d);
            return NULL;
        }
    }

    fclose(f);
    return d;
}

static void free_dataset(Dataset *d) {
    if (!d) return;
    free(d->u);
    free(d->v);
    free(d->c);
    free(d);
}

static MaxFlowContext *create_context(int n, int collect_logs, int collect_animation) {
    MaxFlowContext *ctx = algo_malloc(sizeof(MaxFlowContext));
    memset(ctx, 0, sizeof(MaxFlowContext));

    ctx->n = n;
    ctx->source = 0;
    ctx->sink = n - 1;

    ctx->capacity = algo_malloc(sizeof(ll*) * n);
    ctx->flow = algo_malloc(sizeof(ll*) * n);

    for (int i = 0; i < n; i++) {
        ctx->capacity[i] = algo_calloc(n, sizeof(ll));
        ctx->flow[i] = algo_calloc(n, sizeof(ll));
    }

    ctx->neighbors = algo_calloc(n, sizeof(int*));
    ctx->degree = algo_calloc(n, sizeof(int));
    ctx->degree_cap = algo_calloc(n, sizeof(int));

    ctx->edge_u = NULL;
    ctx->edge_v = NULL;
    ctx->edge_cap = NULL;

    ctx->final_active_order = NULL;
    ctx->final_active_order_len = 0;

    ctx->collect_logs = collect_logs;
    ctx->collect_animation = collect_animation;

    if (collect_logs) {
        ctx->steps = xmalloc(sizeof(char*) * MAX_TEXT_STEPS);
    } else {
        ctx->steps = NULL;
    }

    if (collect_animation) {
        ctx->snapshots = xmalloc(sizeof(Snapshot) * MAX_ANIMATION_STEPS);
        memset(ctx->snapshots, 0, sizeof(Snapshot) * MAX_ANIMATION_STEPS);
    } else {
        ctx->snapshots = NULL;
    }

    return ctx;
}

static void free_context(MaxFlowContext *ctx) {
    if (!ctx) return;

    for (int i = 0; i < ctx->n; i++) {
        algo_free(ctx->capacity[i], sizeof(ll) * ctx->n);
        algo_free(ctx->flow[i], sizeof(ll) * ctx->n);
        if (ctx->neighbors[i]) {
            algo_free(ctx->neighbors[i], sizeof(int) * ctx->degree_cap[i]);
        }
    }

    algo_free(ctx->capacity, sizeof(ll*) * ctx->n);
    algo_free(ctx->flow, sizeof(ll*) * ctx->n);
    algo_free(ctx->neighbors, sizeof(int*) * ctx->n);
    algo_free(ctx->degree, sizeof(int) * ctx->n);
    algo_free(ctx->degree_cap, sizeof(int) * ctx->n);

    if (ctx->edge_u) algo_free(ctx->edge_u, sizeof(int) * ctx->effective_edges);
    if (ctx->edge_v) algo_free(ctx->edge_v, sizeof(int) * ctx->effective_edges);
    if (ctx->edge_cap) algo_free(ctx->edge_cap, sizeof(ll) * ctx->effective_edges);

    if (ctx->final_active_order) {
        algo_free(ctx->final_active_order, sizeof(int) * ctx->final_active_order_len);
    }

    if (ctx->collect_logs && ctx->steps) {
        for (int i = 0; i < ctx->step_count; i++) {
            free(ctx->steps[i]);
        }
        free(ctx->steps);
    }

    if (ctx->collect_animation && ctx->snapshots) {
        for (int i = 0; i < ctx->snapshot_count; i++) {
            free(ctx->snapshots[i].heights);
            free(ctx->snapshots[i].excess);
            free(ctx->snapshots[i].flows);
            free(ctx->snapshots[i].active_order);
        }
        free(ctx->snapshots);
    }

    algo_free(ctx, sizeof(MaxFlowContext));
}

static int has_neighbor(MaxFlowContext *ctx, int u, int v) {
    for (int i = 0; i < ctx->degree[u]; i++) {
        if (ctx->neighbors[u][i] == v) return 1;
    }
    return 0;
}

static void ensure_neighbor_capacity(MaxFlowContext *ctx, int u) {
    if (ctx->degree[u] >= ctx->degree_cap[u]) {
        int old_cap = ctx->degree_cap[u];
        int new_cap = (old_cap == 0) ? 8 : old_cap * 2;
        size_t old_size = sizeof(int) * old_cap;
        size_t new_size = sizeof(int) * new_cap;
        ctx->neighbors[u] = algo_realloc(ctx->neighbors[u], old_size, new_size);
        ctx->degree_cap[u] = new_cap;
    }
}

static void add_neighbor(MaxFlowContext *ctx, int u, int v) {
    if (has_neighbor(ctx, u, v)) return;
    ensure_neighbor_capacity(ctx, u);
    ctx->neighbors[u][ctx->degree[u]++] = v;
}

static void add_text_step(MaxFlowContext *ctx, const char *fmt, ...) {
    if (!ctx->collect_logs) return;
    if (ctx->step_count >= MAX_TEXT_STEPS) {
        ctx->steps_truncated = 1;
        return;
    }

    ctx->steps[ctx->step_count] = xmalloc(MAX_TEXT_STEP_LEN);

    va_list args;
    va_start(args, fmt);
    vsnprintf(ctx->steps[ctx->step_count], MAX_TEXT_STEP_LEN, fmt, args);
    va_end(args);

    ctx->step_count++;
}

static void capture_snapshot(
    MaxFlowContext *ctx,
    const char *description,
    int *height,
    ll *excess,
    int *active_order,
    int active_order_len,
    int highlight_u,
    int highlight_v,
    int highlight_node
) {
    if (!ctx->collect_animation) return;
    if (!ctx->animation_enabled) return;
    if (ctx->snapshot_count >= MAX_ANIMATION_STEPS) {
        ctx->snapshots_truncated = 1;
        return;
    }

    Snapshot *s = &ctx->snapshots[ctx->snapshot_count++];
    snprintf(s->description, SNAP_DESC_LEN, "%s", description);

    s->heights = xmalloc(sizeof(int) * ctx->n);
    s->excess = xmalloc(sizeof(ll) * ctx->n);
    s->flows = xmalloc(sizeof(ll) * ctx->effective_edges);

    for (int i = 0; i < ctx->n; i++) {
        s->heights[i] = height[i];
        s->excess[i] = excess[i];
    }

    for (int i = 0; i < ctx->effective_edges; i++) {
        int u = ctx->edge_u[i];
        int v = ctx->edge_v[i];
        s->flows[i] = ctx->flow[u][v];
    }

    s->active_order_len = active_order_len;
    if (active_order_len > 0) {
        s->active_order = xmalloc(sizeof(int) * active_order_len);
        for (int i = 0; i < active_order_len; i++) {
            s->active_order[i] = active_order[i];
        }
    } else {
        s->active_order = NULL;
    }

    s->highlight_u = highlight_u;
    s->highlight_v = highlight_v;
    s->highlight_node = highlight_node;
}

static void add_edge(MaxFlowContext *ctx, int u, int v, ll c) {
    ctx->raw_edges++;

    if (u == v || c <= 0) return;

    if (ctx->capacity[u][v] == 0) {
        int old_edges = ctx->effective_edges;
        int new_edges = old_edges + 1;

        ctx->edge_u = algo_realloc(ctx->edge_u, sizeof(int) * old_edges, sizeof(int) * new_edges);
        ctx->edge_v = algo_realloc(ctx->edge_v, sizeof(int) * old_edges, sizeof(int) * new_edges);
        ctx->edge_cap = algo_realloc(ctx->edge_cap, sizeof(ll) * old_edges, sizeof(ll) * new_edges);

        ctx->edge_u[old_edges] = u;
        ctx->edge_v[old_edges] = v;
        ctx->edge_cap[old_edges] = c;

        ctx->effective_edges = new_edges;

        add_neighbor(ctx, u, v);
        add_neighbor(ctx, v, u);
    } else {
        for (int i = 0; i < ctx->effective_edges; i++) {
            if (ctx->edge_u[i] == u && ctx->edge_v[i] == v) {
                ctx->edge_cap[i] += c;
                break;
            }
        }
    }

    ctx->capacity[u][v] += c;
}

static MaxFlowContext *build_context_from_dataset(
    const Dataset *d,
    int collect_logs,
    int collect_animation
) {
    MaxFlowContext *ctx = create_context(d->n, collect_logs, collect_animation);
    ctx->source = d->source;
    ctx->sink = d->sink;

    for (int i = 0; i < d->m; i++) {
        add_edge(ctx, d->u[i], d->v[i], d->c[i]);
    }

    ctx->animation_enabled =
        collect_animation &&
        (ctx->n <= MAX_ANIMATION_NODES && ctx->effective_edges <= MAX_ANIMATION_EDGES);

    return ctx;
}

static ll residual_capacity(MaxFlowContext *ctx, int u, int v) {
    return ctx->capacity[u][v] - ctx->flow[u][v];
}

static void push_flow(
    MaxFlowContext *ctx,
    int u,
    int v,
    int *height,
    ll *excess,
    int *active_order,
    int active_order_len
) {
    ll send = excess[u] < residual_capacity(ctx, u, v) ? excess[u] : residual_capacity(ctx, u, v);
    if (send <= 0) return;

    ctx->flow[u][v] += send;
    ctx->flow[v][u] -= send;
    excess[u] -= send;
    excess[v] += send;
    ctx->pushes++;

    add_text_step(ctx, "Push %lld from %d to %d", send, u, v);

    char desc[SNAP_DESC_LEN];
    snprintf(desc, sizeof(desc), "Push %lld trucks/day from %d to %d", send, u, v);
    capture_snapshot(ctx, desc, height, excess, active_order, active_order_len, u, v, u);
}

static void relabel_vertex(
    MaxFlowContext *ctx,
    int u,
    int *height,
    ll *excess,
    int *active_order,
    int active_order_len
) {
    int min_height = INT_MAX;
    for (int i = 0; i < ctx->degree[u]; i++) {
        int v = ctx->neighbors[u][i];
        if (residual_capacity(ctx, u, v) > 0 && height[v] < min_height) {
            min_height = height[v];
        }
    }

    if (min_height < INT_MAX) {
        int old_height = height[u];
        height[u] = min_height + 1;
        ctx->relabels++;

        add_text_step(ctx, "Relabel %d from %d to %d", u, old_height, height[u]);

        char desc[SNAP_DESC_LEN];
        snprintf(desc, sizeof(desc), "Relabel node %d from %d to %d", u, old_height, height[u]);
        capture_snapshot(ctx, desc, height, excess, active_order, active_order_len, -1, -1, u);
    }
}

static void discharge(
    MaxFlowContext *ctx,
    int u,
    int *height,
    ll *excess,
    int *seen,
    int *active_order,
    int active_order_len
) {
    while (excess[u] > 0) {
        if (seen[u] < ctx->degree[u]) {
            int v = ctx->neighbors[u][seen[u]];
            if (residual_capacity(ctx, u, v) > 0 && height[u] == height[v] + 1) {
                push_flow(ctx, u, v, height, excess, active_order, active_order_len);
            } else {
                seen[u]++;
            }
        } else {
            relabel_vertex(ctx, u, height, excess, active_order, active_order_len);
            seen[u] = 0;
        }
    }
}

static ll relabel_to_front(MaxFlowContext *ctx, int s, int t, int **out_height, ll **out_excess) {
    int n = ctx->n;
    int *height = algo_calloc(n, sizeof(int));
    ll *excess = algo_calloc(n, sizeof(ll));
    int *seen = algo_calloc(n, sizeof(int));

    height[s] = n;

    for (int i = 0; i < ctx->degree[s]; i++) {
        int v = ctx->neighbors[s][i];
        if (ctx->capacity[s][v] > 0) {
            ll pushed = ctx->capacity[s][v];
            ctx->flow[s][v] = pushed;
            ctx->flow[v][s] = -pushed;
            excess[v] += pushed;
            excess[s] -= pushed;
        }
    }

    int active_len = 0;
    int *vertices = algo_malloc(sizeof(int) * n);
    for (int i = 0; i < n; i++) {
        if (i != s && i != t) vertices[active_len++] = i;
    }

    add_text_step(ctx, "Initialize preflow from source %d", s);
    capture_snapshot(ctx, "Initialize preflow", height, excess, vertices, active_len, -1, -1, s);

    int i = 0;
    while (i < active_len) {
        int u = vertices[i];
        int old_height = height[u];

        discharge(ctx, u, height, excess, seen, vertices, active_len);

        if (height[u] > old_height) {
            int moved = vertices[i];
            for (int j = i; j > 0; j--) {
                vertices[j] = vertices[j - 1];
            }
            vertices[0] = moved;
            ctx->move_to_fronts++;

            add_text_step(ctx, "Move %d to front", u);

            char desc[SNAP_DESC_LEN];
            snprintf(desc, sizeof(desc), "Move node %d to front", u);
            capture_snapshot(ctx, desc, height, excess, vertices, active_len, -1, -1, u);

            i = 0;
        } else {
            i++;
        }
    }

    ctx->final_active_order_len = active_len;
    ctx->final_active_order = algo_malloc(sizeof(int) * active_len);
    for (int k = 0; k < active_len; k++) {
        ctx->final_active_order[k] = vertices[k];
    }

    ll max_flow = 0;
    for (int i2 = 0; i2 < ctx->degree[s]; i2++) {
        int v = ctx->neighbors[s][i2];
        if (ctx->flow[s][v] > 0) max_flow += ctx->flow[s][v];
    }

    algo_free(vertices, sizeof(int) * n);
    algo_free(seen, sizeof(int) * n);

    *out_height = height;
    *out_excess = excess;
    return max_flow;
}

static void print_json_string(const char *s) {
    putchar('"');
    for (const char *p = s; *p; p++) {
        if (*p == '\\' || *p == '"') {
            putchar('\\');
            putchar(*p);
        } else if (*p == '\n') {
            printf("\\n");
        } else if (*p == '\r') {
            printf("\\r");
        } else if (*p == '\t') {
            printf("\\t");
        } else {
            putchar(*p);
        }
    }
    putchar('"');
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <dataset.txt>\n", argv[0]);
        return 1;
    }

    Dataset *d = read_dataset(argv[1]);
    if (!d) return 1;

    /* =========================
       Pass 1: algorithm-only runtime + memory
       No logs, no animation
       ========================= */
    algo_mem_reset();
    MaxFlowContext *metrics_ctx = build_context_from_dataset(d, 0, 0);

    int *metrics_height = NULL;
    ll *metrics_excess = NULL;

    clock_t start = clock();
    ll metrics_max_flow = relabel_to_front(
        metrics_ctx,
        metrics_ctx->source,
        metrics_ctx->sink,
        &metrics_height,
        &metrics_excess
    );
    clock_t end = clock();

    double runtime_ms = ((double)(end - start)) * 1000.0 / CLOCKS_PER_SEC;
    size_t algorithm_memory_bytes = algo_mem_peak;

    algo_free(metrics_height, sizeof(int) * metrics_ctx->n);
    algo_free(metrics_excess, sizeof(ll) * metrics_ctx->n);
    free_context(metrics_ctx);

    /* =========================
       Pass 2: full output for UI
       Logs + animation
       ========================= */
    algo_mem_reset();
    MaxFlowContext *ui_ctx = build_context_from_dataset(d, 1, 1);

    int *height = NULL;
    ll *excess = NULL;
    ll max_flow = relabel_to_front(ui_ctx, ui_ctx->source, ui_ctx->sink, &height, &excess);

    /* Safety check: both passes should match */
    if (metrics_max_flow != max_flow) {
        fprintf(stderr, "Internal mismatch between metric pass and UI pass.\n");
        algo_free(height, sizeof(int) * ui_ctx->n);
        algo_free(excess, sizeof(ll) * ui_ctx->n);
        free_context(ui_ctx);
        free_dataset(d);
        return 1;
    }

    printf("{");

    printf("\"max_flow\":%lld,", max_flow);
    printf("\"runtime_ms\":%.3f,", runtime_ms);
    printf("\"algorithm_memory_bytes\":%zu,", algorithm_memory_bytes);
    printf("\"algorithm_memory_mb\":%.6f,", (double)algorithm_memory_bytes / (1024.0 * 1024.0));

    printf("\"nodes\":%d,", ui_ctx->n);
    printf("\"source\":%d,", ui_ctx->source);
    printf("\"sink\":%d,", ui_ctx->sink);
    printf("\"raw_edges\":%d,", ui_ctx->raw_edges);
    printf("\"effective_edges\":%d,", ui_ctx->effective_edges);
    printf("\"pushes\":%d,", ui_ctx->pushes);
    printf("\"relabels\":%d,", ui_ctx->relabels);
    printf("\"move_to_fronts\":%d,", ui_ctx->move_to_fronts);

    printf("\"active_order\":[");
    for (int i = 0; i < ui_ctx->final_active_order_len; i++) {
        if (i) printf(",");
        printf("%d", ui_ctx->final_active_order[i]);
    }
    printf("],");

    printf("\"node_states\":[");
    for (int i = 0; i < ui_ctx->n; i++) {
        if (i) printf(",");
        printf("{\"id\":%d,\"height\":%d,\"excess\":%lld}", i, height[i], excess[i]);
    }
    printf("],");

    printf("\"edges\":[");
    for (int i = 0; i < ui_ctx->effective_edges; i++) {
        if (i) printf(",");
        int u = ui_ctx->edge_u[i];
        int v = ui_ctx->edge_v[i];
        printf(
            "{\"from\":%d,\"to\":%d,\"capacity\":%lld,\"flow\":%lld}",
            u, v, ui_ctx->edge_cap[i], ui_ctx->flow[u][v]
        );
    }
    printf("],");

    printf("\"steps\":[");
    for (int i = 0; i < ui_ctx->step_count; i++) {
        if (i) printf(",");
        print_json_string(ui_ctx->steps[i]);
    }
    printf("],");
    printf("\"steps_truncated\":%s,", ui_ctx->steps_truncated ? "true" : "false");

    printf("\"animation_enabled\":%s,", ui_ctx->animation_enabled ? "true" : "false");
    printf("\"animation_steps\":[");
    for (int i = 0; i < ui_ctx->snapshot_count; i++) {
        if (i) printf(",");
        Snapshot *s = &ui_ctx->snapshots[i];

        printf("{");
        printf("\"description\":");
        print_json_string(s->description);
        printf(",");

        printf("\"highlight_u\":%d,", s->highlight_u);
        printf("\"highlight_v\":%d,", s->highlight_v);
        printf("\"highlight_node\":%d,", s->highlight_node);

        printf("\"active_order\":[");
        for (int j = 0; j < s->active_order_len; j++) {
            if (j) printf(",");
            printf("%d", s->active_order[j]);
        }
        printf("],");

        printf("\"node_states\":[");
        for (int j = 0; j < ui_ctx->n; j++) {
            if (j) printf(",");
            printf("{\"id\":%d,\"height\":%d,\"excess\":%lld}", j, s->heights[j], s->excess[j]);
        }
        printf("],");

        printf("\"edges\":[");
        for (int j = 0; j < ui_ctx->effective_edges; j++) {
            if (j) printf(",");
            printf(
                "{\"from\":%d,\"to\":%d,\"capacity\":%lld,\"flow\":%lld}",
                ui_ctx->edge_u[j], ui_ctx->edge_v[j], ui_ctx->edge_cap[j], s->flows[j]
            );
        }
        printf("]");

        printf("}");
    }
    printf("],");
    printf("\"animation_truncated\":%s", ui_ctx->snapshots_truncated ? "true" : "false");

    printf("}");

    algo_free(height, sizeof(int) * ui_ctx->n);
    algo_free(excess, sizeof(ll) * ui_ctx->n);
    free_context(ui_ctx);
    free_dataset(d);

    return 0;
}