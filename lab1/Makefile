
CXX = g++
MPICXX = mpic++

CXXFLAGS = -O2 -std=c++17 -Wall -Wextra
MPI_FLAGS = --use-hwthread-cpus

BIN_DIR = bin

SEQ = $(BIN_DIR)/sequential
PAR = $(BIN_DIR)/parallel

N ?= 200
EPS ?= 1e-5
P ?= 4

PYTHON ?= python3
COMPARE_BIN_DIR ?= .compare-bin
COMPARE_MPI_FLAGS ?= $(MPI_FLAGS) --oversubscribe
SIZES ?= 200 400
PROCESSES ?= 1 2 4 6 8 12
REPEATS ?= 5
MAX_ITERATIONS ?= 1000000
MPI_LAUNCHER ?= mpirun
COMPARE_OUTPUT ?= results/comparisons

.PHONY: all sequential parallel run-seq run-mpi compare clean

# Собрать обе программы
all: sequential parallel

# Создать директорию для бинарников
$(BIN_DIR):
	mkdir -p $(BIN_DIR)

# Последовательная версия
sequential: $(SEQ)

$(SEQ): src/sequential.cpp | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $< -o $@

# MPI-версия
parallel: $(PAR)

$(PAR): src/parallel.cpp | $(BIN_DIR)
	$(MPICXX) $(CXXFLAGS) $< -o $@

# Запуск последовательной версии
run-seq: sequential
	./$(SEQ) $(N) $(EPS)

# Запуск MPI-версии
run-mpi: parallel
	mpirun $(MPI_FLAGS) -np $(P) ./$(PAR) $(N) $(EPS)

# Сравнить размеры на одной машине, сохранив исходные результаты
compare:
	$(MAKE) -B BIN_DIR='$(COMPARE_BIN_DIR)' '$(COMPARE_BIN_DIR)/sequential' '$(COMPARE_BIN_DIR)/parallel'
	$(PYTHON) scripts/compare.py --sizes $(SIZES) --processes $(PROCESSES) \
		--repeats $(REPEATS) --epsilon $(EPS) --max-iterations $(MAX_ITERATIONS) \
		--launcher '$(MPI_LAUNCHER)' --mpi-flags='$(COMPARE_MPI_FLAGS)' --output '$(COMPARE_OUTPUT)' --bin-dir '$(COMPARE_BIN_DIR)' \
		--compiler '$(CXX)' --mpi-compiler '$(MPICXX)' --compiler-flags='$(CXXFLAGS)'

# Удалить скомпилированные программы
clean:
	rm -rf $(BIN_DIR)
