# Unit tests on Linux, the counterpart of cs2-server-plugin-tests.vcxproj: `make test` builds and runs them.

CXX ?= g++
PLUGIN := ../cs2-server-plugin
GTEST := $(PLUGIN)/deps/googletest/googletest

CXXFLAGS := -std=c++17 -O1 -Wall -I$(PLUGIN) -I$(GTEST)/include -I$(GTEST)
SOURCES := accuracy_data_test.cpp \
	mouse_data_test.cpp \
	$(PLUGIN)/ui/accuracy_data.cpp \
	$(PLUGIN)/ui/mouse_data.cpp \
	$(GTEST)/src/gtest-all.cc \
	$(GTEST)/src/gtest_main.cc
BINARY := bin/cs2-server-plugin-tests

.PHONY: test build clean

test: build
	./$(BINARY)

build: $(BINARY)

$(BINARY): $(SOURCES) $(PLUGIN)/ui/accuracy_data.h $(PLUGIN)/ui/mouse_data.h
	mkdir -p bin
	$(CXX) $(CXXFLAGS) $(SOURCES) -pthread -o $@

clean:
	rm -rf bin
