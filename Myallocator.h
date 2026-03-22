#pragma once
#include<mutex>

template <int __inst>
class __malloc_alloc_template
{
private:

	static void (*__malloc_alloc_oom_handler)();

	static void* _S_oom_malloc(size_t __n)
	{
		void (*__my_malloc_handler)();
		void* __result;

		for (;;) {
			__my_malloc_handler = __malloc_alloc_oom_handler;
			if (0 == __my_malloc_handler) { throw "allocator is fail"; }
			(*__my_malloc_handler)();
			__result = malloc(__n);
			if (__result) return(__result);
		}
	
	}


	static void* _S_oom_realloc(void* __p, size_t __n)
	{
		void (*__my_malloc_handler)();
		void* __result;

		for (;;) {
			__my_malloc_handler = __malloc_alloc_oom_handler;
			if (0 == __my_malloc_handler) { throw "allocator is fail"; }
			(*__my_malloc_handler)();
			__result = realloc(__p, __n);
			if (__result) return(__result);
		}
	}

public:
	static void* allocate(size_t __n)
	{
		void* __result = malloc(__n);
		if (0 == __result) __result = _S_oom_malloc(__n);
		return __result;
	}

	static void deallocate(void* __p, size_t /* __n */)
	{
		free(__p);
	}

	static void* reallocate(void* __p, size_t /* old_sz */, size_t __new_sz)
	{
		void* __result = realloc(__p, __new_sz);
		if (0 == __result) __result = _S_oom_realloc(__p, __new_sz);
		return __result;
	}

	static void (*__set_malloc_handler(void (*__f)()))()
	{
		void (*__old)() = __malloc_alloc_oom_handler;
		__malloc_alloc_oom_handler = __f;
		return(__old);
	}


};
template<>
void (*__malloc_alloc_template<0>::__malloc_alloc_oom_handler)() = nullptr;


template<typename T>
class Myallocator
{
private:
	enum {_ALIGN=8};
	enum {_MAX_BYTES=128};
	enum { _NFREELISTS = 16 };
	static size_t _S_round_up(size_t __bytes)
	{
		return (__bytes + (size_t)_ALIGN - 1) & ~((size_t)_ALIGN - 1);
	}
	static size_t _S_freelist_index(size_t __bytes)
	{
		return ((__bytes + (size_t)_ALIGN - 1) / (size_t)_ALIGN - 1);
	}
	static char* _S_start_free;
	static char* _S_end_free;
	static size_t _S_heap_size;

	union _Obj {
		union _Obj* _M_free_list_link;
		char _M_client_data[1];    
	};

	static _Obj* volatile _S_free_list[_NFREELISTS];

	static std::mutex mtx;

public:
	using value_type = T;
	constexpr Myallocator() noexcept {}

	constexpr Myallocator(const Myallocator&) noexcept = default;
	template <class _Other>
	constexpr Myallocator(const Myallocator<_Other>&) noexcept {}

	static T* allocate(size_t __size) 
	{
		size_t __n = __size * sizeof(T);//vector传入的参数是元素个数而不是申请空间大小
		void* ret = nullptr;
		if (__n > (size_t)_MAX_BYTES)
		{
			ret = __malloc_alloc_template<0>::allocate(__n);		
		}
		else
		{
			_Obj* volatile* __my_free_list = _S_free_list + _S_freelist_index(__n);
						std::lock_guard<std::mutex>guard(mtx);//包裹公共资源
						_Obj* volatile __result =*__my_free_list;
			if (__result == nullptr)
			{
				ret = _S_refill(_S_round_up(__n));//给申请的内存取整
			}
			else
			{
				*__my_free_list =__result->_M_free_list_link;
				ret = __result;
			}
		
		}
	return (T*)ret;
	}
	static void* _S_refill(size_t __n)//chunk块耗尽时调用，负责分割chunk为chunk块
	{
		int __nobj = 20;
		char* __chunk = _S_chunk_alloc(__n,__nobj);
		_Obj* volatile* __my_free_list;
		_Obj* _current;
		_Obj* _result;
		_Obj* _next;//使用next接收，避免频繁的转类型（obj*）
		int _i;//for外声明，兼容c++98（for（）里的变量不是作用于循环体）
		if (__nobj == 1)
		{
			return __chunk;
		}
		__my_free_list = _S_free_list + _S_freelist_index(__n);
		_result =(_Obj*) __chunk;
		*__my_free_list = _next = (_Obj*)(__chunk+__n);
		for (_i=1;;_i++)//循环19次或__nobj-1次
		{
			_current = _next;
			if (_i == __nobj - 1)
			{
				_current->_M_free_list_link= nullptr;
				break;
			}
			else
			{
				_next = (_Obj*)((char*)_next + __n);
				  _current->_M_free_list_link=_next;
				 
			}
		}
		return _result;

	}

	//负责开辟chunk和分割chunk
	static char* _S_chunk_alloc(size_t __size,int& __nobj)//这里的size已经取整,nobj引用，可以根据情况修改nobj本身的大小
	{
		char* __result;
		size_t _total_bytes = __size * __nobj;
		size_t _bytes_left = _S_end_free - _S_start_free;
		if (_bytes_left >= _total_bytes)
		{
			__result = _S_start_free;
			_S_start_free = _S_start_free + _total_bytes;
			return __result;
		}
		else if (_bytes_left>=__size)
		{
			__nobj = (int)(_bytes_left / __size);
			__result = _S_start_free;
			_total_bytes = __nobj * __size;
			_S_start_free = _S_start_free + _total_bytes;
			return __result;
		}
		else
		{
			size_t _bytes_to_get = 2 * _total_bytes + _S_round_up(_S_heap_size >> 4);
			if (_bytes_left>0)
			{
				_Obj* volatile* __my_free_list = _S_free_list + _S_freelist_index(_bytes_left);
				((_Obj*)_S_start_free)->_M_free_list_link = *__my_free_list;
				*__my_free_list = (_Obj*)_S_start_free;
				
			}
			_S_start_free = (char*)malloc(_bytes_to_get);
			if (_S_start_free==nullptr)
			{
				size_t _i;
				_Obj* volatile*__my_free_list;
				_Obj* _p;
				for (_i = __size; _i <= (size_t)_MAX_BYTES; _i += (size_t)_ALIGN)//从size开始遍历是预防当前的桶就是最大规格的，直接从size的后一位开始会越界
				{
					__my_free_list = _S_free_list + _S_freelist_index(_i) ;
						_p = *__my_free_list;
						if (_p != nullptr)
						{
							*__my_free_list = _p->_M_free_list_link;
							_S_start_free = (char*)_p;
							_S_end_free = _S_start_free + _i;

							return _S_chunk_alloc(__size, __nobj);
						}
				}
				//所有的更大规格桶里都没chunk块了
				_S_end_free = nullptr;
				_S_start_free = (char*)__malloc_alloc_template<0>::allocate(_bytes_to_get);//调用回调函数，最后尝试申请内存

			}
		//内存开辟成功
			_S_heap_size += _bytes_to_get;
			_S_end_free = _S_start_free + _bytes_to_get;//复用
			return _S_chunk_alloc(__size, __nobj);
		}
	
	}
	static void  deallocate(void* _p, size_t _size)
	{
		size_t _n = _size * sizeof(T);
		if (_n>(size_t)_MAX_BYTES)
		{
			__malloc_alloc_template<0>::deallocate(_p,_n);
		}
		else
		{
			_Obj* volatile* __my_free_list= _S_free_list+_S_freelist_index(_n);//定位到桶
			_Obj* _q = (_Obj*)_p;//避免频繁转类型
			std::lock_guard<std::mutex>guard(mtx);
			_q->_M_free_list_link = *__my_free_list;
			*__my_free_list = _q;

		}
	}
	void  construct(T *_p,const T&_val)
	{
		new(_p) T(_val);
	}
	void  destroy(T*_P)
	{
		_P->~T();
	}
	void* reallocate(void*_p,size_t _old_num,size_t _new_num)//标准库一般无此接口——破坏分离构造和开辟空间的模式
	{
		size_t _old = _old_num * sizeof(T);
		size_t _new = _new_num * sizeof(T);
		void* _result;
		size_t copy_size;
		if (_old > (size_t)_MAX_BYTES)
		{
			return realloc(_p,_new);
		}
		if (_S_round_up(_old) == _S_round_up(_new))
		{
			return _p;
		}
	 copy_size = _old > _new ? _new : _old;
		_result = allocate(_new);
		memcpy(_result,_p, copy_size);
		deallocate(_p,_old);
		return _result;
	}

};
template<class T>
char* Myallocator<T>::_S_start_free =nullptr;

template<class T>
char* Myallocator<T>::_S_end_free=nullptr;

template<class T>
size_t Myallocator<T>::_S_heap_size=0;

template<class T>
std::mutex  Myallocator<T>::mtx;

 template<class T>
typename  Myallocator<T>::_Obj* volatile  Myallocator<T>::_S_free_list[_NFREELISTS] = {nullptr,nullptr ,nullptr ,nullptr ,nullptr ,nullptr ,nullptr ,nullptr ,nullptr ,nullptr ,nullptr ,nullptr ,nullptr ,nullptr ,nullptr ,nullptr };