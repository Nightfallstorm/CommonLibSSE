#pragma once

#include "RE/B/BSFixedString.h"
#include "RE/B/BSIntrusiveRefCounted.h"
#include "RE/B/BSTArray.h"
#include "RE/B/BSTSmartPointer.h"

namespace RE {
	class BSStorage;
}

namespace RE
{
	namespace BSScript
	{
		class IVMSaveLoadInterface;
		class ObjectTypeInfo;
		class Variable;

		namespace Internal
		{
			class IFuncCallQuery : public BSIntrusiveRefCounted
			{
			public:
				inline static constexpr auto RTTI = RTTI_BSScript__Internal__IFuncCallQuery;
				inline static constexpr auto VTABLE = VTABLE_BSScript__Internal__IFuncCallQuery;

				enum class CallType
				{
					kMember,
					kStatic,
					kGetter,
					kSetter
				};

				virtual ~IFuncCallQuery() = default;  // 00

				// add
				virtual bool GetFunctionCallInfo(CallType& a_callType, BSTSmartPointer<ObjectTypeInfo>& a_objType, BSFixedString& a_name, Variable& a_obj, BSScrapArray<Variable>& a_arg) const = 0;  // 01

				void SaveStrings(IVMSaveLoadInterface* a_saveInterface) const;
				// sub_141286dd0 - writes the pending call of a function message: call type, object type name, function name, self and arguments
				bool SaveToStorage(BSStorage* a_storage, IVMSaveLoadInterface* a_saveInterface) const;

				// members
				std::uint32_t pad0C;  // 0C
			};
			static_assert(sizeof(IFuncCallQuery) == 0x10);
		}
	}
}
