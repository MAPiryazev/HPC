#include <mpi.h>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr int INF = INT_MAX / 4;

struct Options {
    int n = 2000;
    double density = 0.25;
    int max_weight = 100;
    unsigned int seed = 1;
    int source = 0;
    bool verify = false;
};

void usage(const char* prog) {
    std::cerr << "Usage: " << prog << " [options]\n\n"
              << "Options:\n"
              << "  -n, --vertices N       Number of vertices (default: 2000)\n"
              << "  -d, --density P        Edge probability for extra edges, 0..1 (default: 0.25)\n"
              << "  -w, --max-weight W     Maximum positive edge weight (default: 100)\n"
              << "  -s, --source S         Source vertex (default: 0)\n"
              << "      --seed SEED        Graph generation seed (default: 1)\n"
              << "      --verify           Compare with serial Dijkstra on rank 0\n"
              << "  -h, --help             Show this help\n";
}

bool parse_int(const char* text, int& result) {
    char* end = nullptr;
    errno = 0;
    const long value = std::strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value < 0 || value > INT_MAX) {
        return false;
    }
    result = static_cast<int>(value);
    return true;
}

bool parse_uint(const char* text, unsigned int& result) {
    char* end = nullptr;
    errno = 0;
    const unsigned long value = std::strtoul(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value > UINT_MAX) {
        return false;
    }
    result = static_cast<unsigned int>(value);
    return true;
}

bool parse_double(const char* text, double& result) {
    char* end = nullptr;
    errno = 0;
    const double value = std::strtod(text, &end);
    if (errno != 0 || end == text || *end != '\0' || !std::isfinite(value)) {
        return false;
    }
    result = value;
    return true;
}

// Returns 1 on success, 0 on invalid arguments, and -1 for --help.
int parse_options(int argc, char** argv, Options& opts) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if ((arg == "-n" || arg == "--vertices") && i + 1 < argc) {
            if (!parse_int(argv[++i], opts.n)) return 0;
        } else if ((arg == "-d" || arg == "--density") && i + 1 < argc) {
            if (!parse_double(argv[++i], opts.density)) return 0;
        } else if ((arg == "-w" || arg == "--max-weight") && i + 1 < argc) {
            if (!parse_int(argv[++i], opts.max_weight)) return 0;
        } else if ((arg == "-s" || arg == "--source") && i + 1 < argc) {
            if (!parse_int(argv[++i], opts.source)) return 0;
        } else if (arg == "--seed" && i + 1 < argc) {
            if (!parse_uint(argv[++i], opts.seed)) return 0;
        } else if (arg == "--verify") {
            opts.verify = true;
        } else if (arg == "-h" || arg == "--help") {
            return -1;
        } else {
            return 0;
        }
    }

    if (opts.n <= 0 || opts.density < 0.0 || opts.density > 1.0 ||
        opts.max_weight <= 0 || opts.source < 0 || opts.source >= opts.n) {
        return 0;
    }

    // The generated chain guarantees a path of at most (n-1)*max_weight.
    // INF is reserved for unreachable vertices, so all possible distances
    // and edge weights must be strictly less than it.
    if (opts.max_weight >= INF ||
        static_cast<std::uint64_t>(opts.n - 1) * static_cast<std::uint64_t>(opts.max_weight) >=
            static_cast<std::uint64_t>(INF)) {
        return 0;
    }
    return 1;
}

unsigned int mix32(unsigned int x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

unsigned int edge_hash(unsigned int seed, int i, int j) {
    const auto a = static_cast<unsigned int>(i);
    const auto b = static_cast<unsigned int>(j);
    return mix32(seed ^ (a * 0x9e3779b9U) ^ (b * 0x85ebca6bU));
}

int edge_weight(unsigned int seed, int i, int j, int max_weight) {
    return static_cast<int>(edge_hash(seed + 17U, i, j) % static_cast<unsigned int>(max_weight)) + 1;
}

std::vector<int> generate_graph(int n, double density, int max_weight, unsigned int seed) {
    const auto count = static_cast<std::size_t>(n);
    if (count > std::vector<int>().max_size() / count) {
        throw std::length_error("graph matrix size exceeds addressable memory");
    }
    std::vector<int> graph(count * count, INF);
    const auto threshold = static_cast<unsigned int>(density * 4294967295.0);

    for (int i = 0; i < n; ++i) {
        graph[static_cast<std::size_t>(i) * count + static_cast<std::size_t>(i)] = 0;
    }

    // A chain makes the generated undirected graph connected.
    for (int i = 0; i + 1 < n; ++i) {
        const int w = edge_weight(seed, i, i + 1, max_weight);
        graph[static_cast<std::size_t>(i) * count + static_cast<std::size_t>(i + 1)] = w;
        graph[static_cast<std::size_t>(i + 1) * count + static_cast<std::size_t>(i)] = w;
    }

    for (int i = 0; i < n; ++i) {
        for (int j = i + 2; j < n; ++j) {
            if (edge_hash(seed, i, j) <= threshold) {
                const int w = edge_weight(seed, i, j, max_weight);
                graph[static_cast<std::size_t>(i) * count + static_cast<std::size_t>(j)] = w;
                graph[static_cast<std::size_t>(j) * count + static_cast<std::size_t>(i)] = w;
            }
        }
    }
    return graph;
}

std::pair<int, int> block_bounds(int n, int size, int rank) {
    const int base = n / size;
    const int rem = n % size;
    const int begin = rank * base + std::min(rank, rem);
    const int end = begin + base + (rank < rem ? 1 : 0);
    return {begin, end};
}

void fill_counts(int n, int size, std::vector<int>& counts, std::vector<int>& displs) {
    for (int rank = 0; rank < size; ++rank) {
        const auto [begin, end] = block_bounds(n, size, rank);
        counts[rank] = end - begin;
        displs[rank] = begin;
    }
}

void dijkstra_mpi(const std::vector<int>& graph, int n, int source,
                  int rank, int size, std::vector<int>& dist) {
    const auto [begin, end] = block_bounds(n, size, rank);
    std::vector<int> visited(static_cast<std::size_t>(n), 0);
    std::fill(dist.begin(), dist.end(), INF);
    dist[source] = 0;

    for (int iter = 0; iter < n; ++iter) {
        struct MinLocation {
            int value;
            int index;
        } local_min{INF, -1}, global_min{};

        for (int i = begin; i < end; ++i) {
            if (!visited[i] && dist[i] < local_min.value) {
                local_min.value = dist[i];
                local_min.index = i;
            }
        }

        MPI_Allreduce(&local_min, &global_min, 1, MPI_2INT, MPI_MINLOC, MPI_COMM_WORLD);
        const int u = global_min.index;
        if (u < 0 || global_min.value >= INF) break;
        visited[u] = 1;

        for (int i = begin; i < end; ++i) {
            const int w = graph[static_cast<std::size_t>(u) * static_cast<std::size_t>(n) +
                                static_cast<std::size_t>(i)];
            if (!visited[i] && w < INF && global_min.value <= INF - w) {
                const int candidate = global_min.value + w;
                if (candidate < dist[i]) dist[i] = candidate;
            }
        }
    }
}

std::vector<int> dijkstra_serial(const std::vector<int>& graph, int n, int source) {
    std::vector<int> visited(static_cast<std::size_t>(n), 0);
    std::vector<int> dist(static_cast<std::size_t>(n), INF);
    dist[source] = 0;

    for (int iter = 0; iter < n; ++iter) {
        int u = -1;
        int best = INF;
        for (int i = 0; i < n; ++i) {
            if (!visited[i] && dist[i] < best) {
                best = dist[i];
                u = i;
            }
        }
        if (u < 0) break;
        visited[u] = 1;
        for (int i = 0; i < n; ++i) {
            const int w = graph[static_cast<std::size_t>(u) * static_cast<std::size_t>(n) +
                                static_cast<std::size_t>(i)];
            if (!visited[i] && w < INF && best <= INF - w) {
                const int candidate = best + w;
                if (candidate < dist[i]) dist[i] = candidate;
            }
        }
    }
    return dist;
}

std::uint64_t checksum_dist(const std::vector<int>& dist) {
    constexpr std::uint64_t mask = UINT64_C(0x7fffffffffffffff);
    std::uint64_t checksum = 0;
    for (const int distance : dist) {
        checksum = (checksum * UINT64_C(1315423911) + static_cast<std::uint64_t>(distance)) & mask;
    }
    return checksum;
}

}  // namespace

int main(int argc, char** argv) {
    MPI_Init(&argc, &argv);
    int rank = 0;
    int size = 0;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    try {
        Options opts;
        const int parse_result = parse_options(argc, argv, opts);
        if (parse_result <= 0) {
            if (rank == 0) {
                if (parse_result == 0) {
                    std::cerr << "Invalid arguments: density must be finite and in [0,1]; "
                              << "0 <= source < vertices; max_weight and "
                              << "(vertices - 1) * max_weight must be less than INF ("
                              << INF << ").\n";
                }
                usage(argv[0]);
            }
            MPI_Finalize();
            return parse_result == -1 ? 0 : 1;
        }

        const auto graph = generate_graph(opts.n, opts.density, opts.max_weight, opts.seed);
        std::vector<int> dist(static_cast<std::size_t>(opts.n));
        std::vector<int> counts(static_cast<std::size_t>(size));
        std::vector<int> displs(static_cast<std::size_t>(size));
        fill_counts(opts.n, size, counts, displs);
        const auto [begin, end] = block_bounds(opts.n, size, rank);
        std::vector<int> all_dist(rank == 0 ? static_cast<std::size_t>(opts.n) : 0);

        MPI_Barrier(MPI_COMM_WORLD);
        const double t0 = MPI_Wtime();
        dijkstra_mpi(graph, opts.n, opts.source, rank, size, dist);
        const double local_time = MPI_Wtime() - t0;
        double max_time = 0;
        MPI_Reduce(&local_time, &max_time, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
        MPI_Gatherv(dist.data() + begin, end - begin, MPI_INT,
                    all_dist.data(), counts.data(), displs.data(), MPI_INT, 0, MPI_COMM_WORLD);

        int ok = 1;
        if (rank == 0) {
            const std::uint64_t checksum = checksum_dist(all_dist);
            if (opts.verify) {
                const auto serial_dist = dijkstra_serial(graph, opts.n, opts.source);
                for (int i = 0; i < opts.n; ++i) {
                    if (serial_dist[i] != all_dist[i]) {
                        std::cerr << "Verification failed at vertex " << i << ": mpi=" << all_dist[i]
                                  << " serial=" << serial_dist[i] << '\n';
                        ok = 0;
                        break;
                    }
                }
            }

            std::cout << "vertices,processes,density,max_weight,source,seed,time_sec,checksum,verified\n"
                      << opts.n << ',' << size << ',' << std::fixed << std::setprecision(6)
                      << opts.density << ',' << opts.max_weight << ',' << opts.source << ',' << opts.seed
                      << ',' << max_time << ',' << checksum << ','
                      << (opts.verify ? (ok ? "yes" : "no") : "not_run") << '\n';
        }
        MPI_Finalize();
        return ok ? 0 : 3;
    } catch (const std::exception& error) {
        std::cerr << "Rank " << rank << ": " << error.what() << '\n';
        MPI_Abort(MPI_COMM_WORLD, 2);
        return 2;
    }
}
