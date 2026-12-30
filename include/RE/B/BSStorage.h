#pragma once

#include "RE/B/BSIntrusiveRefCounted.h"

namespace RE
{
	namespace BSStorageDefs
	{
		enum class ErrorCode
		{
			kSuccess = 0,
			kFailure = 1  // Only `ReserveWriteBuffer` is known to return it (the request is larger than the whole write buffer), other values exist
		};
		enum class SeekMode;
	}

	class BSStorage : public BSIntrusiveRefCounted
	{
	public:
		inline static constexpr auto RTTI = RTTI_BSStorage;
		inline static constexpr auto VTABLE = VTABLE_BSStorage;

		struct WriteBuffer
		{
		public:
			// members
			std::uint64_t size;      // 00
			void*         startPtr;  // 08
			void*         curPtr;    // 10
		};
		static_assert(sizeof(WriteBuffer) == 0x18);

		virtual ~BSStorage();  // 00

		// add
		virtual std::size_t              GetSize() const = 0;                                                       // 01
		virtual std::size_t              GetPosition() const = 0;                                                   // 02
		virtual BSStorageDefs::ErrorCode Seek(std::size_t a_offset, BSStorageDefs::SeekMode a_seekMode) const = 0;  // 03
		virtual BSStorageDefs::ErrorCode Read(std::size_t a_numBytes, std::byte* a_bytes) const = 0;                // 04
		virtual BSStorageDefs::ErrorCode Write(std::size_t a_numBytes, const std::byte* a_bytes) = 0;               // 05

		template <class T>
			requires(std::is_arithmetic_v<T> || std::is_enum_v<T>)
		BSStorageDefs::ErrorCode WriteValue(T a_value)
		{
			if (swapBytes) {
				using Bits = std::conditional_t<sizeof(T) == 1, std::uint8_t, std::conditional_t<sizeof(T) == 2, std::uint16_t, std::conditional_t<sizeof(T) == 4, std::uint32_t, std::uint64_t>>>;
				static_assert(sizeof(T) <= sizeof(std::uint64_t) && sizeof(T) == sizeof(Bits));
				a_value = std::bit_cast<T>(std::byteswap(std::bit_cast<Bits>(a_value)));
			}
			return WriteBuffered(reinterpret_cast<const std::byte*>(&a_value), sizeof(T));
		}

		// Reads through the virtual `Read` (a read is never buffered), then byte-swaps with `swapBytes`. `a_value` is only assigned when the read succeeds
		template <class T>
			requires(std::is_arithmetic_v<T> || std::is_enum_v<T>)
		BSStorageDefs::ErrorCode ReadValue(T& a_value) const
		{
			T          value{};
			const auto result = Read(sizeof(T), reinterpret_cast<std::byte*>(&value));
			if (result != BSStorageDefs::ErrorCode::kSuccess) {
				return result;
			}

			if (swapBytes) {
				using Bits = std::conditional_t<sizeof(T) == 1, std::uint8_t, std::conditional_t<sizeof(T) == 2, std::uint16_t, std::conditional_t<sizeof(T) == 4, std::uint32_t, std::uint64_t>>>;
				static_assert(sizeof(T) <= sizeof(std::uint64_t) && sizeof(T) == sizeof(Bits));
				value = std::bit_cast<T>(std::byteswap(std::bit_cast<Bits>(value)));
			}
			a_value = value;
			return result;
		}

		BSStorageDefs::ErrorCode WriteString(const char* a_string, bool a_u16Length);

		BSStorageDefs::ErrorCode WriteBuffered(const std::byte* a_data, std::size_t a_size);
		BSStorageDefs::ErrorCode ReserveWriteBuffer(std::uint64_t a_numBytes);

		// members
		bool         swapBytes;       // 0C
		bool         unk0D;           // 0D
		uint16_t     unk0E;           // 0E
		WriteBuffer* buffer;          // 10
		bool         bWriteToBuffer;  // 18
	};
	static_assert(sizeof(BSStorage) == 0x20);
}
