#include "RE/I/IVMSaveLoadInterface.h"

#include "RE/M/MemoryManager.h"
#include "RE/S/ScrapHeap.h"

namespace RE
{
	namespace BSScript
	{
		ReadableTypeInfo* ReadableTypeInfo::Create()
		{
			auto* heap = MemoryManager::GetSingleton()->GetThreadScrapHeap();
			auto* block = static_cast<std::byte*>(heap->Allocate(sizeof(ScrapHeap*) + sizeof(ReadableTypeInfo), 8));
			if (!block) {
				return nullptr;
			}

			*reinterpret_cast<ScrapHeap**>(block) = heap;
			return std::construct_at(reinterpret_cast<ReadableTypeInfo*>(block + sizeof(ScrapHeap*)));
		}

		void ReadableTypeInfo::operator delete(void* a_ptr) noexcept
		{
			auto* block = static_cast<std::byte*>(a_ptr) - sizeof(ScrapHeap*);
			(*reinterpret_cast<ScrapHeap**>(block))->Deallocate(block);
		}
	}
}
