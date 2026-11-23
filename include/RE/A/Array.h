#pragma once

#include "RE/B/BSAtomic.h"
#include "RE/B/BSIntrusiveRefCounted.h"
#include "RE/T/TypeInfo.h"
#include "RE/V/Variable.h"

namespace RE {
	class SaveStorageWrapper;
}

namespace RE
{
	namespace BSScript
	{
		class Array : public BSIntrusiveRefCounted
		{
		public:
			using value_type = Variable;
			using size_type = std::uint32_t;
			using difference_type = std::int32_t;
			using reference = value_type&;
			using const_reference = const value_type&;
			using pointer = value_type*;
			using const_pointer = const value_type*;
			using iterator = value_type*;
			using const_iterator = const value_type*;
			using reverse_iterator = std::reverse_iterator<iterator>;
			using const_reverse_iterator = std::reverse_iterator<const_iterator>;

			explicit Array(TypeInfo& a_typeInfo, uint32_t a_size);

			~Array();

			// Allocates the array and its a_count trailing Variables from the game heap
			[[nodiscard]] static void* operator new(std::size_t a_size, std::size_t a_count)
			{
				const auto mem = RE::malloc(a_size + sizeof(Variable) * a_count);
				if (!mem) {
					stl::report_and_fail("out of memory"sv);
				}
				return mem;
			}

			[[nodiscard]] reference operator[](size_type a_pos);

			[[nodiscard]] const_reference operator[](size_type a_pos) const;

			[[nodiscard]] reference front();

			[[nodiscard]] const_reference front() const;

			[[nodiscard]] reference back();

			[[nodiscard]] const_reference back() const;

			[[nodiscard]] pointer data() noexcept;

			[[nodiscard]] const_pointer data() const noexcept;

			[[nodiscard]] iterator begin() noexcept;

			[[nodiscard]] const_iterator begin() const noexcept;

			[[nodiscard]] const_iterator cbegin() const noexcept;

			[[nodiscard]] iterator end() noexcept;

			[[nodiscard]] const_iterator end() const noexcept;

			[[nodiscard]] const_iterator cend() const noexcept;

			[[nodiscard]] reverse_iterator rbegin() noexcept;

			[[nodiscard]] const_reverse_iterator rbegin() const noexcept;

			[[nodiscard]] const_reverse_iterator crbegin() const noexcept;

			[[nodiscard]] reverse_iterator rend() noexcept;

			[[nodiscard]] const_reverse_iterator rend() const noexcept;

			[[nodiscard]] const_reverse_iterator crend() const noexcept;

			[[nodiscard]] bool empty() const noexcept;

			[[nodiscard]] size_type size() const noexcept;

			[[nodiscard]] size_type max_size() const noexcept;

			[[nodiscard]] TypeInfo& type_info();

			[[nodiscard]] const TypeInfo& type_info() const;

			[[nodiscard]] TypeInfo::RawType type() const;

			BSSpinLock& getLock() const
			{
				return _lock;
			}

			// sub_141242060 - registers an array's strings: the element class name (class-typed arrays) and every element's strings
			void SaveStrings(IVMSaveLoadInterface* a_saveInterface) const;

			// sub_14126b8b0 body - writes one array record: save id then body; a null array gets the null record
			// sub_14126b8b0 body + sub_141242130 - writes one array record: save id then its elements; a null array gets the null record
			bool SaveToStorage(SaveStorageWrapper* a_wrapper, IVMSaveLoadInterface* a_saveLoadInterface, IVirtualMachine* a_vm);

			// sub_141242210 - Array::Load: fills the elements of an array that already has its saved length. A null array consumes nothing
			bool LoadFromStorage(LoadStorageWrapper* a_storage, IVMSaveLoadInterface* a_saveLoadInterface, IVirtualMachine* a_vm, bool* a_bArrayOk);


		private:
			static inline constexpr size_type MAX_SIZE = 128;

			// members
			[[maybe_unused]] std::uint32_t _pad04;       // 04
			TypeInfo                       _elementType; // 08
			std::uint32_t                  _size;        // 10
			mutable BSSpinLock             _lock{};      // 14
			Variable                       _data[0];     // 20 - Size varies by array size
		};

		static_assert(sizeof(Array) == 0x20); // Can be larger depending on array size
	}
}