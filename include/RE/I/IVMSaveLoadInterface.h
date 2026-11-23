#pragma once
#include "RE/C/CodeTasklet.h"
#include "RE/L/LoadStorageWrapper.h"
#include "RE/O/Object.h"
#include "RE/S/SaveFileHandleReaderWriter.h"
#include "RE/S/SaveStorageWrapper.h"

namespace RE
{
	class ScrapHeap;

	namespace BSScript
	{
		enum class StringIndexSize
		{
			kSmall,
			kLarge
		};

		// a scrap-heap chunked FIFO: chunks of N elements followed by a next link (WritableStringArray: 32 BSFixedString; StringPageQueue: 1 StringPage)
		template <class T, std::size_t N>
		struct ScrapChunkQueue
		{
			struct Chunk
			{
				T      items[N]; // 00
				Chunk* next;     // N * sizeof(T)
			};

			ScrapHeap*    heap;          // 00
			Chunk*        firstChunk;    // 08
			Chunk**       lastChunkLink; // 10 - init &firstChunk
			Chunk*        lastChunk;     // 18
			Chunk*        freeList;      // 20
			T*            writePos;      // 28
			T*            readPos;       // 30
			std::uint32_t count;         // 38
			std::uint32_t pad3C;         // 3C

			// WritableStringArray::sub_1403ad0a0 - reserves the next BSFixedString slot at the back of the chunked queue
			T* AllocateSlot()
			{
				Chunk* last = lastChunk;
				if (last == nullptr || writePos == last->items + std::size(last->items)) {
					// no chunk yet, or the last chunk is full
					Chunk* chunk = freeList;
					if (chunk == nullptr) {
						chunk = static_cast<Chunk*>(heap->Allocate(sizeof(Chunk), 8));
					} else {
						freeList = chunk->next;
					}

					if (chunk != nullptr) {
						chunk->next = nullptr;
						*lastChunkLink = chunk;
						lastChunkLink = &chunk->next;
					}

					const bool hadReader = readPos != nullptr;
					lastChunk = chunk;
					writePos = chunk->items; // strings start at offset 0
					if (!hadReader) {
						readPos = chunk->items;
					}
				}

				T* slot = writePos;
				++count;
				writePos = slot + 1;
				return slot;
			}

			// TODO: Move to cpp
			// WritableStringArray::sub_1408e97a0 - destructor of the chunked string queue (chunk = 32 BSFixedString + next link)
			void Clear()
			{
				const auto freeChunk = [&](Chunk* a_chunk) {
					heap->Deallocate(a_chunk);
				};

				const auto resetToEmpty = [&] {
					writePos = nullptr;
					readPos = nullptr;
					lastChunkLink = &firstChunk;
					lastChunk = nullptr;
				};

				// Release every string still queued, freeing head chunks as they are used up
				while (count != 0) {
					std::destroy_at(readPos); // BSFixedString::Release_140C28D40
					++readPos;

					Chunk* head = firstChunk;
					if (readPos >= head->items + std::size(head->items)) {
						// head chunk exhausted
						Chunk* next = head->next;
						if (head != lastChunk) {
							readPos = reinterpret_cast<T*>(next);
						} else {
							resetToEmpty(); // that was the only chunk
						}
						freeChunk(head);
						firstChunk = next;
					}
					--count;
				}

				// Free whatever chunks remain (partially used or never used)
				while (firstChunk != nullptr) {
					Chunk* head = firstChunk;
					Chunk* next = head->next;
					if (head != lastChunk) {
						readPos = reinterpret_cast<T*>(next);
					} else {
						resetToEmpty();
					}
					freeChunk(head);
					firstChunk = next;
				}

				resetToEmpty();

				// Spare chunks
				while (freeList != nullptr) {
					Chunk* chunk = freeList;
					Chunk* next = chunk->next;
					freeChunk(chunk);
					freeList = next;
				}
			}
		};

		struct StringPage
		{
			char  chars[0x1000]; // 0000
			char* cursor;        // 1000 - next free byte, set by ReadableStringTable::Init
			char* limit;         // 1008 - end of chars
		};

		static_assert(sizeof(StringPage) == 0x1010);

		using StringPageQueue = ScrapChunkQueue<StringPage, 1>;
		static_assert(sizeof(StringPageQueue) == 0x40);

		class ReadableStringTable
		{
		public:
			class StringEntry
			{
			public:
				// members
				const char*   originalData;    // 00 - points into a StringPage; the shared empty literal when the length is 0; null if the read failed
				BSFixedString convertedString; // 08 - empty after Init; filled lazily by the index accessor (unseen)
			};

			static_assert(sizeof(StringEntry) == 0x10);

			// original code, called through CALL for now
			void Clear()
			{
				if (auto* stringEntries = std::exchange(entries, nullptr)) {
					auto* block = reinterpret_cast<std::byte*>(stringEntries) - sizeof(ScrapHeap*); // the ScrapHeap* in front of the array
					std::destroy_at(stringEntries);                                                 // sub_1409360f0 - releases every entry's string, frees the array data
					(*reinterpret_cast<ScrapHeap**>(block))->Deallocate(block);                     // heap read after the destroy, as in the original
				}

				if (auto* stringPages = std::exchange(pages, nullptr)) {
					stringPages->Clear();  // sub_140936680
					RE::free(stringPages); // NiMemFree_14134a498
				}
			}

			StringPageQueue* GetOrCreatePages()
			{
				if (pages != nullptr) {
					return pages;
				}

				auto* queue = static_cast<StringPageQueue*>(RE::malloc(sizeof(StringPageQueue))); // MemoryManager::Allocate(0x40, 0, false), freed by Clear with NiMemFree
				if (queue) {
					queue->heap = MemoryManager::GetSingleton()->GetThreadScrapHeap();
					queue->firstChunk = nullptr;
					queue->lastChunkLink = &queue->firstChunk;
					std::memset(&queue->lastChunk, 0, 0x24); // lastChunk .. count; pad3C is left untouched
				}
				pages = queue; // original: also destroyed a previous queue here, unreachable behind the early return
				return pages;
			}

			BSScrapArray<StringEntry>* GetOrCreateEntries()
			{
				using EntryArray = BSScrapArray<StringEntry>;

				if (entries != nullptr) {
					return entries;
				}

				auto* heap = MemoryManager::GetSingleton()->GetThreadScrapHeap();
				auto* block = static_cast<std::byte*>(heap->Allocate(sizeof(ScrapHeap*) + sizeof(EntryArray), 8)); // 0x28
				if (block) {
					*reinterpret_cast<ScrapHeap**>(block) = heap;
					entries = std::construct_at(reinterpret_cast<EntryArray*>(block + sizeof(ScrapHeap*))); // all-zero array, as the original memset + clear
				}
				return entries;
			}

			// sub_141251590 - reads a_length chars into the page, NUL terminates, and points the entry at them
			// (the original has no bounds check against the page: a_length >= 0xFFF overflows, kept as is)
			bool ReadString(StringPage& a_page, LoadStorageWrapper* a_storage, std::uint32_t a_length, StringEntry& a_entry)
			{
				if (a_storage->Read(a_length, reinterpret_cast<std::byte*>(a_page.cursor)) != BSStorageDefs::ErrorCode::kSuccess) {
					a_entry.originalData = nullptr;
					a_entry.convertedString = BSFixedString("");
					return false;
				}

				a_page.cursor[a_length] = '\0';
				a_entry.originalData = a_page.cursor;
				a_entry.convertedString = BSFixedString(""); // converted lazily by the accessor
				a_page.cursor += a_length + 1;
				return true;
			}

			// sub_1412514a0 - interns an entry's raw text on first use and returns the cached string
			BSFixedString& GetConvertedString(StringEntry& a_entry)
			{
				const char* text = a_entry.originalData;
				if (text == nullptr || *text == '\0') {
					return a_entry.convertedString; // nothing to convert: stays the empty string
				}

				if (a_entry.convertedString.empty()) {
					// BSFixedString::HasValue_140c28fe0 is false
					a_entry.convertedString = BSFixedString(text);
				}
				return a_entry.convertedString;
			}

			// members
			StringPageQueue*                            pages;     // 00 - MemoryManager::Allocate'd 0x40 object, freed with NiMemFree
			BSScrapArray<StringEntry>*                  entries;   // 08 - points at block + 8 of a scrap-heap block whose first qword is the ScrapHeap*
			REX::EnumSet<StringIndexSize, std::int32_t> indexSize; // 10 - kSmall (v < 6) or kLarge; sets the width of the saved indices
		};

		static_assert(sizeof(ReadableStringTable) == 0x18);

		// TODO: Move all methods to CPP
		class WritableStringTable
		{
		public:
			// members
			ScrapChunkQueue<BSFixedString, 32>*            stringArray;  // 00 - TODO: Rename
			BSTScrapHashMap<BSFixedString, std::uint32_t>* referenceMap; // 08
			REX::EnumSet<StringIndexSize, std::int32_t>    indexSize;    // 10

			// WritableStringTable::GetOrCreateStringArray_141251d10
			ScrapChunkQueue<BSFixedString, 32>* GetOrCreateStringArray()
			{
				if (stringArray != nullptr) {
					return stringArray;
				}

				auto* array = static_cast<ScrapChunkQueue<BSFixedString, 32>*>(malloc(sizeof(ScrapChunkQueue<BSFixedString, 32>))); // MemoryManager::Allocate(0x40, 0, false)
				if (array) {
					array->heap = MemoryManager::GetSingleton()->GetThreadScrapHeap();
					array->firstChunk = nullptr;
					array->lastChunkLink = &array->firstChunk;
					std::memset(&array->lastChunk, 0, 0x24); // lastChunk .. count; pad3C is left untouched
				}

				auto* previous = std::exchange(stringArray, array);
				if (previous == nullptr) {
					return array;
				}

				previous->Clear();
				free(previous);
				return stringArray;
			}

			// Clear_141254a30 (the map's destructor body: releases the keys, frees the entry array) then free its prefixed scrap block
			void DestroyReferenceMap(BSTScrapHashMap<BSFixedString, std::uint32_t>* a_map)
			{
				auto* block = reinterpret_cast<std::byte*>(a_map) - 8;
				std::destroy_at(a_map); // ~BSTScatterTable -> free_resources

				(*reinterpret_cast<ScrapHeap**>(block))->Deallocate(block); // read after the destroy, as in the original
			}

			// WritableStringTable::GetOrCreateReferenceMap_141251df0
			BSTScrapHashMap<BSFixedString, std::uint32_t>* GetOrCreateReferenceMap()
			{
				using ReferenceMap = BSTScrapHashMap<BSFixedString, std::uint32_t>;
				static_assert(sizeof(ReferenceMap) == 0x30);

				if (referenceMap) {
					return referenceMap;
				}

				ScrapHeap*    heap = MemoryManager::GetSingleton()->GetThreadScrapHeap();
				auto*         block = static_cast<std::byte*>(heap->Allocate(sizeof(ScrapHeap*) + sizeof(ReferenceMap), 8)); // 0x38
				ReferenceMap* map = nullptr;
				if (block) {
					*reinterpret_cast<ScrapHeap**>(block) = heap;
					map = std::construct_at(reinterpret_cast<ReferenceMap*>(block + sizeof(ScrapHeap*))); // sub_1412548b0 (map ctor)
				}

				if (auto* previous = std::exchange(referenceMap, map)) {
					DestroyReferenceMap(previous);
				}
				return referenceMap;
			}

			void RegisterWritableString(const BSFixedString& a_string)
			{
				auto* map = GetOrCreateReferenceMap();
				if (map->find(a_string) != map->end()) {
					return; // original: manual chain walk from the home slot, comparing c_str
				}

				auto*               array = GetOrCreateStringArray();
				const std::uint32_t index = array->count; // index the new string will occupy

				if (auto* slot = array->AllocateSlot()) {
					std::construct_at(slot, a_string); // BSFixedString::Set_140C28C80(slot, str) - copy into raw memory
				}

				map->emplace(a_string, index); // original: insert, and on failure double(map) + retry; CLIB reserves/grows itself
			}

			// TODO: move to cpp?
			void Clear()
			{
				if (auto* array = std::exchange(stringArray, nullptr)) {
					array->Clear();
					free(array);
				}

				if (auto* map = std::exchange(referenceMap, nullptr)) {
					DestroyReferenceMap(map);
				}
			}
		};

		static_assert(sizeof(WritableStringTable) == 0x18);

		class WritableTypeTable
		{
		public:
			WritableTypeTable() :
				typeTable(nullptr) {}

			// sub_141253050 - registers an ObjectTypeInfo and its ancestors (until one is already present) in the writable type table,
			// adding each new type's name and strings to the writable string table
			void RegisterType(BSTSmartPointer<ObjectTypeInfo>& a_type, IVMSaveLoadInterface* a_saveInterface);
		public:
			BSTScrapHashMap<BSFixedString, BSTSmartPointer<ObjectTypeInfo> >* typeTable;
		};

		static_assert(sizeof(WritableTypeTable) == 0x8);

		// ---- ReadableTypeTable: what LoadGame builds from the saved type table ----

		// The value: one saved script type, resolved against the loaded game. Scrap-allocated in a 0x38 block
		// whose first qword is the ScrapHeap* that frees it.
		struct ReadableTypeInfo : BSIntrusiveRefCounted
		{
			// the last reference frees the whole scrap block, not just this object: BSTSmartPointer's `delete` lands here after ~ReadableTypeInfo
			static void operator delete(void* a_ptr) noexcept
			{
				auto* block = static_cast<std::byte*>(a_ptr) - sizeof(ScrapHeap*);
				(*reinterpret_cast<ScrapHeap**>(block))->Deallocate(block);
			}

			// the engine's creation: ScrapHeap::Allocate(0x38, 8), heap pointer in front, node at block + 8, refCount 0
			[[nodiscard]] static ReadableTypeInfo* Create()
			{
				auto* heap = MemoryManager::GetSingleton()->GetThreadScrapHeap();
				auto* block = static_cast<std::byte*>(heap->Allocate(sizeof(ScrapHeap*) + sizeof(ReadableTypeInfo), 8));
				if (!block) {
					return nullptr;
				}
				*reinterpret_cast<ScrapHeap**>(block) = heap;
				return std::construct_at(reinterpret_cast<ReadableTypeInfo*>(block + sizeof(ScrapHeap*)));
			}

			BSFixedString               parentName;  // 08 - the saved script name
			BSScrapArray<std::uint32_t> variableMap; // 10 - saved variable i -> variable index in the actual object; 0xFFFFFFFF = skipped
		};

		static_assert(sizeof(ReadableTypeInfo) == 0x30);
		static_assert(offsetof(ReadableTypeInfo, parentName) == 0x8);

		// The map: key = saved script name, value = the node above.
		// Entries are 0x18 bytes: key @0, value @8, next @0x10 (null = free slot, sentinel = end of chain).
		using ReadableTypeTable = BSTScrapHashMap<BSFixedString, BSTSmartPointer<ReadableTypeInfo> >;
		static_assert(sizeof(ReadableTypeTable) == 0x30);
		//   +00 pad00            +08 pad08
		//   +0C capacity         +10 free        +14 good (last free index)
		//   +18 sentinel         +20 ScrapHeap*  +28 entries
		// A 0x38 scrap block {ScrapHeap* @0, ReadableTypeTable @8}; the owning slot (VM::readableTypeTable) holds the MAP pointer.

		class IVMSaveLoadInterface
		{
		public:
			inline static constexpr auto RTTI = RTTI_BSScript__IVMSaveLoadInterface;
			inline static constexpr auto VTABLE = VTABLE_BSScript__IVMSaveLoadInterface;

			virtual ~IVMSaveLoadInterface(); // 00

			// add
			virtual bool                                                                     SaveGame(SaveStorageWrapper* a_wrapper, SkyrimScript::SaveFileHandleReaderWriter* a_handle, bool a_bForceResetState) = 0;             // 01
			virtual bool                                                                     LoadGame(LoadStorageWrapper* a_wrapper, SkyrimScript::SaveFileHandleReaderWriter* a_handle, bool* a_loadOk, bool* a_saveInvalid) = 0; // 02
			virtual void                                                                     MarkSaveInvalid(BSStorage* a_storage) = 0;                                                                                            // 03
			virtual std::uint16_t                                                            GetSaveGameVersion() = 0;                                                                                                             // 04
			virtual void                                                                     CleanupSave() = 0;                                                                                                                    // 05
			virtual void                                                                     CleanupObjects() = 0;                                                                                                                 // 06
			virtual void                                                                     DropAllRunningData() = 0;                                                                                                             // 07
			virtual std::uint64_t                                                            GetObjectSaveID(Object* a_obj) = 0;                                                                                                   // 08 - Possibly VMHandle return type?
			virtual void                                                                     Unk_09(void) = 0;                                                                                                                     // 09
			virtual bool                                                                     GetSavedObject(VMHandle a_handle, BSTSmartPointer<Object>& a_out) = 0;                                                                // 0A
			virtual std::uint64_t                                                            GetArraySaveID(Array* a_array) = 0;                                                                                                   // 0B
			virtual void                                                                     Unk_0C(void) = 0;                                                                                                                     // 0C
			virtual bool                                                                     GetSavedArray(VMHandle a_handle, BSTSmartPointer<Array>& a_out) = 0;                                                                  // 0D
			virtual bool                                                                     ReadVMHandle(LoadStorageWrapper* a_wrapper, VMHandle& a_outHandle) = 0;                                                               // 0E
			virtual bool                                                                     GetStackByID(VMStackID a_stackID, BSTSmartPointer<Stack>& a_out) = 0;                                                                 // 0F
			virtual WritableStringTable*                                                     GetWritableStringTable() = 0;                                                                                                         // 10
			virtual const WritableStringTable*                                               GetWritableStringTable2() = 0;                                                                                                        // 11
			virtual ReadableStringTable*                                                     GetReadableStringTable() = 0;                                                                                                         // 12
			virtual WritableTypeTable*       GetWritableTypeTable() = 0;                                                                                                           // 13
			virtual const WritableTypeTable* GetWritableTypeTable2() = 0;                                                                                                          // 14
			virtual ReadableTypeTable**                                                      GetReadableTypeTable() = 0;                                                                                                           // 15
			virtual bool                                                                     CreateEmptyTasklet(Stack* a_stack, BSTSmartPointer<Internal::CodeTasklet>& a_outTasklet) = 0;                                         // 16
		};

		static_assert(sizeof(IVMSaveLoadInterface) == 0x8);
	}
}