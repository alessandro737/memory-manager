# Memory Manager

A custom dynamic memory allocator implemented in C++ using low-level memory management.

## Features
- Best fit and worst fit allocation algorithms
- Free list implemented as a sorted linked list with automatic hole merging
- Bitmap representation of memory state
- Memory mapped allocation via mmap/munmap instead of new/delete
- Tracks allocations with offset/size mapping for safe deallocation

## Tech Stack
- C++17
- Linux (mmap, munmap)

## Building
```bash
make
```

## Usage
```cpp
MemoryManager mm(4, bestFit);
mm.initialize(1024);

void* ptr = mm.allocate(32);
mm.free(ptr);

mm.shutdown();
```