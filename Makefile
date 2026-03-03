CXX = g++
CXXFLAGS = -std=c++17 -Wall -g
TARGET = libMemoryManager.a
OBJS = MemoryManager.o

all: $(TARGET)

$(TARGET): $(OBJS)
	ar rcs $@ $^

MemoryManager.o: MemoryManager.cpp MemoryManager.h
	$(CXX) $(CXXFLAGS) -c MemoryManager.cpp

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: all clean

