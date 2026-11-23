#pragma once

#include "RE/B/BSIntrusiveRefCounted.h"
#include "RE/B/BSTArray.h"
#include "RE/B/BSTSmartPointer.h"
#include "RE/I/IMemoryPagePolicy.h"
#include "RE/M/MemoryPage.h"
#include "RE/V/Variable.h"

namespace RE
{
	namespace BSScript
	{
		class IStackCallbackSaveInterface;
		class IFunction;

		namespace Internal
		{
			class CodeTasklet;
		}

		class IProfilePolicy;
		class IStackCallbackFunctor;
		class Stack;

		class StackFrame;
		class Variable;
		struct IMemoryPagePolicy;

		class Stack : public BSIntrusiveRefCounted
		{
		public:
			enum class State
			{
				kRunning = 0,
				kFinished = 1,
				kWaitingOnMemory = 2,
				kWaitingOnLatentFunction = 3,
				kWaitingOnOtherStackForCall = 4,
				kWaitingOnOtherStackForReturn = 5,
				kWaitingOnOtherStackForReturnNoPop = 6,
				kRetryReturnNoPop = 7,
				kRetryCall = 8
			};

			enum class FreezeState
			{
				kUnfrozen = 0,
				kFreezing = 1,
				kFrozen = 2
			};

			enum class StackType
			{
				kNormal,
				kPropertyInitialize,
				kInitialize
			};

			struct MemoryPageData
			{
			public:
				// members
				BSTAutoPointer<MemoryPage> page;                    // 00
				std::uint32_t              availableMemoryInBytes;  // 08 - e.g. a function with 1 arg will have 3 unused args, so this will be 0x30, a function with 6 args will have 0 unused args, so this will be 0x0
				std::uint32_t              pad0C;                   // 0C
			};
			static_assert(sizeof(MemoryPageData) == 0x10);

			explicit Stack(IMemoryPagePolicy* a_memoryPagePolicy, IProfilePolicy* a_profilePolicy, VMStackID a_stackID, StackType a_type, BSTSmartPointer<IStackCallbackFunctor>& a_callback);

			~Stack();

			std::uint32_t GetPageForFrame(const StackFrame* a_frame) const;
			Variable&     GetStackFrameVariable(const StackFrame* a_frame, std::uint32_t a_index, std::uint32_t a_pageHint);

			IMemoryPagePolicy::AllocationStatus PushFrame(BSTSmartPointer<IFunction>& a_function, BSTSmartPointer<ObjectTypeInfo>& a_type, Variable& a_functionSelf, BSScrapArray<Variable>& a_args);
					// TODO: Inner logic of `PushFrame` from CLIB, might be worth reversing and putting together
			// sub_141246500 - Stack::PushBlankFrame: puts a frame of the given size on the stack, taking its memory from the stack's pages
			IMemoryPagePolicy::AllocationStatus PushBlankFrame(std::uint32_t a_frameSize, bool a_ignoreMemoryLimit);
			bool PopFrame();

			// sub_1412453e0 - writes the body of a null stack: zero version bytes, a None return value, zero flags, an empty callback record and no frames
			static bool SaveNullStack(RE::BSStorage* a_storage, RE::BSScript::IVMSaveLoadInterface* a_saveInterface, RE::BSScript::IStackCallbackSaveInterface* a_callbackSaveInterface);
			// BSScript::Stack::sub_141244f60 - registers the strings a stack holds: its return value and every frame's
			void SaveStrings(IVMSaveLoadInterface* a_saveInterface) const;
			// sub_141244fc0 - writes a stack body: state, freeze state, return value, flags, type, next stack id, callback record, frames, tasklet
			bool SaveToStorage(BSStorage* a_storage, IVMSaveLoadInterface* a_saveInterface, IStackCallbackSaveInterface* a_callbackSaveInterface);

			// members
			std::uint32_t                            pad04;          // 04
			IMemoryPagePolicy*                       policy;         // 08
			IProfilePolicy*                          profilePolicy;  // 10
			BSTSmallArray<MemoryPageData, 3>         pages;          // 18
			std::uint32_t                            frames;         // 58
			std::uint32_t                            pad5C;          // 5C
			StackFrame*                              top;            // 60
			REX::EnumSet<State, std::uint32_t>       state;          // 68
			REX::EnumSet<FreezeState, std::uint32_t> freezeState;    // 6C
			Variable                                 returnValue;    // 70
			VMStackID                                stackID;        // 80
			REX::EnumSet<StackType, std::uint32_t>   stackType;      // 84
			BSTSmartPointer<Internal::CodeTasklet>   owningTasklet;  // 88
			BSTSmartPointer<IStackCallbackFunctor>   callback;       // 90
			BSTSmartPointer<Stack>                   nextStack;      // 98
		};
		static_assert(sizeof(Stack) == 0xA0);
	}
}
