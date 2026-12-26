#ifndef _CRY_ARRAY_H_
#define _CRY_ARRAY_H_
#pragma once

#include <algorithm>
#include <bit>
#include <climits>
#include <memory>
#include <new>
#include "CryPodArray.h"

//---------------------------------------------------------------------------
// Very simple array class, suitable as universal class for array access, 
// that any array class to quickly convert to, regardless of storage scheme.
// Simply contains a pointer and count, does not manage storage.

template<class T>
struct Array
{
	// Construction.

	inline Array()
		: m_nCount(0), m_aElems()
	{}
	inline Array(size_t count, T* elems)
		: m_nCount(count), m_aElems(elems)
	{}

	// Base storage.
	typedef T						value_type;
	typedef T*					iterator;
	typedef const T*		const_iterator;

	// Accessors.
	inline size_t size() const			{ return m_nCount; }
	inline bool empty() const				{ return m_nCount == 0; }
	inline size_t capacity() const	{ return m_nCount; }

	inline T* begin()								{ return m_aElems; }
	inline const T* begin() const		{ return m_aElems; }

	inline T* end()									{ return begin()+size(); }
	inline const T* end() const			{ return begin()+size(); }

	inline T const& operator [] (int i) const
	{
		assert(i >= 0 && i < (int)size());
		return begin()[i];
	}
	inline T& operator [] (int i)
	{
		assert(i >= 0 && i < (int)size());
		return begin()[i];
	}

protected:
	size_t		m_nCount;
	T*				m_aElems;
};

//---------------------------------------------------------------------------
// Allocation functors.
struct FModuleAlloc
{
	static void* Alloc( void* oldptr, size_t oldsize, size_t newsize )	{ return ModuleAlloc( oldptr, newsize ); }
};

struct FSafeModuleAlloc
{
	static void* Alloc( void* oldptr, size_t oldsize, size_t newsize ) { return SafeAlloc( ModuleAlloc, oldptr, newsize ); }
};

//---------------------------------------------------------------------------
// Dynamically growable array container.
// Size and capacity are stored at front of allocated memory, 
// so size of empty array is just a pointer.
// Assumes T is movable.

template<class T, class A = FModuleAlloc>
struct DynArray
{
	// Base storage.
	typedef DynArray<T,A> self_type;
	typedef T						value_type;
	typedef T*					iterator;
	typedef const T*		const_iterator;
	typedef int					size_type;
	typedef T&					reference_type;
	typedef const T&		const_reference_type;

	// Construction.
	inline DynArray()
		: m_aElems(null())
	{}
	inline DynArray(self_type const& a)
		: m_aElems(null())
	{
		resize_raw(a.size());
		init(begin(), end(), a.begin());
	}
	
	self_type& operator=(self_type const& a)
	{
		if (&a != this)
		{
			if (size() != a.size())
			{
				destroy(begin(), end());
				resize_raw(a.size());
				init(begin(), end(), a.begin());
			}
			else
			{
				copy(begin(), end(), a.begin());
			}
		}
		return *this;
	}
	inline ~DynArray()
	{
		clear();
	}

	// Conversion.
	operator Array<T>()											{ return Array<T>( size(), begin() ); }

	// Accessors.
	inline bool empty() const								{ return size() == 0; }
	inline size_type size() const						{ return header()->nSize; }
	inline size_type capacity() const				{ return header()->nCapacity; }

	inline T* begin()												{ return m_aElems; }
	inline const T* begin() const						{ return m_aElems; }

	inline value_type front()								{ return *m_aElems; }
	inline const value_type front() const		{ return *m_aElems; }

	inline T* end()													{ return begin()+size(); }
	inline const T* end() const							{ return begin()+size(); }

	inline reference_type back()							{ return *(begin()+(size()-1)); }
	inline const_reference_type back() const	{ return *(begin()+(size()-1)); }

	inline T const& operator [] (int i) const
	{
		assert(i >= 0 && i < (int)size());
		return begin()[i];
	}
	inline T& operator [] (int i)
	{
		assert(i >= 0 && i < (int) size());
		return begin()[i];
	}

	// Mutators.

	void resize(size_type nCount)
	{
		if (nCount < 0)
			throw std::bad_array_new_length();
		const auto nOld = size();
		if (nCount < nOld)
			destroy(begin()+nCount, end());
		resize_raw(nCount);
		if (nCount > nOld)
			init(begin()+nOld, end());
	}

	void resize(size_type nCount, const T& value)
	{
		if (nCount < 0)
			throw std::bad_array_new_length();
		const auto nOld = size();
		if (nCount < nOld)
			destroy(begin()+nCount, end());
		resize_raw(nCount);
		if (nCount > nOld)
			init(begin()+nOld, end(), value);
	}

	void reserve(size_type nCount)
	{
		if (nCount > capacity())
			resize_raw(size(), nCount);
	}

	iterator insert(iterator at)
	{
		iterator it = insert_raw(at);
		return new(it) T;
	}
	iterator insert(iterator at, T const& val)
	{
		iterator it = insert_raw(at);
		return new(it) T(val);
	}

	inline iterator push_back()									
	{ 
		grow_one();
		return new(end()-1) T;
	}
	inline iterator push_back(T const& val)
	{ 
		grow_one();
		return new(end()-1) T(val);
	}
	inline void pop_back()
	{
		if (!empty())
		{
			erase( size()-1 );
		}
	}

	iterator erase(iterator first, iterator final)
	{
		int pos = first-begin();
		int count = final-first;

		// Destroy, then delete elems.
		destroy(first, final);
		move(first, end() - count, final);

		// Resize mem.
		resize_raw(size() - count);
		return begin()+pos;
	}

	iterator erase(iterator it)
	{
		return erase(it, it+1);
	}

	int erase(int i)
	{
		assert(i >= 0 && i < size());
		erase(begin() + i);
		return i-1;
	}

	int erase( T const& val )
	{
		int count = 0;
		for (iterator it = end()-1; it >= begin(); --it)
		{
			if (*it == val)
			{
				it = erase(it, it+1);
				count++;
			}
		}
		return count;
	}

	void clear()
	{
		if (capacity())
		{
			destroy(begin(), end());
			A::Alloc(header(), get_alloc_size(), 0);
			m_aElems = null();
		}
	}

	void swap( DynArray& other )
	{
		std::swap(m_aElems, other.m_aElems);
	}

  size_t get_alloc_size()
  {
    return capacity() ? (sizeof(Header) + capacity()*sizeof(T)) : 0;
  }

protected:

	T*				m_aElems;

  struct Header
  {
    size_type	nCapacity, nSize;
  };

	static T* null()
	{
		static Header empty = {0,0};
		return (T*)(&empty+1);
	}

	inline Header* header()
	{
		assert(m_aElems);
		return ((Header*)m_aElems)-1;
	}
	inline Header const* header() const
	{
		assert(m_aElems);
		return ((Header*)m_aElems)-1;
	}

	inline void* mem()
	{
		return capacity() ? header() : 0;
	}

	void grow_one()
	{
		if (size() == INT_MAX)
			throw std::bad_array_new_length();
		resize_raw(size() + 1);
	}

	void resize_raw(size_type nCount)
	{
		// Set new size, and automatically determine allocation count.
		if (capacity() == 0)
			// If first allocation, allocate exact size.
			resize_raw(nCount, nCount);
		else if (nCount > capacity())
		{
			// Grow if needed, to next power-of-two.
			const auto capacityHint = std::bit_ceil(static_cast<unsigned>((std::max)(4, nCount)));
			resize_raw(nCount, capacityHint > INT_MAX ? nCount : static_cast<size_type>(capacityHint));
		}
		else
		{
			header()->nSize = nCount;
		}
	}

	void resize_raw(size_type nCount, size_type nAlloc)
	{
		// Set new size and allocation count.
		assert(nCount <= nAlloc);
		if (nAlloc != capacity())
		{
			if (nAlloc == 0)
			{
				A::Alloc(mem(), get_alloc_size(), 0);
				m_aElems = null();
			}
			else
			{
				if (static_cast<size_t>(nAlloc) > (SIZE_MAX - sizeof(Header)) / sizeof(T))
					throw std::bad_array_new_length();
				const size_t nSize = sizeof(Header) + nAlloc * sizeof(T);
				void* newMem = A::Alloc(mem(), get_alloc_size(), nSize);
				if (!newMem)
					throw std::bad_alloc();
				Header* head = (Header*)newMem;
				head->nCapacity = nAlloc;
				m_aElems = (T*)(head+1);
			}
		}
		if (nAlloc > 0)
			header()->nSize = nCount;
	}

	iterator insert_raw(iterator at)
	{
		int pos = at-begin();

		// Realloc, then move elements.
		grow_one();
		move(begin()+pos+1, end(), begin()+pos);
		return begin()+pos;
	}

	void set_size(size_type nCount)
	{
		assert(nCount <= capacity());
		header()->nSize = nCount;
	}

	// Init a range of raw elements to default or copied values.
	static inline void init(T* first, T* final)
	{
		for (; first < final; first++)
			new(first) T;
	}

	static inline void init(T* first, T* final, T const& val)
	{
		for (; first < final; first++)
			new(first) T(val);
	}

	static inline void init(T* first, T* final, T const* src)
	{
		for (; first < final; first++)
			new(first) T(*src++);
	}

	// Copy values to a range of existing elements.
	static inline void copy(T* first, T* final, T const& val)
	{
		for (; first < final; first++)
			*first = val;
	}

	static inline void copy(T* first, T* final, T const* src)
	{
		for (; first < final; first++)
			*first = *src++;
	}

	// Move a range of move-invariant elements.
	static inline void move(T* first, T* final, T const* src)
	{
		memmove(first, src, (size_t)final-(size_t)first);
	}

	// Destroy a range of existing elements.
	static inline void destroy(T* first, T* final)
	{
		for (; first < final; first++)
			first->~T();
	}
  friend struct FModuleAlloc16;
};

// The element data follows a DynArray header. Preserve the original
// allocation pointer and padding before that header for cross-module frees.
struct FModuleAlloc16
{
	static void* Alloc(void* oldptr, size_t oldsize, size_t newsize)
	{
		using Header = DynArray<char>::Header;
		static_assert(2 * sizeof(Header) == 16);

		void* original = nullptr;
		if (oldptr)
		{
			auto* aligned = static_cast<unsigned char*>(oldptr) - sizeof(Header);
			original = reinterpret_cast<void**>(aligned)[-1];
		}
		if (!newsize)
			return ModuleAlloc(original, 0);

		constexpr size_t overhead = sizeof(void*) + 15 + sizeof(Header);
		if (newsize > SIZE_MAX - overhead)
			throw std::bad_alloc();
		auto* allocation = static_cast<unsigned char*>(ModuleAlloc(nullptr, newsize + overhead));
		if (!allocation)
			throw std::bad_alloc();

		void* aligned = allocation + sizeof(void*);
		size_t space = newsize + overhead - sizeof(void*);
		// overhead reserves enough slack for any starting address.
		std::align(16, newsize + sizeof(Header), aligned, space);
		static_cast<void**>(aligned)[-1] = allocation;
		auto* header = static_cast<unsigned char*>(aligned) + sizeof(Header);
		if (oldptr)
		{
			memcpy(header, oldptr, (std::min)(oldsize, newsize));
			ModuleAlloc(original, 0);
		}
		return header;
	}
};


template<class T>
struct DynArray16 : public DynArray<T, FModuleAlloc16>
{
};

// Convenient iteration macros
#define for_array(i, arr)									for (uint i = 0; i < arr.size(); i++)
#define for_array_ptr(TYPE, p, arr)				for (TYPE* p = (arr).begin(); p != (arr).end(); ++p)
#define for_all(cont)											for_array (_i, cont) cont[_i]
#define if_pointer(pointer)								if (pointer) (pointer)
#define for_all_pointer(array, pointer)		for_array (_i, array) if_pointer (array[_i].pointer)


#endif
