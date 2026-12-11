
#include <mpi.h>

#include <limits>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <vector>

int main(int argc, char** argv) {
    MPI_Init(&argc, &argv);

    int rank, size;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    int n = 500;
    double epsilon = 1e-5;
    int maxIterations = 100000;
    bool saveOutput = true;

    if (argc > 1) n = std::atoi(argv[1]);
    if (argc > 2) epsilon = std::atof(argv[2]);
    if (argc > 3) maxIterations = std::atoi(argv[3]);
    if (argc > 4) saveOutput = std::atoi(argv[4]) != 0;

    if (n < 3 || !std::isfinite(epsilon) || epsilon <= 0 ||
        maxIterations <= 0 || size > n - 2) {
        if (rank == 0) {
            std::cerr << "Invalid grid size, epsilon or process count\n";
        }
        MPI_Finalize();
        return 1;
    }

    const double top = 100.0;
    const double bottom = 0.0;
    const double left = 75.0;
    const double right = 50.0;

    // Распределение внутренних строк между процессами
    int totalRows = n - 2;
    int baseRows = totalRows / size;
    int remainder = totalRows % size;

    int localRows = baseRows + (rank < remainder ? 1 : 0);

    // Две локальные сетки: current и next.
    // Дополнительные строки используются для обмена границами.
    std::vector<double> current((localRows + 2) * n, 0.0);
    std::vector<double> next((localRows + 2) * n, 0.0);

    auto index = [n](int i, int j) {
        return i * n + j;
    };

    // Начальные условия на границах
    for (int j = 0; j < n; ++j) {
        current[index(0, j)] = top;
        current[index(localRows + 1, j)] = bottom;
    }

    // Левая и правая границы
    for (int i = 0; i < localRows + 2; ++i) {
        current[index(i, 0)] = left;
        current[index(i, n - 1)] = right;
    }

    // Углы
    current[index(0, 0)] = (top + left) / 2.0;
    current[index(0, n - 1)] = (top + right) / 2.0;
    current[index(localRows + 1, 0)] = (bottom + left) / 2.0;
    current[index(localRows + 1, n - 1)] = (bottom + right) / 2.0;

    // Для внутренних процессов начальные halo-строки будут заполнены обменом
    double globalDiff = std::numeric_limits<double>::infinity();
    int iterations = 0;

    MPI_Barrier(MPI_COMM_WORLD);
    double startTime = MPI_Wtime();

    while (globalDiff >= epsilon && iterations < maxIterations) {
        // Обмен граничными строками между соседними процессами
        int prev = (rank == 0) ? MPI_PROC_NULL : rank - 1;
        int nextRank = (rank == size - 1) ? MPI_PROC_NULL : rank + 1;

        MPI_Sendrecv(
            current.data() + index(1, 0), n, MPI_DOUBLE,
            prev, 0,
            current.data() + index(localRows + 1, 0), n, MPI_DOUBLE,
            nextRank, 0,
            MPI_COMM_WORLD, MPI_STATUS_IGNORE
        );

        MPI_Sendrecv(
            current.data() + index(localRows, 0), n, MPI_DOUBLE,
            nextRank, 1,
            current.data() + index(0, 0), n, MPI_DOUBLE,
            prev, 1,
            MPI_COMM_WORLD, MPI_STATUS_IGNORE
        );

        // Сохраняем границы и остальные значения
        next = current;

        double localDiff = 0.0;

        // Метод Якоби
        for (int i = 1; i <= localRows; ++i) {
            for (int j = 1; j < n - 1; ++j) {
                next[index(i, j)] = 0.25 * (
                    current[index(i - 1, j)] +
                    current[index(i + 1, j)] +
                    current[index(i, j - 1)] +
                    current[index(i, j + 1)]
                );

                double diff = std::abs(
                    next[index(i, j)] - current[index(i, j)]
                );

                localDiff = std::max(localDiff, diff);
            }
        }

        // Глобальная максимальная разность
        MPI_Allreduce(
            &localDiff, &globalDiff,
            1, MPI_DOUBLE, MPI_MAX,
            MPI_COMM_WORLD
        );

        current.swap(next);
        ++iterations;
    }

    double localElapsed = MPI_Wtime() - startTime;
    double elapsed = 0.0;

    MPI_Reduce(
        &localElapsed, &elapsed,
        1, MPI_DOUBLE, MPI_MAX,
        0, MPI_COMM_WORLD
    );

    if (saveOutput) {
        // Подготовка параметров для сбора строк
        std::vector<int> recvCounts(size);
        std::vector<int> displacements(size);

        for (int r = 0; r < size; ++r) {
            int rows = baseRows + (r < remainder ? 1 : 0);
            int firstRow = 1 + r * baseRows + std::min(r, remainder);

            recvCounts[r] = rows * n;
            displacements[r] = firstRow * n;
        }

        // Полная сетка создаётся только на процессе 0
        std::vector<double> fullGrid;

        if (rank == 0) {
            fullGrid.resize(n * n, 0.0);

            // Верхняя и нижняя границы
            for (int j = 0; j < n; ++j) {
                fullGrid[j] = top;
                fullGrid[(n - 1) * n + j] = bottom;
            }

            // Левая и правая границы
            for (int i = 0; i < n; ++i) {
                fullGrid[i * n] = left;
                fullGrid[i * n + n - 1] = right;
            }

            // Углы
            fullGrid[0] = (top + left) / 2.0;
            fullGrid[n - 1] = (top + right) / 2.0;
            fullGrid[(n - 1) * n] = (bottom + left) / 2.0;
            fullGrid[n * n - 1] = (bottom + right) / 2.0;
        }

        // Сбор внутренних строк со всех процессов
        MPI_Gatherv(
            current.data() + n,
            localRows * n,
            MPI_DOUBLE,
            rank == 0 ? fullGrid.data() : nullptr,
            recvCounts.data(),
            displacements.data(),
            MPI_DOUBLE,
            0,
            MPI_COMM_WORLD
        );

        // Сохранение полной сетки
        if (rank == 0) {
            std::ofstream file("results/temperature_mpi.csv");

            if (!file.is_open()) {
                std::cerr << "Cannot open MPI output file\n";
            } else {
                file << std::fixed << std::setprecision(15);

                for (int i = 0; i < n; ++i) {
                    for (int j = 0; j < n; ++j) {
                        file << fullGrid[i * n + j];

                        if (j != n - 1) {
                            file << ",";
                        }
                    }
                    file << "\n";
                }

                std::cout << "Temperature grid saved to results/temperature_mpi.csv\n";
            }
        }
    }

    if (rank == 0) {
        std::cout << "Grid size: " << n << " x " << n << '\n';
        std::cout << "Processes: " << size << '\n';
        std::cout << "Iterations: " << iterations << '\n';
        std::cout << "Converged: " << (globalDiff < epsilon ? "yes" : "no") << '\n';
        std::cout << "Final difference: "
                  << std::scientific << std::setprecision(17) << globalDiff << '\n';
        std::cout << "Execution time: "
                  << std::fixed << std::setprecision(15)
                  << elapsed << " seconds\n";
    }

    MPI_Finalize();
    return 0;
}
