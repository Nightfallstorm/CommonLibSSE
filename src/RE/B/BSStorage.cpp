#include "RE/B/BSStorage.h"

#include <cstring>

namespace RE
{
	BSStorageDefs::ErrorCode BSStorage::WriteString(const char* a_string, bool a_u16Length)
	{
		const std::size_t length = a_string ? std::strlen(a_string) : 0;

		const auto result = a_u16Length ? WriteValue(static_cast<std::uint16_t>(length)) : WriteValue(static_cast<std::uint32_t>(length));
		if (result != BSStorageDefs::ErrorCode::kSuccess) {
			return result;
		}
		return WriteBuffered(reinterpret_cast<const std::byte*>(a_string), length);
	}

	BSStorageDefs::ErrorCode BSStorage::WriteBuffered(const std::byte* a_data, std::size_t a_size)
	{
		if (a_size == 0) {
			return BSStorageDefs::ErrorCode::kSuccess;
		}
		if (!bWriteToBuffer || buffer == nullptr) {
			return Write(a_size, a_data);
		}

		const auto result = ReserveWriteBuffer(a_size);
		if (result == BSStorageDefs::ErrorCode::kSuccess) {
			std::memcpy(buffer->curPtr, a_data, a_size);
			buffer->curPtr = static_cast<std::byte*>(buffer->curPtr) + a_size;
		}
		return result;
	}

	BSStorageDefs::ErrorCode BSStorage::ReserveWriteBuffer(std::uint64_t a_numBytes)
	{
		using ErrorCode = BSStorageDefs::ErrorCode;

		// The unsigned wrap-around of the original is kept: free bytes = size - (curPtr - startPtr)
		const auto freeBytes = [this] {
			return static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(buffer->startPtr) - reinterpret_cast<std::uintptr_t>(buffer->curPtr)) + buffer->size;
		};

		auto result = ErrorCode::kSuccess;
		if (freeBytes() < a_numBytes) {
			if (buffer->curPtr != buffer->startPtr) {
				bWriteToBuffer = false;
				result = Write(
					static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(buffer->curPtr) - reinterpret_cast<std::uintptr_t>(buffer->startPtr)),
					static_cast<const std::byte*>(buffer->startPtr));
				bWriteToBuffer = true;
				buffer->curPtr = buffer->startPtr;
			}

			if (result == ErrorCode::kSuccess && freeBytes() < a_numBytes) {
				return ErrorCode::kFailure;
			}
		}
		return result;
	}
}
