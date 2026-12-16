#pragma once

#include <cstddef>
#include "atomicrefcount.h"
#include "types.h"

namespace micromsg {
	struct alignas(std::max_align_t) ControlBlock {
		AtomicRefCount refCount;
		DataQueue* queue;
		size_t elementCount;
		void (*destructor)(void*, size_t);
	};
}
