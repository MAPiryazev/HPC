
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

.PHONY: all sequential parallel run-seq run-mpi clean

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

# Удалить скомпилированные программы
clean:
	rm -rf $(BIN_DIR)
