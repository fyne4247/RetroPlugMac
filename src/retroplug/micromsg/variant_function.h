#pragma once

#include <cassert>
#include <functional>
#include <memory>
#include "platform.h"

// TODO: Look at replacing this with std::variant/std::function/std::visit

namespace micromsg {
	class FunctionWrapperBase {
	public:
		size_t slot = 0;
		virtual ~FunctionWrapperBase() = default;
	};

	template <class T>
	class FunctionWrapper : public FunctionWrapperBase {
	public:
		std::function<T> func;

		explicit FunctionWrapper(std::function<T> f) : func(std::move(f)) {}
	};

	class VariantFunction {
	private:
		FunctionWrapperBase* _func = nullptr;

	public:
		VariantFunction() {}

		template <typename T> 
		VariantFunction(FunctionWrapper<T>* func) : _func(func) {}

		VariantFunction(VariantFunction&& other) noexcept {
			_func = other._func;
			other._func = nullptr;
		}

		bool isValid() const { return _func != nullptr; }

		template <typename T>
		void set(FunctionWrapper<T>* func) {
			_func = func;
		}

		FunctionWrapperBase* getRaw() {
			return _func;
		}

		FunctionWrapperBase* take() {
			FunctionWrapperBase* t = _func;
			_func = nullptr;
			return t;
		}

		template <class T>
		FunctionWrapper<T>* get() const {
			assert(_func != nullptr);
#ifdef RTTI_ENABLED
			//assert(dynamic_cast<FunctionWrapper<T>*>(_func));
#endif
			return static_cast<FunctionWrapper<T>*>(_func);
		}

		VariantFunction& operator=(VariantFunction&& other) {
			_func = other._func;
			other._func = nullptr;
			return *this;
		}
	};
}

