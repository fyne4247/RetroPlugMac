#pragma once

#include "variant_function.h"
#include <new>
#include <vector>

namespace micromsg {
	class VariantFunctionFactory {
		// Preallocate storage, then construct each callback with its actual
		// signature. Different std::function specializations are distinct types.
		using Storage = FunctionWrapper<void()>;
		struct Slot {
			alignas(Storage) unsigned char bytes[sizeof(Storage)];
			FunctionWrapperBase* active = nullptr;

			void reset() {
				if (active) active->~FunctionWrapperBase();
				active = nullptr;
			}

			~Slot() { reset(); }
		};

		std::unique_ptr<Slot[]> _data;
		std::vector<size_t> _scratch;

	public:
		void init(size_t size) {
			_data = std::make_unique<Slot[]>(size);
			_scratch.clear();
			_scratch.reserve(size);
			for (size_t i = 0; i < size; ++i) _scratch.push_back(i);
		}

		template <typename T>
		VariantFunction alloc(std::function<T>&& f) {
			using Callback = FunctionWrapper<T>;
			static_assert(sizeof(Callback) <= sizeof(Storage));
			static_assert(alignof(Callback) <= alignof(Storage));
			assert(!_scratch.empty());
			const size_t index = _scratch.back();
			_scratch.pop_back();
			Slot& slot = _data[index];
			auto* callback = new (slot.bytes) Callback(std::move(f));
			callback->slot = index;
			slot.active = callback;
			return VariantFunction(callback);
		}

		void free(VariantFunction& f) {
			const size_t index = f.take()->slot;
			_data[index].reset();
			_scratch.push_back(index);
		}
	};
}
