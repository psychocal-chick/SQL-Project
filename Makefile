CXX ?= g++
CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic
BASE = -std=c++17 -Icommon
REF = $(BASE) -Ireference
LAB = $(BASE) -Ipractice -Wno-unused-parameter
COMMON = $(wildcard common/*.hpp)
REF_HEADERS = $(COMMON) $(wildcard reference/*.hpp)
LAB_HEADERS = $(COMMON) $(wildcard practice/*.hpp)
LABS = lab1 lab2 lab3 lab4 lab5 lab6

.PHONY: all demo test verify practice labs $(LABS) sanitize clean
all: minisql

minisql: main.cpp $(REF_HEADERS)
	$(CXX) $(CXXFLAGS) $(REF) $< -o $@

demo: minisql
	./minisql --demo

ref-tests: tests/labs.cpp $(REF_HEADERS)
	$(CXX) $(CXXFLAGS) $(REF) $< -o $@

test: ref-tests
	./ref-tests

verify: test minisql
	python3 tests/differential.py ./minisql

practice: try-minisql
try-minisql: main.cpp $(LAB_HEADERS)
	$(CXX) $(CXXFLAGS) $(LAB) $< -o $@

lab-tests: tests/labs.cpp $(LAB_HEADERS)
	$(CXX) $(CXXFLAGS) $(LAB) $< -o $@

$(LABS): lab-tests
	./lab-tests $(@:lab%=%)

labs: lab-tests
	./lab-tests

sanitize: tests/labs.cpp $(REF_HEADERS)
	$(CXX) $(REF) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer $< -o sanitized-tests
	./sanitized-tests

clean:
	rm -f minisql ref-tests try-minisql lab-tests sanitized-tests
