#ifndef MEMORYMANAGER_H
#define MEMORYMANAGER_H

#include <functional>
#include <cstddef>
#include <map>

class MemoryManager {
private:

	// Linked List node for tracking holes
	struct Hole {
		size_t offset; // Offset in words from start of memory
		size_t length; // Length in words
		Hole* next;

		Hole(size_t off, size_t len) : offset(off), length(len), next(nullptr){}
	};

	unsigned wordSize;				// Size of words in bytes
	size_t memorySize; 				// Total size in words
	void* memoryBlock;				// Actual memory block
	Hole* holeList;					// Head of hole linked list
	std::function<int(int, void*)> allocatorFunc;	// Allocation algorithm

	// Track allocations address -> size in words
	std::map<void*, size_t> allocatedBlocks;

	// Helper functions
	void insertHole(size_t offset, size_t length);
	void mergeAdjacentHoles();
	void removeHole(size_t offset);
	void clearHoleList();

public:
	MemoryManager(unsigned wordSize, std::function<int(int, void*)> allocator);
	~MemoryManager();

	void initialize(size_t sizeInWords);
	void shutdown();
	void* allocate(size_t sizeInBytes);
	void free(void* address);
	void setAllocator(std::function<int(int, void*)> allocator);
	int dumpMemoryMap(char* filename);
	void* getList();
	void* getBitmap();
	unsigned getWordSize();
	void* getMemoryStart();
	unsigned getMemoryLimit();
};

// Allocation Algos
int bestFit(int sizeInWords, void* list);
int worstFit(int sizeInWords, void* list);


#endif

