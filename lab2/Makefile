MPICXX ?= mpicxx
CXXFLAGS ?= -O3 -std=c++17 -Wall -Wextra -pedantic

TARGET = dijkstra_mpi_cpp
SRC = src/dijkstra_mpi.cpp

.PHONY: all clean run test test-full

all: $(TARGET)

$(TARGET): $(SRC)
	$(MPICXX) $(CXXFLAGS) -DOMPI_SKIP_MPICXX=1 -DMPICH_SKIP_MPICXX=1 -o $@ $<

run: $(TARGET)
	mpirun -np 4 ./$(TARGET) -n 2000 -d 0.25 --seed 1

test: $(TARGET)
	mpirun -np 2 ./$(TARGET) -n 200 -d 0.30 --seed 42 --verify

test-full: $(TARGET)
	python3 scripts/test_cpp.py

clean:
	rm -f $(TARGET)
