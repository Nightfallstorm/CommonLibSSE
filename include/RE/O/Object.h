#pragma once

#include "RE/B/BSFixedString.h"
#include "RE/B/BSTSmartPointer.h"
#include "RE/H/HandlePolicy.h"
#include "RE/I/IObjectHandlePolicy.h"
#include "RE/M/MemoryManager.h"
#include "RE/S/Stack.h"
#include "RE/V/Variable.h"

namespace RE
{
	namespace BSScript
	{
		class Stack;
		class ObjectTypeInfo;

		class Object
		{
		public:
			// TODO: Inline into `Object` and greatly simplify where possible
			struct ObjectHandleRef
			{
			public:
				void IncRef() noexcept
				{
					// fast path (count != 1): plain lock-free c -> c+1, lock bit never touched
					// boundary path (count == 1): SpinCAS itself performs the lock-acquire
					std::int32_t old = SpinCAS([](std::int32_t c) { return c == 1 ? (kLockBit | 1) : c + 1; });

					if (old == 1) {
						std::atomic_thread_fence(std::memory_order_seq_cst);
						GetHandlePolicy()->PersistHandle(_handle);
						std::atomic_thread_fence(std::memory_order_seq_cst);
						_refCountAndHandleLock.store(2, std::memory_order_relaxed);
					}
				}

				std::uint32_t DecRef() noexcept
				{
					std::int32_t old = SpinCAS([](std::int32_t c) { return c == 2 ? (kLockBit | 2) : c - 1; });

					if (old == 2) {
						std::atomic_thread_fence(std::memory_order_seq_cst);
						GetHandlePolicy()->ReleaseHandle(_handle);
						std::atomic_thread_fence(std::memory_order_seq_cst);
						_refCountAndHandleLock.store(1, std::memory_order_relaxed);
						return 1;
					}
					return static_cast<std::uint32_t>(old - 1);
				}

				std::uint32_t GetRef() noexcept
				{
					return static_cast<std::uint32_t>(SpinCAS([](std::int32_t c) { return c; }));
				}

				VMHandle GetHandle() noexcept
				{
					// Always called for `GetHandle()`, but unused. Unclear at this time
					auto           _ = GetHandlePolicy()->EmptyHandle();
					std::int32_t   original = Lock();
					const VMHandle result = _handle;
					Unlock(original);
					return result;
				}

				void ChangeHandle(const VMHandle a_newHandle) noexcept
				{
					const std::int32_t original = Lock();

					if (original > 1) {
						auto* policy = GetHandlePolicy();
						policy->PersistHandle(a_newHandle);
						policy->ReleaseHandle(_handle);
					}

					_handle = a_newHandle;
					Unlock(original);
				}

				static constexpr std::int32_t kLockBit = 0x80000000;

				static IObjectHandlePolicy* GetHandlePolicy() noexcept
				{
					static REL::Relocation<IObjectHandlePolicy**> handlePolicy{ REL::VariantID(527437, 414391, 0x3422948) };
					return *handlePolicy;
				}

				static void SpinBackoff(std::uint32_t& a_spins) noexcept
				{
					if (a_spins++ < 10000)
						REX::W32::Sleep(0);
					else
						REX::W32::Sleep(1);
				}

				// Spins while the lock bit is set, then atomically replaces the current
				// (unlocked) value with whatever `a_computeDesired` returns for it.
				// Returns the value observed just before the successful transition.
				// This is the one shared primitive -- everything below is built on it.
				template <class F>
				std::int32_t SpinCAS(F a_computeDesired) noexcept
				{
					std::uint32_t spins = 0;
					while (true) {
						std::int32_t current = _refCountAndHandleLock.load(std::memory_order_relaxed);
						if (current >= 0) {
							std::int32_t desired = a_computeDesired(current);
							if (_refCountAndHandleLock.compare_exchange_weak(current, desired)) {
								return current;
							}
						} else {
							SpinBackoff(spins);
						}
					}
				}

				// Unconditionally acquires exclusive access, preserving the count bits.
				// Returns the original (unlocked) value -- pass it back to Unlock().
				std::int32_t Lock() noexcept
				{
					std::int32_t original = SpinCAS([](std::int32_t c) { return c | kLockBit; });
					std::atomic_thread_fence(std::memory_order_seq_cst);
					return original;
				}

				void Unlock(std::int32_t a_original) noexcept
				{
					std::atomic_thread_fence(std::memory_order_seq_cst);
					_refCountAndHandleLock.store(a_original, std::memory_order_relaxed);
				}

				VMHandle                  _handle;                 // 00
				std::atomic<std::int32_t> _refCountAndHandleLock;  // 08
			};
			static_assert(sizeof(ObjectHandleRef) == 0x10);

			explicit Object(BSTSmartPointer<ObjectTypeInfo>& a_type, IObjectHandlePolicy* a_policy, uint32_t a_numProperties);

			~Object();

			void Initialize();

			[[nodiscard]] VMHandle              GetHandle() const;
			ObjectTypeInfo*                     GetTypeInfo();
			[[nodiscard]] const ObjectTypeInfo* GetTypeInfo() const;
			[[nodiscard]] constexpr bool        IsConstructed() const noexcept { return static_cast<bool>(constructed); }
			[[nodiscard]] constexpr bool        IsInitialized() const noexcept { return static_cast<bool>(initialized); }
			[[nodiscard]] constexpr bool        IsValid() const noexcept { return static_cast<bool>(valid); }

			[[nodiscard]] void* Resolve(VMTypeID a_typeID) const;

			void          IncRef();
			std::uint32_t DecRef();

			Variable*                     GetProperty(const BSFixedString& a_name);
			[[nodiscard]] const Variable* GetProperty(const BSFixedString& a_name) const;
			Variable*                     GetVariable(const BSFixedString& a_name);
			[[nodiscard]] const Variable* GetVariable(const BSFixedString& a_name) const;

			[[nodiscard]] bool TryLockToStack(Stack* a_stack) noexcept;

			void UnlockFromStack(Stack* a_stack) noexcept;

			void LockPendingReset() noexcept;
			void UnlockPendingReset() noexcept;

			[[nodiscard]] BSTSmartPointer<Stack> GetOwningStack() const noexcept;
			[[nodiscard]] bool                   IsPendingReset() const noexcept;

			void ReleaseProperties();

			// BSScript::Object::SaveStrings_1412337a0 - registers the strings an object holds directly
			void CollectStrings(IVMSaveLoadInterface* a_saveInterface);
			// sub_141233830 - writes the object body: flags, state name, remaining property count, the owning stack id (when locked), then the member variables
			bool SaveToStorage(BSStorage* a_storage, IVMSaveLoadInterface* a_saveInterface, IVirtualMachine* a_vm);

			bool ReadFromStorage(LoadStorageWrapper* a_storage, IVMSaveLoadInterface* a_loadInterface, IVirtualMachine* a_vm, VMStackID* a_ownerStackID, bool* a_bObjectOk);

			static bool SaveNullObject(BSStorage* a_storage, IVMSaveLoadInterface* a_saveInterface);

			[[nodiscard]] inline void* operator new(std::size_t basesSize, size_t numVariables)
			{
				size_t     totalClassSize = basesSize + sizeof(Variable) * numVariables;
				const auto mem = RE::malloc(totalClassSize);
				if (mem) {
					return mem;
				} else {
					stl::report_and_fail("out of memory"sv);
				}
			}

			[[nodiscard]] inline void* operator new(std::size_t a_count) = delete;
			[[nodiscard]] inline void* operator new[](std::size_t a_count) = delete;
			[[nodiscard]] constexpr void* operator new(std::size_t, void* a_ptr) = delete;
			[[nodiscard]] constexpr void* operator new[](std::size_t, void* a_ptr) = delete;
			[[nodiscard]] constexpr void* operator new(std::size_t, std::align_val_t, void* a_ptr) = delete;
			[[nodiscard]] constexpr void* operator new[](std::size_t, std::align_val_t, void* a_ptr) = delete;

			inline void operator delete(void* a_ptr)
			{
				RE::free(a_ptr);
			}
			inline void operator delete(void* a_ptr, std::size_t) noexcept
			{
				RE::free(a_ptr);
			}
			inline void operator delete[](void* a_ptr) = delete;
			inline void operator delete(void* a_ptr, std::align_val_t) = delete;
			inline void operator delete[](void* a_ptr, std::align_val_t) = delete;
			inline void operator delete[](void* a_ptr, std::size_t) = delete;
			inline void operator delete(void* a_ptr, std::size_t, std::align_val_t) = delete;
			inline void operator delete[](void* a_ptr, std::size_t, std::align_val_t) = delete;

			// members
			std::uint32_t                   constructed: 1;            // 00 - 0
			std::uint32_t                   initialized: 1;            // 00 - 1
			std::uint32_t                   valid: 1;                  // 00 - 2
			std::uint32_t                   remainingPropsToInit: 29;  // 00 - 3
			BSTSmartPointer<ObjectTypeInfo> type;                      // 08
			BSFixedString                   currentState;              // 10
			std::atomic<uintptr_t>          owningStack;               // 18 - stack that claims execution on this object, first bit used as pending reset flag
			ObjectHandleRef                 handleRef{};               // 20
			Variable                        variables[0];              // 30 - size == classPtr->GetTotalNumVariables() + 3
		};
		static_assert(sizeof(Object) == 0x30);
	}
}
