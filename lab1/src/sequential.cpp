
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <vector>

using Grid = std::vector<std::vector<double>>;

// Инициализация температурной сетки
void initializeGrid(Grid& grid, int n) {
    // Граничные условия
    const double top = 100.0;
    const double bottom = 0.0;
    const double left = 75.0;
    const double right = 50.0;

    // Верхняя и нижняя границы
    for (int j = 0; j < n; ++j) {
        grid[0][j] = top;
        grid[n - 1][j] = bottom;
    }

    // Левая и правая границы
    for (int i = 0; i < n; ++i) {
        grid[i][0] = left;
        grid[i][n - 1] = right;
    }

    // Углы: среднее значение соседних границ
    grid[0][0] = (top + left) / 2.0;
    grid[0][n - 1] = (top + right) / 2.0;
    grid[n - 1][0] = (bottom + left) / 2.0;
    grid[n - 1][n - 1] = (bottom + right) / 2.0;
}

// Одна итерация метода Якоби
void jacobiIteration(const Grid& current, Grid& next, int n) {
    for (int i = 1; i < n - 1; ++i) {
        for (int j = 1; j < n - 1; ++j) {
            next[i][j] = 0.25 * (
                current[i - 1][j] +
                current[i + 1][j] +
                current[i][j - 1] +
                current[i][j + 1]
            );
        }
    }
}

// Максимальное изменение температуры
double calculateMaxDifference(
    const Grid& current,
    const Grid& next,
    int n
) {
    double maxDiff = 0.0;

    for (int i = 1; i < n - 1; ++i) {
        for (int j = 1; j < n - 1; ++j) {
            maxDiff = std::max(
                maxDiff,
                std::abs(next[i][j] - current[i][j])
            );
        }
    }

    return maxDiff;
}

// Сохранение температурной сетки
void saveGrid(const Grid& grid, int n) {
    std::ofstream file("results/temperature.csv");

    if (!file.is_open()) {
        throw std::runtime_error("Cannot open output file");
    }

    file << std::fixed << std::setprecision(15);

    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) {
            file << grid[i][j];

            if (j != n - 1) {
                file << ",";
            }
        }
        file << "\n";
    }
}

int main(int argc, char* argv[]) {
    int n = 500;
    double epsilon = 1e-5;
    int maxIterations = 100000;
    bool saveOutput = true;

    if (argc >= 2) {
        n = std::atoi(argv[1]);
    }

    if (argc >= 3) {
        epsilon = std::atof(argv[2]);
    }

    if (argc >= 4) {
        maxIterations = std::atoi(argv[3]);
    }
    if (argc >= 5) {
        saveOutput = std::atoi(argv[4]) != 0;
    }

    if (n < 3 || !std::isfinite(epsilon) || epsilon <= 0.0 || maxIterations <= 0) {
        std::cerr << "Invalid parameters\n";
        return 1;
    }

    // Две сетки для чередования итераций
    Grid current(n, std::vector<double>(n, 0.0));
    Grid next(n, std::vector<double>(n, 0.0));

    initializeGrid(current, n);
    initializeGrid(next, n);

    int iterations = 0;
    double maxDiff = 0.0;

    auto start = std::chrono::high_resolution_clock::now();

    do {
        jacobiIteration(current, next, n);

        maxDiff = calculateMaxDifference(current, next, n);

        current.swap(next);
        ++iterations;

    } while (maxDiff >= epsilon && iterations < maxIterations);

    auto finish = std::chrono::high_resolution_clock::now();

    double elapsed = std::chrono::duration<double>(
        finish - start
    ).count();

    if (saveOutput) {
        saveGrid(current, n);
    }

    std::cout << std::fixed << std::setprecision(15);
    std::cout << "Grid size: " << n << " x " << n << "\n";
    std::cout << "Iterations: " << iterations << "\n";
    std::cout << "Converged: " << (maxDiff < epsilon ? "yes" : "no") << "\n";
    std::cout << "Final difference: " << std::scientific << std::setprecision(17) << maxDiff << "\n";
    std::cout << std::fixed << std::setprecision(15);
    std::cout << "Execution time: " << elapsed << " seconds\n";

    return 0;
}
