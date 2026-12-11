#include <mpi.h>

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INF (INT_MAX / 4)

typedef struct {
    int n;
    double density;
    int max_weight;
    unsigned int seed;
    int source;
    int verify;
} Options;

static void usage(const char *prog) {
    if (prog == NULL) {
        prog = "dijkstra_mpi";
    }

    fprintf(stderr,
            "Usage: %s [options]\n"
            "\n"
            "Options:\n"
            "  -n, --vertices N       Number of vertices (default: 2000)\n"
            "  -d, --density P        Edge probability for extra edges, 0..1 (default: 0.25)\n"
            "  -w, --max-weight W     Maximum positive edge weight (default: 100)\n"
            "  -s, --source S         Source vertex (default: 0)\n"
            "      --seed SEED        Graph generation seed (default: 1)\n"
            "      --verify           Compare with serial Dijkstra on rank 0\n"
            "  -h, --help             Show this help\n",
            prog);
}

static int parse_int(const char *text, int *out) {
    char *end = NULL;
    long value;

    errno = 0;
    value = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value < 0 || value > INT_MAX) {
        return 0;
    }

    *out = (int)value;
    return 1;
}

static int parse_uint(const char *text, unsigned int *out) {
    char *end = NULL;
    unsigned long value;

    errno = 0;
    value = strtoul(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value > UINT_MAX) {
        return 0;
    }

    *out = (unsigned int)value;
    return 1;
}

static int parse_double(const char *text, double *out) {
    char *end = NULL;
    double value;

    errno = 0;
    value = strtod(text, &end);
    if (errno != 0 || end == text || *end != '\0') {
        return 0;
    }

    *out = value;
    return 1;
}

static int parse_options(int argc, char **argv, Options *opts) {
    int i;

    opts->n = 2000;
    opts->density = 0.25;
    opts->max_weight = 100;
    opts->seed = 1;
    opts->source = 0;
    opts->verify = 0;

    for (i = 1; i < argc; ++i) {
        if ((strcmp(argv[i], "-n") == 0 || strcmp(argv[i], "--vertices") == 0) && i + 1 < argc) {
            if (!parse_int(argv[++i], &opts->n)) {
                return 0;
            }
        } else if ((strcmp(argv[i], "-d") == 0 || strcmp(argv[i], "--density") == 0) && i + 1 < argc) {
            if (!parse_double(argv[++i], &opts->density)) {
                return 0;
            }
        } else if ((strcmp(argv[i], "-w") == 0 || strcmp(argv[i], "--max-weight") == 0) && i + 1 < argc) {
            if (!parse_int(argv[++i], &opts->max_weight)) {
                return 0;
            }
        } else if ((strcmp(argv[i], "-s") == 0 || strcmp(argv[i], "--source") == 0) && i + 1 < argc) {
            if (!parse_int(argv[++i], &opts->source)) {
                return 0;
            }
        } else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            if (!parse_uint(argv[++i], &opts->seed)) {
                return 0;
            }
        } else if (strcmp(argv[i], "--verify") == 0) {
            opts->verify = 1;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            return -1;
        } else {
            return 0;
        }
    }

    if (opts->n <= 0 || opts->density < 0.0 || opts->density > 1.0 ||
        opts->max_weight <= 0 || opts->source < 0 || opts->source >= opts->n) {
        return 0;
    }

    return 1;
}

static unsigned int mix32(unsigned int x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

static unsigned int edge_hash(unsigned int seed, int i, int j) {
    unsigned int a = (unsigned int)i;
    unsigned int b = (unsigned int)j;
    return mix32(seed ^ (a * 0x9e3779b9U) ^ (b * 0x85ebca6bU));
}

static int edge_weight(unsigned int seed, int i, int j, int max_weight) {
    return (int)(edge_hash(seed + 17U, i, j) % (unsigned int)max_weight) + 1;
}

static int *generate_graph(int n, double density, int max_weight, unsigned int seed) {
    int *graph;
    int i;
    int j;
    unsigned int threshold;

    graph = (int *)malloc((size_t)n * (size_t)n * sizeof(int));
    if (graph == NULL) {
        return NULL;
    }

    threshold = (unsigned int)(density * 4294967295.0);

    for (i = 0; i < n; ++i) {
        for (j = 0; j < n; ++j) {
            graph[(size_t)i * (size_t)n + (size_t)j] = (i == j) ? 0 : INF;
        }
    }

    /* A random graph can be disconnected. The chain guarantees reachability. */
    for (i = 0; i + 1 < n; ++i) {
        int w = edge_weight(seed, i, i + 1, max_weight);
        graph[(size_t)i * (size_t)n + (size_t)(i + 1)] = w;
        graph[(size_t)(i + 1) * (size_t)n + (size_t)i] = w;
    }

    for (i = 0; i < n; ++i) {
        for (j = i + 2; j < n; ++j) {
            if (edge_hash(seed, i, j) <= threshold) {
                int w = edge_weight(seed, i, j, max_weight);
                graph[(size_t)i * (size_t)n + (size_t)j] = w;
                graph[(size_t)j * (size_t)n + (size_t)i] = w;
            }
        }
    }

    return graph;
}

static void block_bounds(int n, int size, int rank, int *begin, int *end) {
    int base = n / size;
    int rem = n % size;

    *begin = rank * base + (rank < rem ? rank : rem);
    *end = *begin + base + (rank < rem ? 1 : 0);
}

static void fill_counts(int n, int size, int *counts, int *displs) {
    int rank;

    for (rank = 0; rank < size; ++rank) {
        int begin;
        int end;
        block_bounds(n, size, rank, &begin, &end);
        counts[rank] = end - begin;
        displs[rank] = begin;
    }
}

static void dijkstra_mpi(const int *graph, int n, int source, int rank, int size, int *dist) {
    int begin;
    int end;
    int *visited;
    int iter;
    int i;

    block_bounds(n, size, rank, &begin, &end);

    visited = (int *)calloc((size_t)n, sizeof(int));
    if (visited == NULL) {
        fprintf(stderr, "Rank %d: cannot allocate visited array\n", rank);
        MPI_Abort(MPI_COMM_WORLD, 2);
    }

    for (i = 0; i < n; ++i) {
        dist[i] = INF;
    }
    dist[source] = 0;

    for (iter = 0; iter < n; ++iter) {
        struct {
            int value;
            int index;
        } local_min, global_min;
        int u;

        local_min.value = INF;
        local_min.index = -1;

        for (i = begin; i < end; ++i) {
            if (!visited[i] && dist[i] < local_min.value) {
                local_min.value = dist[i];
                local_min.index = i;
            }
        }

        MPI_Allreduce(&local_min, &global_min, 1, MPI_2INT, MPI_MINLOC, MPI_COMM_WORLD);
        u = global_min.index;

        if (u < 0 || global_min.value >= INF) {
            break;
        }

        visited[u] = 1;

        for (i = begin; i < end; ++i) {
            int w = graph[(size_t)u * (size_t)n + (size_t)i];
            if (!visited[i] && w < INF && global_min.value <= INF - w) {
                int candidate = global_min.value + w;
                if (candidate < dist[i]) {
                    dist[i] = candidate;
                }
            }
        }
    }

    free(visited);
}

static void dijkstra_serial(const int *graph, int n, int source, int *dist) {
    int *visited;
    int iter;
    int i;

    visited = (int *)calloc((size_t)n, sizeof(int));
    if (visited == NULL) {
        fprintf(stderr, "Cannot allocate serial visited array\n");
        exit(2);
    }

    for (i = 0; i < n; ++i) {
        dist[i] = INF;
    }
    dist[source] = 0;

    for (iter = 0; iter < n; ++iter) {
        int u = -1;
        int best = INF;

        for (i = 0; i < n; ++i) {
            if (!visited[i] && dist[i] < best) {
                best = dist[i];
                u = i;
            }
        }

        if (u < 0) {
            break;
        }

        visited[u] = 1;

        for (i = 0; i < n; ++i) {
            int w = graph[(size_t)u * (size_t)n + (size_t)i];
            if (!visited[i] && w < INF && best <= INF - w) {
                int candidate = best + w;
                if (candidate < dist[i]) {
                    dist[i] = candidate;
                }
            }
        }
    }

    free(visited);
}

static long long checksum_dist(const int *dist, int n) {
    long long checksum = 0;
    int i;

    for (i = 0; i < n; ++i) {
        checksum = (checksum * 1315423911LL + dist[i]) & 0x7fffffffffffffffLL;
    }

    return checksum;
}

int main(int argc, char **argv) {
    int rank;
    int size;
    Options opts;
    int parse_result;
    int *graph = NULL;
    int *dist = NULL;
    int *all_dist = NULL;
    int *counts = NULL;
    int *displs = NULL;
    int begin;
    int end;
    double t0;
    double local_time;
    double max_time;
    int ok = 1;

    MPI_Init(&argc, &argv);
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    parse_result = parse_options(argc, argv, &opts);
    if (parse_result <= 0) {
        if (rank == 0) {
            usage(argv[0]);
        }
        MPI_Finalize();
        return parse_result == -1 ? 0 : 1;
    }

    graph = generate_graph(opts.n, opts.density, opts.max_weight, opts.seed);
    dist = (int *)malloc((size_t)opts.n * sizeof(int));
    counts = (int *)malloc((size_t)size * sizeof(int));
    displs = (int *)malloc((size_t)size * sizeof(int)); 

    if (graph == NULL || dist == NULL || counts == NULL || displs == NULL) {
        fprintf(stderr, "Rank %d: allocation failed. Try smaller -n.\n", rank);
        MPI_Abort(MPI_COMM_WORLD, 2);
    }

    fill_counts(opts.n, size, counts, displs);
    block_bounds(opts.n, size, rank, &begin, &end);

    if (rank == 0) {
        all_dist = (int *)malloc((size_t)opts.n * sizeof(int));
        if (all_dist == NULL) {
            fprintf(stderr, "Rank 0: allocation failed for gathered distances\n");
            MPI_Abort(MPI_COMM_WORLD, 2);
        }
    }

    MPI_Barrier(MPI_COMM_WORLD);
    t0 = MPI_Wtime();

    dijkstra_mpi(graph, opts.n, opts.source, rank, size, dist);

    local_time = MPI_Wtime() - t0;
    MPI_Reduce(&local_time, &max_time, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);

    MPI_Gatherv(dist + begin, end - begin, MPI_INT,
                all_dist, counts, displs, MPI_INT,
                0, MPI_COMM_WORLD);

    if (rank == 0) {
        long long checksum = checksum_dist(all_dist, opts.n);

        if (opts.verify) {
            int *serial_dist = (int *)malloc((size_t)opts.n * sizeof(int));
            if (serial_dist == NULL) {
                fprintf(stderr, "Rank 0: allocation failed for serial verification\n");
                MPI_Abort(MPI_COMM_WORLD, 2);
            }

            dijkstra_serial(graph, opts.n, opts.source, serial_dist);
            for (int i = 0; i < opts.n; ++i) {
                if (serial_dist[i] != all_dist[i]) {
                    fprintf(stderr,
                            "Verification failed at vertex %d: mpi=%d serial=%d\n",
                            i, all_dist[i], serial_dist[i]);
                    ok = 0;
                    break;
                }
            }
            free(serial_dist);
        }

        printf("vertices,processes,density,max_weight,source,seed,time_sec,checksum,verified\n");
        printf("%d,%d,%.6f,%d,%d,%u,%.6f,%lld,%s\n",
               opts.n, size, opts.density, opts.max_weight, opts.source, opts.seed,
               max_time, checksum, opts.verify ? (ok ? "yes" : "no") : "not_run");
    }

    free(all_dist);
    free(displs);
    free(counts);
    free(dist);
    free(graph);

    MPI_Finalize();
    return ok ? 0 : 3;
}
