#include "MemoryManager.h"
#include <cstring>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <sys/mman.h>
#include <unistd.h>

// Constructor
MemoryManager::MemoryManager(unsigned wordSize, std::function<int(int, void*)> allocator)
	: wordSize(wordSize), memorySize(0), memoryBlock(nullptr),
	  holeList(nullptr), allocatorFunc(allocator) {
}

// Destructor
MemoryManager::~MemoryManager() {
	shutdown();
}

// Initialize memory block
void MemoryManager::initialize(size_t sizeInWords) {
	// Clean up any existing memory
	shutdown();

	// Limit check
	if (sizeInWords > 65535) {
		sizeInWords = 65535;
	}

	memorySize = sizeInWords;
	size_t totalBytes = sizeInWords * wordSize;

	// EC: Use mmap instead of new
	// mmap allocates memory from the OS directly
	memoryBlock = mmap(nullptr,			// Let OS decide address
			   totalBytes,			// Size in Bytes
			   PROT_READ | PROT_WRITE,	// Read/write perms
			   MAP_PRIVATE | MAP_ANONYMOUS,	// Private, not file-backed
			   -1,				// No file descriptor
			   0);				// No offset

	if (memoryBlock == MAP_FAILED) {
		memoryBlock = nullptr;
		return;
	}

	// Initialize to zero (mmap usually does this with MAP_ANON, but for sanity)
	memset(memoryBlock, 0, totalBytes);

	// Create initial hole covering entire memory
	holeList = new Hole(0, sizeInWords);

}

// Shutdown and release memory
void MemoryManager::shutdown() {
	if (memoryBlock) {
		// EC: munmap
		munmap(memoryBlock, memorySize * wordSize);
		memoryBlock = nullptr;
    	}

    	clearHoleList();
    	allocatedBlocks.clear();
	memorySize = 0;
}

// Clear the hole list
void MemoryManager::clearHoleList() {
    	while (holeList) {
        	Hole* temp = holeList;
        	holeList = holeList->next;
        	delete temp;
    	}
}

// Get word size
unsigned MemoryManager::getWordSize() {
    	return wordSize;
}

// Get memory start address
void* MemoryManager::getMemoryStart() {
	return memoryBlock;
}

// Get memory limit in bytes
unsigned MemoryManager::getMemoryLimit() {
	return memorySize * wordSize;
}

void* MemoryManager::allocate(size_t sizeInBytes) {

	// Allocate memory
	if (!memoryBlock || sizeInBytes == 0) return nullptr;

	// Calculate size in words w ceil (round up)
	size_t sizeInWords = (sizeInBytes + wordSize - 1) / wordSize;

	// get the list for the allocator function
	uint16_t* list = static_cast<uint16_t*>(getList());
	if(!list) return nullptr;

	// call the allocator func to find a suitable hole
	int wordOffset = allocatorFunc(sizeInWords, list);

	// clean up the list
	delete[] list;

	if (wordOffset == -1) return nullptr;

	// Find the hole at the given offset
	Hole* current = holeList;
	Hole* prev = nullptr;
	while (current && current->offset != static_cast<size_t>(wordOffset)) {
		prev = current;
		current = current->next;
	}

	if (!current) return nullptr;

	// Calculate the return addr
	void* returnAddress = static_cast<char*>(memoryBlock) + (wordOffset * wordSize);

	// Update the Hole
	if (current->length == sizeInWords) {
		// Exact fit - remove the hole completely
		if (prev) {
			prev->next = current->next;
		} else {
			holeList = current->next;
		}
		delete current;
	} else {
		// Hole is bigger - shrink it
		current->offset += sizeInWords;
		current->length -= sizeInWords;
	}

	// Track allocation
	allocatedBlocks[returnAddress] = sizeInWords;

	return returnAddress;
}

void MemoryManager::free(void* address) {

	if (!address || !memoryBlock) return;

	// Look up the size of this allocation
	auto it = allocatedBlocks.find(address);
	if (it == allocatedBlocks.end()) return; // not valid allocation

	size_t sizeInWords = it->second;
	allocatedBlocks.erase(it); // Remove from tracking

	// Calculate the offset in words
	size_t byteOffset = static_cast<char*>(address) - static_cast<char*>(memoryBlock);
	size_t wordOffset = byteOffset / wordSize;

	// Insert the hole
	insertHole(wordOffset, sizeInWords);
}

void MemoryManager::setAllocator(std::function<int(int, void*)> allocator) {
    	allocatorFunc = allocator;
}

int MemoryManager::dumpMemoryMap(char* filename) {

	std::ofstream file(filename);
	if (!file.is_open()) return -1;

	Hole* current = holeList;
	bool first = true;

	while (current) {
		if (!first) {
			file << " - ";
		}
		file << "[" << current->offset << ", " << current->length << "]";
		first = false;
		current = current->next;
	}

	file.close();
    	return 0;
}

void* MemoryManager::getList() {

	// get list of holes
	if (!holeList) return nullptr;

	// Count holes
	int holeCount = 0;
	Hole* current = holeList;
	while (current) {
		holeCount++;
		current = current->next;
	}

	// Create the array: [count, offset1, length1, offset2, length2, ...]
	uint16_t* list = new uint16_t[1 + holeCount * 2];
	list[0] = holeCount;

	current = holeList;
	int index = 1;
	while (current) {
		list[index++] = current->offset;
		list[index++] = current->length;
		current = current->next;
	}

    	return list;
}

void* MemoryManager::getBitmap() {

	// Get Bitmap
	if (!memoryBlock || memorySize == 0) return nullptr;

	// Calculate bitmap size in Bytes (round up)
	size_t bitmapBytes = (memorySize + 7) / 8;

	// Allocate bitmap array (+2 for size header)
	uint8_t* bitmap = new uint8_t[bitmapBytes + 2];
	memset(bitmap, 0, bitmapBytes + 2);

	// Set size in first two bytes (little-endian)
	bitmap[0] = bitmapBytes & 0xFF;
	bitmap[1] = (bitmapBytes >> 8) & 0xFF;

	// Mark all words as allocared initially (1 = used)
	for (size_t i = 0; i < memorySize; i++) {
		size_t byteIndex = i / 8 + 2; // +2 for header
		size_t bitIndex = i % 8;
		bitmap[byteIndex] |= (1 << bitIndex);
	}

	// clear bits for holes (0 = free)
	Hole* current = holeList;
	while (current) {
		for (size_t i = 0; i < current->length; i++) {
			size_t wordIndex = current->offset + i;
			size_t byteIndex = wordIndex / 8 + 2;
			size_t bitIndex = wordIndex % 8;
			bitmap[byteIndex] &= ~(1 << bitIndex);
		}
		current = current->next;
	}

    	return bitmap;
}

// Helper functions
void MemoryManager::insertHole(size_t offset, size_t length) {

	// Insert hole in the list and matain sorted order by offset
	Hole* newHole = new Hole(offset, length);

	// If empty or new hole is head
	if (!holeList || offset < holeList->offset) {
		newHole->next = holeList;
		holeList = newHole;
	} else {
		// Find offset
		Hole* current = holeList;
		while (current-> next && current->next->offset < offset) {
			current = current->next;
		}
		newHole->next = current->next;
		current->next = newHole;
	}

	// After insert, check if we can clear space
	// check adjacent holes
	mergeAdjacentHoles();
}

void MemoryManager::mergeAdjacentHoles() {

	// Merge Adjacent Holes
	if (!holeList) return; // empty list

	Hole* current = holeList;
	while (current && current->next) {
		// Check if curr hole is adjacent
		if (current->offset + current->length == current->next->offset) {
			// MERGE
			Hole* toDelete = current->next;
			current->length += toDelete->length;
			current->next = toDelete->next;
			delete toDelete;
			// Don't advance curr, check again
			// in case theres more adjacent holes
		} else {
			current = current->next;
		}
	}
}

void MemoryManager::removeHole(size_t offset) {

	// Remove a hole from list (used in allocation)
	if (!holeList) return;

	// If its the first hole
	if (holeList->offset == offset) {
		Hole* toDelete = holeList;
		holeList = holeList->next;
		delete toDelete;
		return;
	}

	// Otherwise find the hole
	Hole* current = holeList;
	while (current->next && current->next->offset != offset) {
		current = current->next;
	}

	if (current->next) {
		Hole* toDelete = current->next;
		current->next = toDelete->next;
		delete toDelete;
	}
}

// Allocation algorithms
int bestFit(int sizeInWords, void* list) {

	uint16_t* holeList = static_cast<uint16_t*>(list);
	if (!holeList) return -1;

	uint16_t holeCount = holeList[0];
	int bestOffset = -1;
	int bestSize = INT32_MAX;

	for (uint16_t i = 0; i < holeCount; i++) {
		int offset = holeList[1 + i * 2];
		int length = holeList[2 + i * 2];

		if ( length >= sizeInWords && length < bestSize) {
			bestSize = length;
			bestOffset = offset;
		}
	}

	return bestOffset;
}

int worstFit(int sizeInWords, void* list) {
	uint16_t* holeList = static_cast<uint16_t*>(list);
	if(!holeList) return -1;

	uint16_t holeCount = holeList[0];
	int worstOffset = -1;
	int worstSize = -1;

	for (uint16_t i = 0; i < holeCount; i++) {
		int offset = holeList[1 + i * 2];
		int length = holeList[2 + i * 2];

		if (length >= sizeInWords && length > worstSize) {
			worstSize = length;
			worstOffset = offset;
		}
	}

	return worstOffset;
}
